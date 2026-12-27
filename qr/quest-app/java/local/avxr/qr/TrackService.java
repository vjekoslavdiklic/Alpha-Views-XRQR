package local.avxr.qr;
import android.app.*; import android.content.*; import android.content.pm.ServiceInfo; import android.graphics.*; import android.hardware.camera2.*; import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.*; import android.os.*; import android.util.*; import java.net.*; import java.nio.ByteBuffer; import java.util.*;
/** Watches the headset's camera for the codes and sends their positions to the PC. */
public class TrackService extends Service {
    static volatile String status = "Stopped."; static volatile boolean running;
    static final int PORT = 47991;
    private HandlerThread thread; private Handler h; private CameraDevice dev; private CameraCaptureSession ses; private ImageReader rd; private PowerManager.WakeLock lock;
    private volatile boolean stop; private double fx, fy, cx, cy; private float[] q, t; private byte[] px; private long next, seq, frames, lastNote; private double ms; private int retries; private volatile boolean wantPics, jpeg; private volatile byte[] shot; private final Object shotLock = new Object(); private long nextShot; private volatile long lastShot, sentPics; private volatile String picNote = "";
    private DatagramSocket sock; private volatile InetAddress pc; private volatile long pcSeen; private String fixed = ""; private String seen = "none yet";
    @Override public IBinder onBind(Intent i) { return null; }
    @Override public int onStartCommand(Intent i, int f, int id) { return START_NOT_STICKY; }
    @Override public void onCreate() {
        super.onCreate(); running = true; status = "Starting the camera…";
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("t", "Equipment tracking", NotificationManager.IMPORTANCE_LOW));
        startForeground(1, new Notification.Builder(this, "t").setSmallIcon(android.R.drawable.ic_menu_camera).setContentTitle("Tracking your equipment")
            .setContentText("The camera is looking for QR codes").setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, MainActivity.class), PendingIntent.FLAG_IMMUTABLE)).build(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA);
        lock = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "avxr:qr"); lock.acquire(6 * 3600 * 1000L);
        fixed = getSharedPreferences("s", 0).getString("ip", "");
        thread = new HandlerThread("camera"); thread.start(); h = new Handler(thread.getLooper());
        try { sock = new DatagramSocket(); sock.setBroadcast(true); sock.setSoTimeout(1000); } catch (Exception e) { fail("No network: " + e.getMessage()); return; }
        Thread rx = new Thread(this::listen, "network"); rx.setDaemon(true); rx.start();
        Thread tx = new Thread(this::pictures, "pictures"); tx.setDaemon(true); tx.start();
        h.post(this::open);
    }
    private void fail(String s) { status = s; stop = true; stopSelf(); }
    private void retry(String s) { // another app can take the camera for a moment
        if (stop) return; close(); if (++retries > 20) { fail(s); return; }
        status = s + " Trying again…"; h.postDelayed(this::open, 3000);
    }
    private static Integer meta(CameraCharacteristics c, String k) {
        try { return c.get(new CameraCharacteristics.Key<Integer>("com.meta.extra_metadata." + k, Integer.class)); } catch (IllegalArgumentException e) { return null; }
    }
    private void open() {
        if (stop) return;
        try {
            CameraManager m = getSystemService(CameraManager.class); String id = null;
            for (String i : m.getCameraIdList()) {
                CameraCharacteristics c = m.getCameraCharacteristics(i); Integer src = meta(c, "camera_source"), pos = meta(c, "position");
                if (src == null || src != 0) continue; if (id == null || pos != null && pos == 0) id = i; // the left colour camera
            }
            if (id == null) { fail("This headset doesn't offer its colour cameras to apps. A Quest 3 or 3S with up-to-date software is needed."); return; }
            CameraCharacteristics c = m.getCameraCharacteristics(id); Rect a = c.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            float[] k = c.get(CameraCharacteristics.LENS_INTRINSIC_CALIBRATION); q = c.get(CameraCharacteristics.LENS_POSE_ROTATION); t = c.get(CameraCharacteristics.LENS_POSE_TRANSLATION);
            StreamConfigurationMap map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP); Size[] sz = map == null ? null : map.getOutputSizes(ImageFormat.YUV_420_888);
            if (a == null || k == null || q == null || t == null || sz == null) { fail("The camera's calibration isn't available."); return; }
            Size use = null; // the full picture, or a smaller one of the same shape, so the calibration stays right
            for (Size s : sz) if ((long) s.getWidth() * a.height() == (long) s.getHeight() * a.width() && s.getWidth() <= a.width() && (use == null || s.getWidth() > use.getWidth())) use = s;
            if (use == null) { fail("No usable camera picture size."); return; }
            double g = use.getWidth() / (double) a.width(); fx = k[0] * g; fy = k[1] * g; cx = k[2] * g; cy = k[3] * g;
            Log.i("AVXRQR", "camera " + id + " " + use + " array " + a + " K " + Arrays.toString(k) + " Q " + Arrays.toString(q) + " T " + Arrays.toString(t) + " distortion " + Arrays.toString(c.get(CameraCharacteristics.LENS_DISTORTION)) + " ref " + c.get(CameraCharacteristics.LENS_POSE_REFERENCE));
            rd = ImageReader.newInstance(use.getWidth(), use.getHeight(), ImageFormat.YUV_420_888, 3); rd.setOnImageAvailableListener(this::frame, h);
            m.openCamera(id, new CameraDevice.StateCallback() {
                public void onOpened(CameraDevice d) { dev = d; if (stop) { d.close(); return; } start(); }
                public void onDisconnected(CameraDevice d) { retry("The camera was taken by another app."); }
                public void onError(CameraDevice d, int e) { retry("Camera error " + e + "."); }
            }, h);
        } catch (SecurityException e) { fail("The camera permission is missing. Allow it in the headset's app settings."); }
        catch (Exception e) { retry("The camera didn't open (" + e.getMessage() + ")."); }
    }
    private void start() {
        try {
            dev.createCaptureSession(Collections.singletonList(rd.getSurface()), new CameraCaptureSession.StateCallback() {
                public void onConfigured(CameraCaptureSession s) {
                    if (stop || dev == null) return; ses = s;
                    try { CaptureRequest.Builder b = dev.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW); b.addTarget(rd.getSurface()); s.setRepeatingRequest(b.build(), null, h); status = "Camera running. Looking for the PC…"; }
                    catch (Exception e) { retry("The camera didn't start."); }
                }
                public void onConfigureFailed(CameraCaptureSession s) { retry("The camera didn't start."); }
            }, h);
        } catch (Exception e) { retry("The camera didn't start."); }
    }
    private void frame(ImageReader r) {
        if (stop) return;
        try (Image im = r.acquireLatestImage()) {
            if (im == null) return; long now = SystemClock.elapsedRealtime(); if (now < next) return;
            int w = im.getWidth(), ht = im.getHeight(); Image.Plane y = im.getPlanes()[0]; if (y.getPixelStride() != 1) { fail("Unsupported camera picture."); return; }
            ByteBuffer b = y.getBuffer(); int base = b.position(); if (px == null || px.length != w * ht) px = new byte[w * ht];
            for (int i = 0; i < ht; i++) { b.position(base + i * y.getRowStride()); b.get(px, i * w, w); }
            long cap = im.getTimestamp(), real = SystemClock.elapsedRealtimeNanos(), mono = System.nanoTime(); boolean useMono = Math.abs(mono - cap) < Math.abs(real - cap);
            if (wantPics && now >= nextShot) { nextShot = now + (jpeg ? 180 : 300); offer(w, ht, cap, useMono); }
            List<QrPose.Tag> f = QrPose.find(px, w, ht, fx, fy, cx, cy);
            long done = SystemClock.elapsedRealtime(); ms = ms * .8 + (done - now) * .2; frames++; retries = 0;
            next = now + Math.max(f.isEmpty() ? 220 : 130, 2 * (done - now)); // busy a third of the time at most, to save the battery
            StringBuilder s = new StringBuilder(400).append("AVQR1 ").append(++seq).append(' ').append(cap).append(' ').append(useMono ? System.nanoTime() : SystemClock.elapsedRealtimeNanos());
            for (int i = 0; i < 4; i++) s.append(' ').append(q[i]); for (int i = 0; i < 3; i++) s.append(' ').append(t[i]);
            s.append(' ').append(f.size()); StringBuilder ids = new StringBuilder();
            for (QrPose.Tag g : f) { double[] k = QrPose.quat(g.R); s.append(' ').append(g.id); for (double v : k) s.append(' ').append((float) v); for (double v : g.t) s.append(' ').append((float) v); s.append(' ').append((float) g.err); ids.append(ids.length() > 0 ? ", " : "").append(g.id); }
            send(s.toString().getBytes("US-ASCII")); if (!f.isEmpty()) seen = ids.toString();
            if (now - lastNote > 500) { lastNote = now; boolean link = pc != null && now - pcSeen < 5000;
                status = (link ? "Connected to the PC at " + pc.getHostAddress() + "." : "Looking for the PC. Is QRTracker.exe running, on the same network?") + "\nCodes in view now: " + (ids.length() == 0 ? "none" : ids) + "\nLast seen: " + seen + (wantPics ? "\nFinding items by shape: " + (now - lastShot < 3000 ? sentPics + " pictures sent to your PC." : picNote + ".") : "\nThe PC isn't asking for pictures (no model to find by shape).") + "\nPicture " + w + "×" + ht + ", " + Math.round(ms) + " ms each"; }
        } catch (IllegalStateException e) { /* the picture was dropped while closing */ }
        catch (Exception e) { status = "Problem: " + e; }
    }
    /** A half-size grey picture for the PC's shape search, only while QRTracker asks for them. */
    private void offer(int w, int ht, long cap, boolean mono) {
        int W = w / 2, H = ht / 2; ByteBuffer o = ByteBuffer.allocate(76 + W * H).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        o.put("AVIM".getBytes()).putInt(W).putInt(H).putInt(0).putLong(cap).putLong(mono ? 1 : 0).putFloat((float) (fx / 2)).putFloat((float) (fy / 2)).putFloat((float) (cx / 2)).putFloat((float) (cy / 2));
        for (float v : q) o.putFloat(v); for (float v : t) o.putFloat(v);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int i = 2 * (y * w + x); o.put((byte) (((px[i] & 255) + (px[i + 1] & 255) + (px[i + w] & 255) + (px[i + w + 1] & 255) + 2) >> 2)); }
        byte[] out = o.array();
        if (jpeg) { // about a tenth of the size: Virtual Desktop needs the Wi-Fi too
            byte[] yuv = new byte[W * H + (W + 1) / 2 * ((H + 1) / 2) * 2]; System.arraycopy(out, 76, yuv, 0, W * H); Arrays.fill(yuv, W * H, yuv.length, (byte) 128);
            java.io.ByteArrayOutputStream z = new java.io.ByteArrayOutputStream(120000); z.write(out, 0, 76);
            if (new YuvImage(yuv, ImageFormat.NV21, W, H, null).compressToJpeg(new Rect(0, 0, W, H), 90, z)) { out = z.toByteArray(); out[3] = 'J'; ByteBuffer.wrap(out).order(java.nio.ByteOrder.LITTLE_ENDIAN).putInt(12, out.length - 76); }
        }
        synchronized (shotLock) { shot = out; shotLock.notify(); }
    }
    /** The PC connects to us for the pictures (a PC's firewall often blocks the other way round). Only the PC running QRTracker gets them. */
    private void pictures() {
        while (!stop) try (ServerSocket srv = new ServerSocket()) {
            srv.setReuseAddress(true); srv.bind(new InetSocketAddress(PORT)); srv.setSoTimeout(1000); picNote = "waiting for the PC to fetch them";
            while (!stop) {
                Socket s; try { s = srv.accept(); } catch (SocketTimeoutException e) { continue; }
                try {
                    if (pc == null || !pc.equals(s.getInetAddress())) continue;
                    s.setTcpNoDelay(true); java.io.OutputStream o = s.getOutputStream(); picNote = "PC connected";
                    while (!stop && wantPics) {
                        byte[] b; synchronized (shotLock) { if (shot == null) shotLock.wait(1000); b = shot; shot = null; } if (b == null) continue;
                        boolean mono = b[24] != 0; ByteBuffer.wrap(b).order(java.nio.ByteOrder.LITTLE_ENDIAN).putLong(24, mono ? System.nanoTime() : SystemClock.elapsedRealtimeNanos()); // when it was sent
                        o.write(b); o.flush(); lastShot = SystemClock.elapsedRealtime(); sentPics++;
                    }
                } catch (Exception e) { picNote = "connection lost, waiting for the PC"; } finally { try { s.close(); } catch (Exception e) { } }
            }
        } catch (Exception e) { picNote = "can't offer pictures: " + e.getMessage(); SystemClock.sleep(2000); }
    }
    private void send(byte[] b) {
        try {
            long now = SystemClock.elapsedRealtime(); InetAddress to = pc;
            if (to != null && now - pcSeen < 5000) { sock.send(new DatagramPacket(b, b.length, to, PORT)); return; }
            if (fixed.matches("[0-9.]{7,15}")) { sock.send(new DatagramPacket(b, b.length, InetAddress.getByName(fixed), PORT)); return; }
            for (NetworkInterface n : Collections.list(NetworkInterface.getNetworkInterfaces())) { if (!n.isUp() || n.isLoopback()) continue;
                for (InterfaceAddress a : n.getInterfaceAddresses()) if (a.getBroadcast() != null) sock.send(new DatagramPacket(b, b.length, a.getBroadcast(), PORT)); }
        } catch (Exception e) { status = "Can't send to the PC: " + e.getMessage(); }
    }
    private void listen() {
        byte[] b = new byte[64];
        while (!stop) try { DatagramPacket p = new DatagramPacket(b, b.length); sock.receive(p); String m = new String(b, 0, p.getLength(), "US-ASCII"); if (m.startsWith("AVQR1-PC")) { wantPics = p.getLength() > 9; jpeg = m.contains("JPG"); pc = p.getAddress(); pcSeen = SystemClock.elapsedRealtime(); } }
        catch (SocketTimeoutException e) { } catch (Exception e) { if (!stop) SystemClock.sleep(500); }
    }
    private void close() { try { if (ses != null) ses.close(); } catch (Exception e) { } if (dev != null) dev.close(); if (rd != null) rd.close(); ses = null; dev = null; rd = null; }
    @Override public void onDestroy() {
        stop = true; running = false; if (status.startsWith("Connected") || status.startsWith("Looking") || status.startsWith("Camera running")) status = "Stopped.";
        if (sock != null) sock.close(); if (h != null) { h.removeCallbacksAndMessages(null); h.post(() -> { close(); thread.quitSafely(); }); } if (lock != null && lock.isHeld()) lock.release(); super.onDestroy();
    }
}
