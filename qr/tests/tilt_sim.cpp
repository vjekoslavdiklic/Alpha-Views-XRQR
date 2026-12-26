// How far an item may be tilted: tilt_sim model.eqp [pictures]
#define SHAPE_NO_MAIN
#include "shape_sim.cpp"
int main(int ac, char** av) {
    Mesh me = MakeMesh(FromFile(av[1])); int n = ac > 2 ? atoi(av[2]) : 16; Cam c{ 640, 640, 435, 320, 320 }; float half = 0; for (V3 q : me.v) half = std::max(half, -q.y);
    for (int deg : { 0, 8, 15, 22, 30 }) { int right = 0, sure = 0, bad = 0; float te = 0; double ms = 0;
        for (int i = 0; i < n; ++i) { rng.seed(100 + i); float pitch = U(.5f, .95f), dist = U(.45f, .75f), cp = cosf(pitch), sp = sinf(pitch), dir = U(0, 6.28f), a = deg*.01745f; M3 W{ { 1,0,0, 0,-cp,sp, 0,-sp,-cp } };
            Pose t; t.yaw = U(-3.1f, 3.1f); t.tx = a*cosf(dir); t.tz = a*sinf(dir); t.t = { U(-.2f,.2f)*dist, U(-.12f,.12f)*dist, dist }; V3 up{ W.m[1], W.m[4], W.m[7] }, plane = t.t + up*(-half);
            Scene s; s.desk = i % 2; s.base = U(110, 180); s.o.push_back({ me.v, Turn(Tilt(W, t.tx, t.tz), t.yaw), t.t, U(20, 50), 0 }); for (int k = 0; k < 4; ++k) { float X = U(-.4f,.4f), Z = U(-.3f,.1f); if (hypotf(X, Z) < .2f) X += X < 0 ? -.2f : .2f; s.o.push_back({ Box(0,0,0,U(.04f,.1f),.03f,U(.04f,.12f)), Turn(W, U(-1,1)), W*V3{X,.015f,Z} + plane, U(25,220), 0 }); }
            std::vector<uint8_t> px; Render(s, c, W, plane, px, 2, 3); auto t0 = std::chrono::steady_clock::now(); Found f;
#ifdef RINGS
            for (int r = 0; r < RINGS && !f.Sure(); ++r) f = Search(me, px.data(), c, W, .25f, .85f, 0, r);
#else
            f = Search(me, px.data(), c, W);
#endif
            ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-t0).count(); bool hit = f.ok && hypotf(f.p.t.x/f.p.t.z-t.t.x/t.t.z, f.p.t.y/f.p.t.z-t.t.y/t.t.z)*dist < .02f && fabsf(f.p.t.z-t.t.z) < .07f; right += hit && f.Sure(); sure += f.Sure(); bad += f.Sure() && !hit; if (hit) te += hypotf(f.p.tx-t.tx, f.p.tz-t.tz)*57.3f; }
        printf("tilt %2d: found %2d/%d, wrong %d, tilt error %.0f deg, %.1f s\n", deg, right, n, bad, right ? te/right : 0, ms/n/1000); fflush(stdout); }
}
