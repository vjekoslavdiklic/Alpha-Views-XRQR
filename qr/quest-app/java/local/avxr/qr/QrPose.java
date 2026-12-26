// Finds the AVXR1..AVXR8 QR codes in a camera picture and measures where each one is. No Android classes, so it can be tested on a PC.
package local.avxr.qr;

import com.google.zxing.*;
import com.google.zxing.common.*;
import com.google.zxing.qrcode.QRCodeWriter;
import com.google.zxing.qrcode.decoder.ErrorCorrectionLevel;
import java.util.*;

public final class QrPose {
    public static final int N = 21; // modules per side (version 1)
    public static final class Tag {
        public int id;
        public double[] R = new double[9]; // code -> camera, rows; code: x right, y up, z out of the paper; camera: x right, y down, z forward
        public double[] t = new double[3]; // centre, in units of the code's side
        public double err;                 // pixels
        public int edges;
    }
    private static final double[][][] EDGES = new double[9][][]; // per id: x, y, normal x, y (towards light), code units

    public static String text(int id) { return "AVXR" + id; }
    /** The printed pattern, true = black. The cutout maker prints the same one. */
    public static boolean[][] matrix(int id) {
        try {
            Map<EncodeHintType, Object> h = new EnumMap<>(EncodeHintType.class);
            h.put(EncodeHintType.ERROR_CORRECTION, ErrorCorrectionLevel.H);
            h.put(EncodeHintType.MARGIN, 0);
            BitMatrix m = new QRCodeWriter().encode(text(id), BarcodeFormat.QR_CODE, N, N, h);
            boolean[][] o = new boolean[N][N];
            for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) o[y][x] = m.get(x, y);
            return o;
        } catch (WriterException e) { throw new IllegalStateException(e); }
    }
    private static synchronized double[][] edges(int id) {
        if (EDGES[id] != null) return EDGES[id];
        boolean[][] m = matrix(id);
        List<double[]> l = new ArrayList<>();
        for (int y = -1; y < N; y++) for (int x = -1; x < N; x++) {
            boolean a = at(m, x, y), r = at(m, x + 1, y), d = at(m, x, y + 1);
            if (y >= 0 && a != r) l.add(new double[]{(x + 1.0) / N - .5, .5 - (y + .5) / N, a ? 1 : -1, 0});
            if (x >= 0 && a != d) l.add(new double[]{(x + .5) / N - .5, .5 - (y + 1.0) / N, 0, a ? -1 : 1});
        }
        return EDGES[id] = l.toArray(new double[0][]);
    }
    private static boolean at(boolean[][] m, int x, int y) { return x >= 0 && y >= 0 && x < N && y < N && m[y][x]; }

    private final byte[] px; private final int w, h; private final double fx, fy, cx, cy;
    private QrPose(byte[] p, int w, int h, double fx, double fy, double cx, double cy) { px = p; this.w = w; this.h = h; this.fx = fx; this.fy = fy; this.cx = cx; this.cy = cy; }

    public static List<Tag> find(byte[] luma, int w, int h, double fx, double fy, double cx, double cy) {
        List<Tag> out = new ArrayList<>();
        QrPose q = new QrPose(luma, w, h, fx, fy, cx, cy);
        Tag[] best = new Tag[9];
        BitMatrix bw;
        try { bw = new HybridBinarizer(new PlanarYUVLuminanceSource(luma, w, h, 0, 0, w, h, false)).getBlackMatrix(); }
        catch (NotFoundException e) { return out; }
        List<double[]> c = q.centres(bw); // x, y, module width along the row, module height along the column, hits
        boolean[] used = new boolean[c.size()];
        for (int i = 0; i < c.size(); i++) for (int j = 0; j < c.size(); j++) for (int k = 0; k < c.size(); k++) {
            if (i == j || j == k || i == k || used[i] || used[j] || used[k]) continue;
            double[] l = c.get(i), o = c.get(j), r = c.get(k); // bottom left, top left, top right
            double ux = r[0] - o[0], uy = r[1] - o[1], vx = l[0] - o[0], vy = l[1] - o[1], det = ux * vy - uy * vx; // seen from the front
            if (det <= 0) continue;
            // The middle square's run along a row and a column must fit the parallelogram these three make (14 modules a side).
            double du = Math.hypot(ux, uy) / 14, dv = Math.hypot(vx, vy) / 14, hi = Math.max(du, dv);
            if (hi < 1.2 || hi > 40 || det / 196 < .12 * hi * hi) continue;
            double row = det / 14 / Math.max(Math.abs(uy), Math.abs(vy)), col = det / 14 / Math.max(Math.abs(ux), Math.abs(vx));
            if (off(o[2], row) || off(l[2], row) || off(r[2], row) || off(o[3], col) || off(l[3], col) || off(r[3], col)) continue;
            Tag t = q.solve(new ResultPoint[]{new ResultPoint((float) l[0], (float) l[1]), new ResultPoint((float) o[0], (float) o[1]), new ResultPoint((float) r[0], (float) r[1])});
            if (t == null) continue;
            if (best[t.id] == null || t.err < best[t.id].err) best[t.id] = t;
            used[i] = used[j] = used[k] = true;
        }
        for (Tag t : best) if (t != null) out.add(t);
        return out;
    }
    private static boolean off(double got, double want) { return got > want * 1.7 + .6 || got < want / 1.7 - .6; }
    /** Middles of the big corner squares: dark-light-dark-light-dark runs of 1:1:3:1:1 along a row and also along the column. */
    private List<double[]> centres(BitMatrix b) {
        List<double[]> out = new ArrayList<>(); int[] c = new int[5];
        for (int y = 1; y < h - 1; y++) {
            int st = 0; Arrays.fill(c, 0);
            for (int x = 0; x <= w; x++) {
                boolean dark = x < w && b.get(x, y);
                if (dark == ((st & 1) == 0) && x < w) { c[st]++; continue; }
                if (st == 0 && c[0] == 0) continue; // light before the first dark run
                if (st < 4) { c[++st] = 1; continue; }
                double m = ratio(c);
                if (m > 0) {
                    double px = x - c[4] - c[3] - c[2] / 2.; double[] v = cross(b, (int) px, y, 0, 1);
                    if (v != null) { double[] g = cross(b, (int) px, (int) v[0], 1, 0); if (g != null) add(out, g[0], v[0], g[1], v[1]); }
                }
                c[0] = c[2]; c[1] = c[3]; c[2] = c[4]; c[3] = 1; c[4] = 0; st = 3;
            }
        }
        for (Iterator<double[]> i = out.iterator(); i.hasNext(); ) if (i.next()[4] < 2) i.remove();
        Collections.sort(out, new Comparator<double[]>() { public int compare(double[] p, double[] q) { return Double.compare(q[4], p[4]); } });
        return out.size() > 40 ? new ArrayList<>(out.subList(0, 40)) : out;
    }
    private static double ratio(int[] c) { // module size, or 0
        int t = 0; for (int v : c) { if (v == 0) return 0; t += v; } if (t < 8) return 0;
        double m = t / 7., tol = Math.max(m * .55, .95);
        return Math.abs(c[0] - m) < tol && Math.abs(c[1] - m) < tol && Math.abs(c[2] - 3 * m) < 2 * tol && Math.abs(c[3] - m) < tol && Math.abs(c[4] - m) < tol ? m : 0;
    }
    private double[] cross(BitMatrix b, int x, int y, int dx, int dy) { // middle and module size along one direction
        if (!in(x, y) || !b.get(x, y)) return null; int[] c = new int[5]; int lim = 400, i = 0, k = 0;
        while (in(x - i * dx, y - i * dy) && b.get(x - i * dx, y - i * dy) && i < lim) { c[2]++; i++; }
        while (in(x - i * dx, y - i * dy) && !b.get(x - i * dx, y - i * dy) && i < lim) { c[1]++; i++; }
        while (in(x - i * dx, y - i * dy) && b.get(x - i * dx, y - i * dy) && i < lim) { c[0]++; i++; }
        k = 1; int up = c[2];
        while (in(x + k * dx, y + k * dy) && b.get(x + k * dx, y + k * dy) && k < lim) { c[2]++; k++; }
        double mid = (dx != 0 ? x : y) + 1 - up + c[2] / 2.;
        while (in(x + k * dx, y + k * dy) && !b.get(x + k * dx, y + k * dy) && k < lim) { c[3]++; k++; }
        while (in(x + k * dx, y + k * dy) && b.get(x + k * dx, y + k * dy) && k < lim) { c[4]++; k++; }
        double m = ratio(c); return m > 0 ? new double[]{mid, m} : null;
    }
    private boolean in(int x, int y) { return x >= 0 && y >= 0 && x < w && y < h; }
    private static void add(List<double[]> l, double x, double y, double mx, double my) {
        for (double[] o : l) if (Math.abs(o[0] - x) < 1.5 * o[2] + 1 && Math.abs(o[1] - y) < 1.5 * o[3] + 1) {
            double n = o[4]; o[0] = (o[0] * n + x) / (n + 1); o[1] = (o[1] * n + y) / (n + 1); o[2] = (o[2] * n + mx) / (n + 1); o[3] = (o[3] * n + my) / (n + 1); o[4]++; return;
        }
        if (l.size() < 400) l.add(new double[]{x, y, mx, my, 1});
    }
    /** Which of the eight patterns the picture shows at this pose (0 = none): how well light and dark agree, 1 = perfectly. */
    private int identify(double[] P) {
        double[] v = new double[N * N]; double mean = 0;
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            double[] c = pix(P, (x + .5) / N - .5, .5 - (y + .5) / N);
            double l = lum(c[0], c[1]); if (l != l) return 0;
            v[y * N + x] = l; mean += l / (N * N);
        }
        int best = 0; double top = .62;
        for (int id = 1; id <= 8; id++) {
            boolean[][] m = pattern(id); double mm = 0, sv = 0, sm = 0, vm = 0;
            for (int i = 0; i < N * N; i++) mm += (m[i / N][i % N] ? -1. : 1.) / (N * N);
            for (int i = 0; i < N * N; i++) { double a = v[i] - mean, b = (m[i / N][i % N] ? -1. : 1.) - mm; sv += a * a; sm += b * b; vm += a * b; }
            double c = vm / Math.sqrt(sv * sm + 1e-9); if (c > top) { top = c; best = id; }
        }
        return best;
    }
    private static final boolean[][][] PAT = new boolean[9][][];
    private static synchronized boolean[][] pattern(int id) { if (PAT[id] == null) PAT[id] = matrix(id); return PAT[id]; }
    private Tag solve(ResultPoint[] p) {
        // Finder centres: bottom left, top left, top right. In code units: a = 7 modules from the middle.
        double a = 7.0 / N;
        double[] bl = n(p[0]), tl = n(p[1]), tr = n(p[2]);
        double[][] X = {{-a, -a}, {-a, a}, {a, a}}, m = {bl, tl, tr};
        double m00 = (tr[0] - tl[0]) / (2 * a), m10 = (tr[1] - tl[1]) / (2 * a), m01 = (tl[0] - bl[0]) / (2 * a), m11 = (tl[1] - bl[1]) / (2 * a);
        double A = m00 * m00 + m10 * m10, B = m01 * m01 + m11 * m11, C = m00 * m01 + m10 * m11;
        double s = Math.sqrt((A + B + Math.sqrt((A - B) * (A - B) + 4 * C * C)) / 2);
        if (!(s > 1e-6)) return null;
        double z0 = Math.sqrt(Math.max(0, 1 - A / s / s)), z1 = Math.sqrt(Math.max(0, 1 - B / s / s));
        if (C > 0) z1 = -z1;
        Tag best = null, other = null;
        for (int k = 0; k < 2; k++) {
            double g = k == 0 ? 1 : -1;
            double[] r1 = {m00 / s, m10 / s, g * z0}, r2 = {m01 / s, m11 / s, g * z1}, r3 = cross(r1, r2);
            norm(r3); norm(r1); r2 = cross(r3, r1);
            double[] P = {r1[0], r2[0], r3[0], r1[1], r2[1], r3[1], r1[2], r2[2], r3[2], (bl[0] + tr[0]) / 2 / s, (bl[1] + tr[1]) / 2 / s, 1 / s};
            fitPoints(P, X, m);
            int id = identify(P); if (id == 0) continue;
            Tag t = fitEdges(P, id);
            if (t == null) continue;
            if (best == null || t.err < best.err) { other = best; best = t; } else other = t;
        }
        if (best == null) return null;
        // Two clearly different tilts that fit about as well: can't tell which, so wait for a better picture.
        if (other != null && other.id == best.id && other.err < best.err * 1.12 && angle(best.R, other.R) > .1) return null;
        return best;
    }
    private double[] n(ResultPoint p) { return new double[]{(p.getX() - cx) / fx, (p.getY() - cy) / fy}; }

    private void fitPoints(double[] P, double[][] X, double[][] m) {
        for (int it = 0; it < 12; it++) {
            double[][] J = new double[6][6]; double[] r = new double[6];
            for (int i = 0; i < 3; i++) { double[] u = proj(P, X[i][0], X[i][1]); r[2 * i] = m[i][0] - u[0]; r[2 * i + 1] = m[i][1] - u[1]; }
            for (int k = 0; k < 6; k++) {
                double[] Q = step(P, k, 1e-6);
                for (int i = 0; i < 3; i++) { double[] u = proj(P, X[i][0], X[i][1]), v = proj(Q, X[i][0], X[i][1]); J[2 * i][k] = (v[0] - u[0]) / 1e-6; J[2 * i + 1][k] = (v[1] - u[1]) / 1e-6; }
            }
            double[][] H = new double[6][6]; double[] b = new double[6];
            for (int e = 0; e < 6; e++) for (int i = 0; i < 6; i++) { b[i] += J[e][i] * r[e]; for (int j = 0; j < 6; j++) H[i][j] += J[e][i] * J[e][j]; }
            for (int i = 0; i < 6; i++) H[i][i] = H[i][i] * 1.001 + 1e-9;
            double[] d = solve6(H, b); if (d == null) return;
            apply(P, d);
        }
    }
    /** Lines up every black/white edge of the known pattern with the picture. */
    private Tag fitEdges(double[] P, int id) {
        double[][] E = edges(id);
        double[] res = new double[E.length]; double rms = 1e9; int used = 0;
        for (int it = 0; it < 14; it++) {
            double[][] H = new double[6][6]; double[] b = new double[6]; double sum = 0, wt = 0; used = 0;
            double[][] S = new double[6][]; for (int k = 0; k < 6; k++) S[k] = step(P, k, 1e-5);
            double reach = it < 4 ? .48 : .35;
            for (double[] e : E) {
                if (P[11] + P[6] * e[0] + P[7] * e[1] < .5) return null;
                double[] c = pix(P, e[0], e[1]), o = pix(P, e[0] + e[2] * reach / N, e[1] + e[3] * reach / N), i0 = pix(P, e[0] - e[2] * reach / N, e[1] - e[3] * reach / N);
                double nx = o[0] - i0[0], ny = o[1] - i0[1], len = Math.hypot(nx, ny); if (len < .8) continue;
                nx /= len; ny /= len;
                double d = crossing(i0, nx, ny, len); if (d != d) continue;
                d += (i0[0] - c[0]) * nx + (i0[1] - c[1]) * ny;
                double q = 1 / (1 + d * d / .16); used++; sum += q * d * d; wt += q;
                double[] g = new double[6];
                for (int k = 0; k < 6; k++) { double[] v = pix(S[k], e[0], e[1]); g[k] = ((v[0] - c[0]) * nx + (v[1] - c[1]) * ny) / 1e-5; }
                for (int i = 0; i < 6; i++) { b[i] += q * g[i] * d; for (int j = 0; j < 6; j++) H[i][j] += q * g[i] * g[j]; }
            }
            if (used < E.length * .55) return null;
            for (int i = 0; i < 6; i++) H[i][i] = H[i][i] * 1.0005 + 1e-9;
            double[] d = solve6(H, b); if (d == null) return null;
            rms = Math.sqrt(sum / wt); apply(P, d);
            if (it > 4 && Math.abs(d[0]) + Math.abs(d[1]) + Math.abs(d[2]) < 1e-5) break;
        }
        if (rms > .6 || P[11] <= 0 || P[2] * P[9] + P[5] * P[10] + P[8] * P[11] >= 0) return null; // bad fit, or seen from behind
        Tag t = new Tag(); t.id = id; t.err = rms; t.edges = used;
        System.arraycopy(P, 0, t.R, 0, 9); System.arraycopy(P, 9, t.t, 0, 3);
        return t;
    }
    /** Distance from p along n to where dark turns light, halfway between both ends. NaN if there is no clean edge. */
    private double crossing(double[] p, double nx, double ny, double len) {
        double a = lum(p[0], p[1]), b = lum(p[0] + nx * len, p[1] + ny * len);
        if (!(b - a > 18)) return Double.NaN;
        double mid = (a + b) / 2, prev = a; int n = Math.max(4, (int) Math.ceil(len * 2.5));
        for (int i = 1; i <= n; i++) {
            double s = len * i / n, v = lum(p[0] + nx * s, p[1] + ny * s);
            if (v >= mid) return s - len / n * (v - mid) / Math.max(1e-6, v - prev);
            prev = v;
        }
        return Double.NaN;
    }
    private double lum(double x, double y) { // picture coordinates: pixel centres at .5
        x -= .5; y -= .5; int i = (int) Math.floor(x), j = (int) Math.floor(y);
        if (i < 0 || j < 0 || i >= w - 1 || j >= h - 1) return Double.NaN;
        double u = x - i, v = y - j; int o = j * w + i;
        return (1 - v) * ((1 - u) * (px[o] & 255) + u * (px[o + 1] & 255)) + v * ((1 - u) * (px[o + w] & 255) + u * (px[o + w + 1] & 255));
    }
    private static double[] proj(double[] P, double x, double y) {
        double Z = P[6] * x + P[7] * y + P[11];
        return new double[]{(P[0] * x + P[1] * y + P[9]) / Z, (P[3] * x + P[4] * y + P[10]) / Z};
    }
    private double[] pix(double[] P, double x, double y) { double[] u = proj(P, x, y); u[0] = u[0] * fx + cx; u[1] = u[1] * fy + cy; return u; }
    private static double[] step(double[] P, int k, double e) { double[] d = new double[6]; d[k] = e; double[] Q = P.clone(); apply(Q, d); return Q; }
    private static void apply(double[] P, double[] d) { // rotation about the code's centre, in camera axes, then movement (scaled by distance)
        double a = Math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), z = P[11];
        if (a > 1e-15) {
            double lim = Math.min(a, .5), x = d[0] / a, y = d[1] / a, w = d[2] / a, c = Math.cos(lim), s = Math.sin(lim), v = 1 - c;
            double[] M = {c + x * x * v, x * y * v - w * s, x * w * v + y * s, y * x * v + w * s, c + y * y * v, y * w * v - x * s, w * x * v - y * s, w * y * v + x * s, c + w * w * v}, R = new double[9];
            for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[3 * i + j] = M[3 * i] * P[j] + M[3 * i + 1] * P[3 + j] + M[3 * i + 2] * P[6 + j];
            System.arraycopy(R, 0, P, 0, 9);
        }
        P[9] += d[3] * z; P[10] += d[4] * z; P[11] += Math.max(-.4, Math.min(.4, d[5])) * z;
    }
    private static double[] solve6(double[][] A, double[] b) {
        int n = 6;
        for (int i = 0; i < n; i++) {
            int p = i; for (int j = i + 1; j < n; j++) if (Math.abs(A[j][i]) > Math.abs(A[p][i])) p = j;
            if (Math.abs(A[p][i]) < 1e-14) return null;
            double[] r = A[i]; A[i] = A[p]; A[p] = r; double q = b[i]; b[i] = b[p]; b[p] = q;
            for (int j = i + 1; j < n; j++) { double f = A[j][i] / A[i][i]; for (int k = i; k < n; k++) A[j][k] -= f * A[i][k]; b[j] -= f * b[i]; }
        }
        for (int i = n - 1; i >= 0; i--) { for (int k = i + 1; k < n; k++) b[i] -= A[i][k] * b[k]; b[i] /= A[i][i]; if (b[i] != b[i]) return null; }
        return b;
    }
    private static double[] cross(double[] a, double[] b) { return new double[]{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
    private static void norm(double[] a) { double l = Math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); for (int i = 0; i < 3; i++) a[i] /= l; }
    public static double angle(double[] a, double[] b) { double t = 0; for (int i = 0; i < 9; i++) t += a[i] * b[i]; return Math.acos(Math.max(-1, Math.min(1, (t - 1) / 2))); }
    /** Rotation rows -> quaternion x, y, z, w. */
    public static double[] quat(double[] m) {
        double t = m[0] + m[4] + m[8], s;
        if (t > 0) { s = Math.sqrt(t + 1) * 2; return new double[]{(m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, s / 4}; }
        if (m[0] > m[4] && m[0] > m[8]) { s = Math.sqrt(1 + m[0] - m[4] - m[8]) * 2; return new double[]{s / 4, (m[1] + m[3]) / s, (m[2] + m[6]) / s, (m[7] - m[5]) / s}; }
        if (m[4] > m[8]) { s = Math.sqrt(1 + m[4] - m[0] - m[8]) * 2; return new double[]{(m[1] + m[3]) / s, s / 4, (m[5] + m[7]) / s, (m[2] - m[6]) / s}; }
        s = Math.sqrt(1 + m[8] - m[0] - m[4]) * 2; return new double[]{(m[2] + m[6]) / s, (m[5] + m[7]) / s, s / 4, (m[3] - m[1]) / s};
    }
}
