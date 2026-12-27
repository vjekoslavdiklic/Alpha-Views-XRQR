package local.avxr.qr;
import android.app.Activity; import android.content.*; import android.content.pm.PackageManager; import android.os.*; import android.text.InputType; import android.view.View; import android.widget.*;
public class MainActivity extends Activity {
    private static final String[] NEED = {"android.permission.CAMERA", "horizonos.permission.HEADSET_CAMERA"};
    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView status; private EditText ip; private Button go;
    private final Runnable tick = new Runnable() { public void run() {
        status.setText(TrackService.status); go.setText(TrackService.running ? "Stop tracking" : "Start tracking"); ui.postDelayed(this, 400); } };
    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout l = new LinearLayout(this); l.setOrientation(LinearLayout.VERTICAL); int p = (int) (24 * getResources().getDisplayMetrics().density); l.setPadding(p, p, p, p);
        TextView t = new TextView(this); t.setTextSize(24); t.setText("Equipment QR Tracker 0.6"); l.addView(t);
        TextView d = new TextView(this); d.setTextSize(16); d.setText("Start QRTracker.exe on your PC, press Start here, then open Virtual Desktop. The camera runs until you press Stop. It sends code positions to your PC. If you find items by shape, it also sends small grey camera pictures to QRTracker on your PC over your own network; they are only saved if you ask QRTracker to."); l.addView(d);
        ip = new EditText(this); ip.setHint("PC address, only if it isn't found by itself (like 192.168.1.20)"); ip.setInputType(InputType.TYPE_CLASS_PHONE); ip.setSingleLine(true);
        ip.setText(getSharedPreferences("s", 0).getString("ip", "")); l.addView(ip);
        go = new Button(this); go.setTextSize(20); go.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { press(); } }); l.addView(go);
        status = new TextView(this); status.setTextSize(18); l.addView(status);
        ScrollView s = new ScrollView(this); s.addView(l); setContentView(s);
    }
    @Override protected void onResume() { super.onResume(); ui.post(tick); }
    @Override protected void onPause() { ui.removeCallbacks(tick); super.onPause(); }
    private void press() {
        if (TrackService.running) { stopService(new Intent(this, TrackService.class)); return; }
        getSharedPreferences("s", 0).edit().putString("ip", ip.getText().toString().trim()).apply();
        for (String n : NEED) if (checkSelfPermission(n) != PackageManager.PERMISSION_GRANTED) { requestPermissions(NEED, 1); return; }
        startForegroundService(new Intent(this, TrackService.class));
    }
    @Override public void onRequestPermissionsResult(int c, String[] n, int[] r) {
        for (String s : NEED) if (checkSelfPermission(s) != PackageManager.PERMISSION_GRANTED) { TrackService.status = "The camera permission is needed. Press Start again and allow it, or allow it in the headset's app settings."; return; }
        press();
    }
}
