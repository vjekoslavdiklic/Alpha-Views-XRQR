// Repeats the shape search on pictures saved by "QRTracker debug": replay model.eqp shot_0.bin ... Writes <shot>.out.pgm with the outline drawn.
#include "../pc/stl_match.h"
#include <cstdio>
#include <string>
#include <chrono>
using namespace stl;
struct Q { double x, y, z, w; };
static Q Mul(Q a, Q b) { return { a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x, a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z }; }
static V3 Rot(Q q, V3 v) { double x = 2*(q.y*v.z-q.z*v.y), y = 2*(q.z*v.x-q.x*v.z), z = 2*(q.x*v.y-q.y*v.x); return { float(v.x+q.w*x+q.y*z-q.z*y), float(v.y+q.w*y+q.z*x-q.x*z), float(v.z+q.w*z+q.x*y-q.y*x) }; }
int main(int n, char** a) {
    std::vector<V3> v; { FILE* f = fopen(a[1], "rb"); char h[28]; int t; if (!f || fread(h, 1, 28, f) != 28) return 1; memcpy(&t, h+24, 4); v.resize(t*3); if (fread(v.data(), 12, v.size(), f) != v.size()) return 1; fclose(f); } Mesh me = MakeMesh(v);
    for (int i = 2; i < n; ++i) {
        FILE* f = fopen(a[i], "rb"); char h[104]; if (!f || fread(h, 1, 104, f) != 104) continue; int w, ht; float k[11], hd[7]; memcpy(&w, h+4, 4); memcpy(&ht, h+8, 4); memcpy(k, h+32, 44); memcpy(hd, h+76, 28); std::vector<uint8_t> px(w*ht); if (fread(px.data(), 1, px.size(), f) != px.size()) continue; fclose(f);
        Q hc{ k[4], k[5], k[6], k[7] }, hq{ hd[3], hd[4], hd[5], hd[6] }, wc = Mul(hc, { -hq.x, -hq.y, -hq.z, hq.w }); M3 W; for (int c = 0; c < 3; ++c) { V3 r = Rot(wc, { c==0?1.f:0, c==1?1.f:0, c==2?1.f:0 }); W.m[c] = r.x; W.m[3+c] = r.y; W.m[6+c] = r.z; }
        Cam c{ w, ht, (k[0]+k[1])/2, k[2], k[3] }; auto t0 = std::chrono::steady_clock::now(); Found r; int ring = 0; for (; ring < 3; ++ring) { r = Search(me, px.data(), c, W, .25f, .85f, 0, ring); if (r.Sure() || getenv("LEVEL")) break; } double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-t0).count();
        Q ch{ -hc.x, -hc.y, -hc.z, hc.w }; V3 e = Rot(ch, r.p.t); e = e + V3{ k[8], k[9], k[10] }; e = Rot(hq, e) + V3{ hd[0], hd[1], hd[2] };
        printf("%s %s score %.2f (runner-up %.2f, edge %.2f full %.2f) camera %.2f %.2f %.2f  room %.3f %.3f %.3f  yaw %.0f lean %.0f ring %d  %.0f ms\n", a[i], r.Sure() ? "FOUND" : "-", r.score, r.second, r.inliers, r.full, r.p.t.x, r.p.t.y, r.p.t.z, e.x, e.y, e.z, r.p.yaw*57.3f, hypotf(r.p.tx, r.p.tz)*57.3f, ring, ms);
        std::vector<Pt> P; if (Outline(me, c, W, r.p, 400, P)) for (auto& q : P) { int x = int(q.x), y = int(q.y); if (x >= 0 && y >= 0 && x < w && y < ht) px[y*w+x] = 255; }
        f = fopen((std::string(a[i]) + ".out.pgm").c_str(), "wb"); fprintf(f, "P5 %d %d 255\n", w, ht); fwrite(px.data(), 1, px.size(), f); fclose(f);
    }
}
