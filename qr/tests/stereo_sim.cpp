// Two cameras against one, on simulated dim, cluttered desks: stereo_sim model.eqp [scenes] [calibration error, degrees]
// How well the place is measured, and how the right place stands against wrong ones that fit the left picture best.
#define SHAPE_NO_MAIN
#include "shape_sim.cpp"
#include "../pc/stereo.h"
int main(int n, char** v) {
    Mesh me = MakeMesh(FromFile(v[1])); const int N = n > 2 ? atoi(v[2]) : 20; const float err = n > 3 ? atof(v[3])/57.3f : 0; Cam c{ 640, 640, 435, 320, 320 }; float half = 0; for (V3 q : me.v) half = std::max(half, -q.y);
    double m1 = 0, m2 = 0, z1 = 0, z2 = 0, lead1 = 0, lead2 = 0, ms = 0; int k = 0, first1 = 0, first2 = 0, listed = 0, cases = 0;
    for (int i = 0; i < N; ++i) {
        rng.seed(500 + i); const float pitch = U(.45f, .95f), z = U(.45f, .9f), cp = cosf(pitch), sp = sinf(pitch); M3 W{ { 1,0,0, 0,-cp,sp, 0,-sp,-cp } }; Pose t; t.yaw = U(-3.1f, 3.1f); t.t = { U(-.15f,.15f)*z, U(-.12f,.12f)*z, z }; const V3 up{ W.m[1], W.m[4], W.m[7] }, plane = t.t + up*(-half);
        Scene s; s.desk = 1; s.base = U(45, 90); s.o.push_back({ me.v, Turn(W, t.yaw), t.t, U(12, 30), 0 }); const float far_ = me.r + .06f; for (int q = 0; q < 9; ++q) { float X = U(-.5f,.5f), Z = U(-.4f,.2f); if (hypotf(X, Z) < far_) { const float l = far_/std::max(.01f, hypotf(X, Z)); X *= l; Z *= l; } const float h = U(.02f,.14f); s.o.push_back({ Box(0,0,0,U(.03f,.16f),h,U(.03f,.16f)), Turn(W, U(0,3)), plane + W*V3{ X, h/2, Z }, U(8,120), q%2 }); }
        const V3 B{ .064f, 0, 0 }; Scene r = s; for (auto& q : r.o) q.t = q.t + V3{ -B.x, 0, 0 }; std::vector<uint8_t> a, b; Render(s, c, W, plane, a, 2, 3); Render(r, c, W, plane + V3{ -B.x, 0, 0 }, b, 2, 3);
        Grey ga, gb; ga.w = gb.w = 640; ga.h = gb.h = 640; ga.v.assign(a.begin(), a.end()); gb.v.assign(b.begin(), b.end()); Second sec; sec.g = &gb; sec.c = c; sec.W = W; const float ce = cosf(err), se = sinf(err); sec.R = { { ce,0,se, 0,1,0, -se,0,ce } }; sec.T = { -B.x, 0, 0 };
        auto off = [&](const Pose& p) { V3 d = p.t - t.t; return sqrtf(d.x*d.x + d.y*d.y + d.z*d.z); };
        // From a little beside the right place
        Pose q = t; q.t.x += U(-.012f,.012f); q.t.y += U(-.012f,.012f); q.t = q.t * U(.95f, 1.05f); q.yaw += U(-.12f,.12f); Fit f; Both o; if (Refine(me, c, W, ga, q, f, 9, 8)) { Polish(me, c, W, ga, f); if (FitBoth(me, c, W, ga, sec, f.p, o, true)) { ++k; m1 += off(f.p); m2 += off(o.p); z1 += fabsf(f.p.t.z-t.t.z); z2 += fabsf(o.p.t.z-t.t.z); } }
        // Among everything the search comes up with
        auto L = SearchAt(me, a.data(), c, W, 0, up.x*plane.x + up.y*plane.y + up.z*plane.z, .03f, 2); float r1 = 0, w1 = 0, r2 = 0, w2 = 0; for (auto& e : L) { const bool ok = off(e.p) < .05f && fabsf(remainderf(e.p.yaw-t.yaw, 6.2831853f)) < .35f; auto t0 = std::chrono::steady_clock::now(); Both x; const bool done = FitBoth(me, c, W, ga, sec, e.p, x, false); ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-t0).count(); ++cases; const float sc = done && hypotf(x.p.t.x-e.p.t.x, x.p.t.y-e.p.t.y) < .05f ? x.Score() : 0; (ok ? r1 : w1) = std::max(ok ? r1 : w1, e.score); (ok ? r2 : w2) = std::max(ok ? r2 : w2, sc); }
        if (r1) { ++listed; first1 += r1 > w1; first2 += r2 > w2; lead1 += r1 - w1; lead2 += r2 - w2; }
    }
    printf("place error: one camera %.1f mm (distance %.1f), two %.1f mm (%.1f)\nright place in the list %d of %d; first: one camera %d, two %d; average lead %.3f -> %.3f; %.1f ms a fit\n", 1000*m1/k, 1000*z1/k, 1000*m2/k, 1000*z2/k, listed, N, first1, first2, lead1/std::max(1,listed), lead2/std::max(1,listed), ms/std::max(1,cases));
}
