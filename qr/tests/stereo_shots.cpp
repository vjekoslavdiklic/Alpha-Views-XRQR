// Writes pictures from two cameras, as "QRTracker debug" saves them: a dim, cluttered desk with two scanned items, seen by someone who sits nearly still.
// stereo_shots <folder> <mouse.eqp> <joystick.eqp> <seed> [calibration error of the right camera, degrees]. Feed them with feed_shots.py.
#define SHAPE_NO_MAIN
#include "shape_sim.cpp"
#include <string>
int main(int n, char** a) {
    const std::string d = a[1]; Mesh me[2] = { MakeMesh(FromFile(a[2])), MakeMesh(FromFile(a[3])) }; const int seed = atoi(a[4]); const float err = n > 5 ? atof(a[5])/57.3f : 0; const float floor = -.42f; Cam c{ 640, 640, 435, 320, 320 };
    struct It { V3 at; float yaw; } it[2]; rng.seed(seed); struct Bx { V3 s, at; float yaw, alb; int tex; }; std::vector<Bx> bx; float low[2] = {}; for (int i = 0; i < 2; ++i) for (V3 v : me[i].u) low[i] = std::max(low[i], -v.y);
    it[0] = { { U(-.05f,.1f), floor + low[0], U(-.62f,-.5f) }, U(-3,3) }; it[1] = { { U(.27f,.36f), floor + low[1], U(-.75f,-.65f) }, U(-3,3) }; const float base = U(45, 80);
    while (bx.size() < 14) { Bx b; b.s = { U(.03f,.16f), U(.02f,.16f), U(.03f,.16f) }; b.at = { U(-.5f,.8f), floor + b.s.y/2, U(-1.15f,-.4f) }; b.yaw = U(0,3); b.alb = U(8,130); b.tex = bx.size()%2; bool ok = true; for (int i = 0; i < 2; ++i) { const float dx = b.at.x-it[i].at.x, dz = b.at.z-it[i].at.z; ok = ok && hypotf(dx, dz) > me[i].r + .07f && !(dz > 0 && fabsf(dx) < me[i].r + .08f); } if (ok) bx.push_back(b); }
    printf("mouse %.3f %.3f %.3f yaw %.0f   joystick %.3f %.3f %.3f yaw %.0f\n", it[0].at.x, it[0].at.y, it[0].at.z, it[0].yaw*57.3f, it[1].at.x, it[1].at.y, it[1].at.z, it[1].yaw*57.3f); const float alb[2] = { U(12,22), U(25,45) };
    for (int k = 0; k < 15; ++k) { // the head: small movements only
        rng.seed(seed*100 + k); const float yaw = -.2f + U(-.06f,.06f), pitch = U(-.03f,.03f); const float hp[3] = { U(-.02f,.02f), U(-.015f,.015f), U(-.02f,.02f) }; const float cy = cosf(yaw/2), sy = sinf(yaw/2), cx = cosf(pitch/2), sx = sinf(pitch/2); const float hq[4] = { cy*sx, sy*cx, -sy*sx, cy*cx }; // turned about up, then nodding
        for (int e = 0; e < 2; ++e) { // the cameras look 30 degrees down
            const float th = 3.14159265f + .52f, q[4] = { sinf(th/2), 0, 0, cosf(th/2) }, t[3] = { e ? .032f : -.032f, -.018f, -.066f }; auto rot = [](const float* q, V3 v) { float x = 2*(q[1]*v.z-q[2]*v.y), y = 2*(q[2]*v.x-q[0]*v.z), z = 2*(q[0]*v.y-q[1]*v.x); return V3{ v.x+q[3]*x+q[1]*z-q[2]*y, v.y+q[3]*y+q[2]*x-q[0]*z, v.z+q[3]*z+q[0]*y-q[1]*x }; }; const float iq[4] = { -hq[0], -hq[1], -hq[2], hq[3] };
            auto dir = [&](V3 v) { V3 r = rot(q, rot(iq, v)); if (e) { const float ce = cosf(err), se = sinf(err); r = { ce*r.x + se*r.z, r.y, -se*r.x + ce*r.z }; } return r; }; auto cam = [&](V3 p) { const V3 l = rot(iq, V3{ p.x-hp[0], p.y-hp[1], p.z-hp[2] }); V3 r = rot(q, V3{ l.x-t[0], l.y-t[1], l.z-t[2] }); if (e) { const float ce = cosf(err), se = sinf(err); r = { ce*r.x + se*r.z, r.y, -se*r.x + ce*r.z }; } return r; };
            M3 W; for (int j = 0; j < 3; ++j) { const V3 r = dir({ j==0?1.f:0, j==1?1.f:0, j==2?1.f:0 }); W.m[j] = r.x; W.m[3+j] = r.y; W.m[6+j] = r.z; } Scene s; s.desk = 1; s.base = base; for (int i = 0; i < 2; ++i) s.o.push_back({ me[i].v, Turn(W, it[i].yaw), cam(it[i].at), alb[i], 0 }); for (auto& b : bx) s.o.push_back({ Box(0,0,0,b.s.x,b.s.y,b.s.z), Turn(W, b.yaw), cam(b.at), b.alb, b.tex });
            std::vector<uint8_t> px; rng.seed(seed*1000 + k); Render(s, c, W, cam({ 0, floor, -.6f }), px, 2, 3); char h[76] = "AVIM"; int32_t wh[3] = { 640, 640, 0 }; memcpy(h+4, wh, 12); const float in[4] = { 435, 435, 320, 320 }; memcpy(h+32, in, 16); memcpy(h+48, q, 16); memcpy(h+64, t, 12);
            FILE* f = fopen((d + "/shot_" + std::to_string(k) + (e ? "_r.bin" : ".bin")).c_str(), "wb"); fwrite(h, 76, 1, f); fwrite(hp, 4, 3, f); fwrite(hq, 4, 4, f); fwrite(px.data(), 1, px.size(), f); fclose(f);
        }
    }
}
