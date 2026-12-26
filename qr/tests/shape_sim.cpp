#include "../pc/stl_match.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace stl; static std::mt19937 rng(7); static float U(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
static void Tri(std::vector<V3>& o, V3 a, V3 b, V3 c) { o.push_back(a); o.push_back(b); o.push_back(c); }
static std::vector<V3> Box(float cx, float cy, float cz, float a, float b, float c) { std::vector<V3> o; V3 v[8]; for (int i = 0; i < 8; ++i) v[i] = { cx+(i&1?a:-a)/2, cy+(i&2?b:-b)/2, cz+(i&4?c:-c)/2 }; int q[6][4] = {{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}}; for (auto& f : q) { Tri(o, v[f[0]], v[f[1]], v[f[2]]); Tri(o, v[f[0]], v[f[2]], v[f[3]]); } return o; }
static std::vector<V3> Mouse() { std::vector<V3> o; const int A = 48, B = 16; auto P = [&](int i, int j) { float a = i*6.2831853f/A, b = j*1.5707963f/B; float s = powf(cosf(b), .45f), y = .038f*powf(sinf(b), .8f), z = .058f*s*sinf(a), w = .034f*(1 - .16f*cosf(z/.058f*3.1f))*(1+.12f*z/.058f); y *= 1 + .25f*z/.058f; return V3{ w*s*cosf(a), y-.019f, z }; }; for (int i = 0; i < A; ++i) for (int j = 0; j < B; ++j) { Tri(o, P(i,j), P(i+1,j), P(i+1,j+1)); Tri(o, P(i,j), P(i+1,j+1), P(i,j+1)); } return o; }
static std::vector<V3> Joy() { std::vector<V3> o = Box(0, -.09f, 0, .17f, .045f, .19f); auto add = [&](std::vector<V3> b) { o.insert(o.end(), b.begin(), b.end()); }; for (int i = 0; i < 9; ++i) { float t = i/8.f; add(Box(.004f*sinf(t*5), -.065f+t*.17f, -.02f*t, .036f+.012f*fabsf(t-.6f), .024f, .042f)); } add(Box(.0f, .105f, -.03f, .055f, .035f, .06f)); add(Box(-.055f, -.055f, .05f, .02f, .03f, .035f)); return o; }
static std::vector<V3> FromFile(const char* p) { std::vector<V3> v; FILE* f = fopen(p, "rb"); char h[28]; if (!f || fread(h, 1, 28, f) != 28) return v; int n; memcpy(&n, h + 24, 4); v.resize(size_t(n) * 3); if (fread(v.data(), 12, v.size(), f) != v.size()) v.clear(); fclose(f); return v; }
struct Obj { std::vector<V3> v; M3 R; V3 t; float alb; int tex; };
struct Scene { std::vector<Obj> o; int desk; float base; };
static void Render(const Scene& s, const Cam& c, const M3& W, V3 plane, std::vector<uint8_t>& out, float blur, float noise) {
    Cam h{ c.w*2, c.h*2, c.f*2, c.cx*2, c.cy*2 }; std::vector<float> im(h.w*h.h), z(h.w*h.h, 1e9f); V3 up{ W.m[1], W.m[4], W.m[7] }; float k = up.x*plane.x + up.y*plane.y + up.z*plane.z; V3 light{ .35f, .85f, .4f };
    float ph = U(0, 9);
    for (int y = 0; y < h.h; ++y) for (int x = 0; x < h.w; ++x) { V3 d{ (x+.5f-h.cx)/h.f, (y+.5f-h.cy)/h.f, 1 }; float q = up.x*d.x+up.y*d.y+up.z*d.z, l = k/q; float v = 70 + 20*sinf(x*.004f+ph); if (q*k > 0 && l < 1.6f) { V3 a = d*l; // room coordinates on the desk
                float X = W.m[0]*a.x+W.m[3]*a.y+W.m[6]*a.z, Z = W.m[2]*a.x+W.m[5]*a.y+W.m[8]*a.z; v = s.base; if (s.desk == 1) v *= 1 + .16f*sinf(X*90 + 3*sinf(Z*7+ph) + ph) + .08f*sinf(X*310+Z*9); if (s.desk == 2) v *= (int(floorf(X*22)+floorf(Z*22)) & 1) ? 1.25f : .8f; v *= 1 + .25f*(X+.2f) - .2f*Z;
                for (auto& o : s.o) { float sx = a.x-o.t.x, sy = a.y-o.t.y, sz = a.z-o.t.z, hh = sx*up.x+sy*up.y+sz*up.z; float dx = sx-hh*up.x, dy = sy-hh*up.y, dz = sz-hh*up.z, r = sqrtf(dx*dx+dy*dy+dz*dz); v *= 1 - .3f*expf(-r*r/.004f); } z[y*h.w+x] = l; } im[y*h.w+x] = v; }
    for (auto& o : s.o) for (size_t i = 0; i + 2 < o.v.size(); i += 3) { V3 p[3], n; float X[3], Y[3]; for (int j = 0; j < 3; ++j) { p[j] = o.R*o.v[i+j] + o.t; if (p[j].z < .05f) goto skip; X[j] = h.f*p[j].x/p[j].z+h.cx; Y[j] = h.f*p[j].y/p[j].z+h.cy; }
        { V3 a = o.v[i], b = o.v[i+1], q = o.v[i+2], e{b.x-a.x,b.y-a.y,b.z-a.z}, f{q.x-a.x,q.y-a.y,q.z-a.z}; n = { e.y*f.z-e.z*f.y, e.z*f.x-e.x*f.z, e.x*f.y-e.y*f.x }; float l = sqrtf(n.x*n.x+n.y*n.y+n.z*n.z)+1e-12f; float sh = .35f + .65f*fabsf(n.x*light.x+n.y*light.y+n.z*light.z)/l; float A = (X[1]-X[0])*(Y[2]-Y[0])-(Y[1]-Y[0])*(X[2]-X[0]); if (fabsf(A) < 1e-9f) continue;
          int x0 = std::max(0, (int)std::min({X[0],X[1],X[2]})), x1 = std::min(h.w-1, (int)std::max({X[0],X[1],X[2]})+1), y0 = std::max(0, (int)std::min({Y[0],Y[1],Y[2]})), y1 = std::min(h.h-1, (int)std::max({Y[0],Y[1],Y[2]})+1);
          for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) { float u = x+.5f, v = y+.5f, l1 = ((u-X[0])*(Y[2]-Y[0])-(v-Y[0])*(X[2]-X[0]))/A, l2 = ((X[1]-X[0])*(v-Y[0])-(Y[1]-Y[0])*(u-X[0]))/A, l0 = 1-l1-l2; if (l0 < -1e-4f || l1 < -1e-4f || l2 < -1e-4f) continue; float d = 1/(l0/p[0].z+l1/p[1].z+l2/p[2].z); if (d >= z[y*h.w+x]) continue; z[y*h.w+x] = d; float w = o.alb*sh; if (o.tex) { V3 m = a*l0+b*l1+q*l2; if (fmodf(fabsf(m.x)*52.6f, 1) < .12f || fmodf(fabsf(m.z)*52.6f, 1) < .12f) w *= .35f; } im[y*h.w+x] = w; } }
        skip:; }
    Grey a; a.w = h.w; a.h = h.h; a.v = im; int nb = (int)blur; for (int i = 0; i < nb; ++i) a = Blur(a); a = Half(a); out.resize(c.w*c.h); std::normal_distribution<float> N(0, noise); for (int i = 0; i < c.w*c.h; ++i) out[i] = (uint8_t)std::max(0.f, std::min(255.f, a.v[i]+N(rng)));
}
#ifndef SHAPE_NO_MAIN
// shape_sim [pictures] [folder for sample pictures] [model.eqp]
int main(int ac, char** av) {
    int n = ac > 1 ? atoi(av[1]) : 40; Cam c{ 640, 480, 435, 320, 240 }; const char* nm[2] = { "mouse", "joystick" }; const char* dn[3] = { "plain desk", "wood grain", "checked cloth" };
    const bool own = ac > 3; if (own) nm[0] = "yours";
    for (int ob = 0; ob < (own ? 1 : 2); ++ob) { Mesh me = MakeMesh(own ? FromFile(av[3]) : ob ? Joy() : Mouse()); float half = 0; for (V3 q : me.v) half = std::max(half, -q.y);
        for (int desk = 0; desk < 3; ++desk) for (int clutter = 0; clutter < 2; ++clutter) for (int present = 1; present >= 0; --present) {
            int ok = 0; std::vector<float> mm, dep, sc, sc2, bad; double ms = 0;
            for (int i = 0; i < n; ++i) {
                float pitch = U(.55f, 1.0f), roll = U(-.08f, .08f), dist = U(.42f, .75f); // looking down 30 to 57 degrees
                float cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll); M3 A{ { 1,0,0, 0,-cp,sp, 0,-sp,-cp } }, B{ { cr,-sr,0, sr,cr,0, 0,0,1 } }, W; // room -> camera
                for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) { W.m[3*a+b] = 0; for (int k = 0; k < 3; ++k) W.m[3*a+b] += B.m[3*a+k]*A.m[3*k+b]; }
                Pose t; t.yaw = U(-.6f, .6f); t.t = { U(-.28f,.28f)*dist, U(-.18f,.18f)*dist, dist }; V3 up{ W.m[1], W.m[4], W.m[7] }, plane = t.t + up*(-half);
                Scene s; s.desk = desk; s.base = U(60, 190); float alb = s.base > 120 ? U(18, 60) : U(120, 210); if (present) s.o.push_back({ me.v, Turn(W, t.yaw), t.t, alb, 0 });
                if (clutter) for (int k = 0; k < 5; ++k) { float a = U(.03f,.10f), b = U(.01f,.05f), d = U(.03f,.12f); if (k == 0) { a = .40f; b = .025f; d = .14f; } float X = U(-.35f,.35f), Z = U(-.25f,.2f); if (k == 0) Z = -.24f; if (k && hypotf(X, Z) < .13f) { X += X < 0 ? -.13f : .13f; } V3 r{X, b/2, Z}; s.o.push_back({ Box(0,0,0,a,b,d), Turn(W, k ? U(-1,1) : 0), W*r + plane, U(25,220), k == 0 }); }
                std::vector<uint8_t> px; Render(s, c, W, plane, px, U(1, 4), 3); if (i == 0 && ac > 2) { char f[80]; snprintf(f, 80, "%s/%d_%d_%d_%d.pgm", av[2], ob, desk, clutter, present); FILE* o = fopen(f, "wb"); fprintf(o, "P5 640 480 255\n"); fwrite(px.data(), 1, px.size(), o); fclose(o); }
                auto t0 = std::chrono::steady_clock::now(); Found f = Search(me, px.data(), c, W); ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-t0).count();
                if (!present) { bad.push_back(f.score); continue; }
                float e = f.ok ? hypotf(f.p.t.x/f.p.t.z-t.t.x/t.t.z, f.p.t.y/f.p.t.z-t.t.y/t.t.z)*dist*1000 : 999, dz = fabsf(f.p.t.z-t.t.z)*1000; if (e < 12 && dz < 50) { ++ok; mm.push_back(e); dep.push_back(dz); sc.push_back(f.score); } else sc2.push_back(f.score);
            }
            auto q = [](std::vector<float> v, float p) { if (v.empty()) return -1.f; std::sort(v.begin(), v.end()); return v[size_t(p*(v.size()-1))]; };
            if (present) printf("%-8s %-13s %-9s right %2d/%d  sideways %.1f mm  depth %.0f mm  score low/mid %.2f/%.2f  wrong-answer score max %.2f  %.0f ms\n", nm[ob], dn[desk], clutter ? "cluttered" : "clear", ok, n, q(mm,.5f), q(dep,.5f), q(sc,.1f), q(sc,.5f), q(sc2,1), ms/n);
            else printf("%-8s %-13s %-9s item absent: score mid %.2f, max %.2f\n", nm[ob], dn[desk], clutter ? "cluttered" : "clear", q(bad,.5f), q(bad,1)); fflush(stdout);
        } }
}
#endif
