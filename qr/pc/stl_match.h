// Finds a known 3D model in a grey camera picture, without markers. The item stands upright on something level, and which way
// is up is known from the headset, so only its place (3 numbers) and its turn (1) are searched.
// 1. The model's outline is drawn for many turns and distances and slid over the picture's edges (oriented chamfer matching).
// 2. The best candidates are fitted to the picture's edges at full size.
// 3. The result is scored; a weak or ambiguous one is refused.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>
namespace stl {
struct V3 { float x, y, z; };
static inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
struct M3 { float m[9]; V3 operator*(V3 v) const { return { m[0]*v.x + m[1]*v.y + m[2]*v.z, m[3]*v.x + m[4]*v.y + m[5]*v.z, m[6]*v.x + m[7]*v.y + m[8]*v.z }; } };
struct Cam { int w, h; float f, cx, cy; };                 // picture: x right, y down, z forward
struct Pose { V3 t{}; float yaw = 0, tx = 0, tz = 0; };    // middle in camera axes; turn about the room's up axis; small tilts, for what "up" is off by
struct Found { bool ok = false; Pose p; float score = 0, second = 0, inliers = 0, contrast = 0, full = 1;
    // Limits from real pictures (see qr/README.md)
    bool Sure() const { float k = hypotf(p.tx, p.tz) > .17f ? 1.f : 0.f; // tilted ones have more ways to go wrong
        return ok && ((full >= .78f && score >= .80f + .04f*k && score - second > .10f + .02f*k) || (full < .78f && inliers >= .67f + .03f*k && score - second > .10f + .02f*k)); } };
struct Pt { float x, y, nx, ny; };                         // outline point and outward direction
struct Mesh { std::vector<V3> v; float r = 0; std::vector<V3> u; std::vector<int> ix; struct Side { int a, b, l, r; }; std::vector<Side> side; }; // side: triangle edges, with the triangles left and right (-1 = none). triangles, metres, middle at 0, room axes (x right, y up, z to the viewer); u, ix: the same with shared corners

static M3 Turn(const M3& W, float yaw) { // room -> camera, after turning the model about up
    float c = cosf(yaw), s = sinf(yaw); M3 o;
    for (int i = 0; i < 3; ++i) { float a = W.m[3*i], b = W.m[3*i+1], d = W.m[3*i+2]; o.m[3*i] = a*c - d*s; o.m[3*i+1] = b; o.m[3*i+2] = a*s + d*c; }
    return o;
}
static M3 Tilt(const M3& W, float a, float b) { // W after small turns about the room's x and z
    float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b); const float T[9] = { cb, -sb, 0, ca*sb, ca*cb, -sa, sa*sb, sa*cb, ca }; M3 o;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o.m[3*i+j] = W.m[3*i]*T[j] + W.m[3*i+1]*T[3+j] + W.m[3*i+2]*T[6+j]; return o;
}
// The model's outer outline in the picture, n points spread evenly.
static bool Outline(const Mesh& me, const Cam& c, const M3& W, const Pose& p, int n, std::vector<Pt>& out) {
    static thread_local std::vector<float> q; static thread_local std::vector<uint8_t> g; static thread_local std::vector<int> e;
    M3 R = Turn(p.tx || p.tz ? Tilt(W, p.tx, p.tz) : W, p.yaw); const size_t N = me.u.size(); q.resize(N * 2); float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, zmin = 1e9f;
    { const V3* u = me.u.data(); float* o = q.data(); for (size_t i = 0; i < N; ++i) { V3 a = R * u[i] + p.t; zmin = std::min(zmin, a.z); float k = c.f / a.z, x = a.x*k + c.cx, y = a.y*k + c.cy; o[2*i] = x; o[2*i+1] = y; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } }
    if (!(zmin >= 0.05f)) return false;
    float ext = std::max(x1 - x0, y1 - y0); if (!(ext > 6) || ext > 4000) return false;
    float s = std::min(4.0f, std::max(1.0f, 150 / ext)); int w = int((x1 - x0) * s) + 5, h = int((y1 - y0) * s) + 5; if (ext * s > 700) return false;
    g.assign(size_t(w) * h, 0); for (size_t i = 0; i < N; ++i) { float& X = q[2*i]; float& Y = q[2*i+1]; X = (X - x0) * s + 2; Y = (Y - y0) * s + 2; }
    // Only edges between a triangle facing the camera and one facing away (or a rim) can lie on the outline: drawing just those is many times faster than filling them all.
    static thread_local std::vector<uint8_t> face; const size_t nt = me.ix.size() / 3; face.resize(nt + 1); { const float* Q = q.data(); const int* I = me.ix.data(); for (size_t i = 0; i < nt; ++i) { const float *A = Q + 2*I[3*i], *B = Q + 2*I[3*i+1], *C = Q + 2*I[3*i+2]; face[i] = (B[0]-A[0])*(C[1]-A[1]) > (B[1]-A[1])*(C[0]-A[0]); } }
    for (const auto& d : me.side) {
        if (d.r >= 0 && face[d.l] == face[d.r]) continue; float x = q[2*d.a], y = q[2*d.a+1], dx = q[2*d.b] - x, dy = q[2*d.b+1] - y; int k = int(std::max(fabsf(dx), fabsf(dy))) + 1; dx /= k; dy /= k;
        for (int i = 1; i < k; ++i) g[size_t(int(y + dy*i))*w + int(x + dx*i)] = 1;
        g[size_t(int(q[2*d.a+1]))*w + int(q[2*d.a])] = g[size_t(int(q[2*d.b+1]))*w + int(q[2*d.b])] = 1;
    }
    int st = -1; for (int i = 0; i < w*h && st < 0; ++i) if (g[i]) st = i; if (st < 0) return false;
    // Walk round the outside (8-neighbour border following)
    static const int dx[8] = {1,1,0,-1,-1,-1,0,1}, dy[8] = {0,1,1,1,0,-1,-1,-1}; e.clear(); int cur = st, d = 7;
    for (int k = 0; k < 6000; ++k) { e.push_back(cur); int x = cur % w, y = cur / w, i; for (i = 0; i < 8; ++i) { int j = (d + 6 + i) % 8, X = x + dx[j], Y = y + dy[j]; if (X >= 0 && Y >= 0 && X < w && Y < h && g[size_t(Y)*w + X]) { cur = Y*w + X; d = j; break; } } if (i == 8 || (cur == st && k > 2)) break; }
    const int L = (int)e.size(); if (L < 12) return false; out.clear(); const int sp = std::max(2, L / 60), hs = sp/2, pad = sp + 1; if (L < pad) return false;
    // Coordinates and running sums, wrapped round at both ends, so each average is one subtraction
    static thread_local std::vector<int> ex, ey, ax, ay; ex.resize(L + 2*pad); ey.resize(L + 2*pad); ax.resize(L + 2*pad + 1); ay.resize(L + 2*pad + 1); for (int i = 0; i < L; ++i) { int y = e[i] / w; ey[i+pad] = y; ex[i+pad] = e[i] - y*w; } for (int i = 0; i < pad; ++i) { ex[i] = ex[i+L]; ey[i] = ey[i+L]; ex[L+pad+i] = ex[pad+i]; ey[L+pad+i] = ey[pad+i]; }
    ax[0] = ay[0] = 0; for (int i = 0; i < L + 2*pad; ++i) { ax[i+1] = ax[i] + ex[i]; ay[i+1] = ay[i] + ey[i]; } const float m = 1.f / (hs*2 + 1), is = 1 / s;
    for (int i = 0; i < n; ++i) { int k = int((long long)i * L / n) + pad; float tx = float(ex[k+sp] - ex[k-sp]), ty = float(ey[k+sp] - ey[k-sp]), l = sqrtf(tx*tx + ty*ty); if (l < .5f) continue; tx /= l; ty /= l;
        float nx = ty, ny = -tx, X = (ax[k+hs+1] - ax[k-hs]) * m, Y = (ay[k+hs+1] - ay[k-hs]) * m; out.push_back({ (X + .5f - 2)*is + x0, (Y + .5f - 2)*is + y0, nx, ny }); }
    return (int)out.size() > n * 3 / 4;
}
struct Grey { int w = 0, h = 0; std::vector<float> v; float glare = 999; float at(float x, float y) const { x -= .5f; y -= .5f; int i = (int)floorf(x), j = (int)floorf(y); if (i < 0 || j < 0 || i >= w-1 || j >= h-1) return NAN; float a = x-i, b = y-j; const float* p = &v[size_t(j)*w+i]; return (1-b)*((1-a)*p[0]+a*p[1]) + b*((1-a)*p[w]+a*p[w+1]); } };
// In a dim room, a lit screen is far brighter than anything else. What it shows isn't really there (it may even be our own cutout, in a mirror window).
static void SetGlare(Grey& g) { if (g.v.empty()) return; std::vector<float> s; for (size_t i = 0; i < g.v.size(); i += 37) s.push_back(g.v[i]); std::nth_element(s.begin(), s.begin() + s.size()/2, s.end()); const float m = s[s.size()/2]; g.glare = m < 90 ? std::max(170.f, 2.5f*m) : 999; }
static Grey Blur(const Grey& a) { Grey t = a, o = a; for (int y = 0; y < a.h; ++y) for (int x = 1; x < a.w-1; ++x) t.v[y*a.w+x] = .25f*a.v[y*a.w+x-1] + .5f*a.v[y*a.w+x] + .25f*a.v[y*a.w+x+1]; o = t; for (int y = 1; y < a.h-1; ++y) for (int x = 0; x < a.w; ++x) o.v[y*a.w+x] = .25f*t.v[(y-1)*a.w+x] + .5f*t.v[y*a.w+x] + .25f*t.v[(y+1)*a.w+x]; return o; }
static Grey Half(const Grey& a) { Grey o; o.w = a.w/2; o.h = a.h/2; o.v.resize(o.w*o.h); for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) { const float* p = &a.v[2*y*a.w + 2*x]; o.v[y*o.w+x] = (p[0]+p[1]+p[a.w]+p[a.w+1])/4; } return o; }

static const int BINS = 8; static const float CAP = 6;
struct Edges { int w, h; std::vector<uint8_t> dt[BINS]; }; // distance to the nearest edge of about this direction, in quarter pixels
static Edges FindEdges(const Grey& g0) {
    Grey g = Blur(g0); int w = g.w, h = g.h; std::vector<float> m(w*h, 0), gx(w*h, 0), gy(w*h, 0);
    for (int y = 1; y < h-1; ++y) for (int x = 1; x < w-1; ++x) { int i = y*w+x; const float* p = &g.v[i]; // a contrast ratio, so dark places count as well as bright ones
        float k = 1 / (12 + g.v[i]); gx[i] = k*(p[1-w]+2*p[1]+p[1+w]-p[-1-w]-2*p[-1]-p[-1+w]); gy[i] = k*(p[w-1]+2*p[w]+p[w+1]-p[-w-1]-2*p[-w]-p[-w+1]); m[i] = hypotf(gx[i], gy[i]); }
    // What counts as an edge is decided for each part of the picture: next to a bright screen, a dark item on a dim desk still has edges.
    const int TS = 32; int tw = (w + TS - 1)/TS, tt = (h + TS - 1)/TS; std::vector<float> lt(tw*tt), s; for (int y = 0; y < tt; ++y) for (int x = 0; x < tw; ++x) { s.clear(); for (int j = std::max(0, y*TS-TS/2); j < std::min(h, (y+1)*TS+TS/2); j += 2) for (int i = std::max(0, x*TS-TS/2); i < std::min(w, (x+1)*TS+TS/2); i += 2) s.push_back(m[j*w+i]); size_t k = s.size()*80/100; std::nth_element(s.begin(), s.begin()+k, s.end()); lt[y*tw+x] = std::min(.45f, std::max(.075f, s[k])); }
    auto Th = [&](int x, int y) { float u = std::max(0.f, std::min(tw-1.001f, (x+.5f)/TS-.5f)), v = std::max(0.f, std::min(tt-1.001f, (y+.5f)/TS-.5f)); int i = (int)u, j = (int)v, i2 = std::min(tw-1, i+1), j2 = std::min(tt-1, j+1); u -= i; v -= j; return (1-v)*((1-u)*lt[j*tw+i]+u*lt[j*tw+i2]) + v*((1-u)*lt[j2*tw+i]+u*lt[j2*tw+i2]); };
    Edges E; E.w = w; E.h = h; std::vector<float> d(w*h);
    std::vector<int8_t> bin(w*h, -1);
    for (int y = 2; y < h-2; ++y) for (int x = 2; x < w-2; ++x) { int i = y*w+x; if (m[i] < Th(x, y)) continue; float a = gx[i]/m[i], b = gy[i]/m[i]; int ox = (int)lroundf(a), oy = (int)lroundf(b); if (m[i] < m[i+oy*w+ox] || m[i] < m[i-oy*w-ox]) continue; float an = atan2f(b, a); if (an < 0) an += 3.14159265f; bin[i] = int(an/3.14159265f*BINS + .5f) % BINS; }
    for (int b = 0; b < BINS; ++b) {
        for (int i = 0; i < w*h; ++i) { int q = bin[i] < 0 ? 9 : std::abs(bin[i]-b); if (q > BINS/2 && q < 9) q = BINS-q; d[i] = q <= 1 ? 0 : 99; }
        for (int y = 1; y < h; ++y) for (int x = 1; x < w-1; ++x) { int i = y*w+x; d[i] = std::min({d[i], d[i-1]+1, d[i-w]+1, d[i-w-1]+1.4f, d[i-w+1]+1.4f}); }
        for (int y = h-2; y >= 0; --y) for (int x = w-2; x > 0; --x) { int i = y*w+x; d[i] = std::min({d[i], d[i+1]+1, d[i+w]+1, d[i+w+1]+1.4f, d[i+w-1]+1.4f}); }
        E.dt[b].resize(w*h);
        // Less what is usual around there: in text or a keyboard, being near an edge means nothing.
        const int B = 14; std::vector<double> in(size_t(w+1)*(h+1), 0); for (int y = 0; y < h; ++y) { double q = 0; for (int x = 0; x < w; ++x) { q += std::min(CAP, d[y*w+x]); in[size_t(y+1)*(w+1)+x+1] = in[size_t(y)*(w+1)+x+1] + q; } }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { int x0 = std::max(0, x-B), x1 = std::min(w, x+B+1), y0 = std::max(0, y-B), y1 = std::min(h, y+B+1); double av = (in[size_t(y1)*(w+1)+x1]-in[size_t(y0)*(w+1)+x1]-in[size_t(y1)*(w+1)+x0]+in[size_t(y0)*(w+1)+x0])/((x1-x0)*(y1-y0)); E.dt[b][y*w+x] = uint8_t(4*(std::min(CAP, d[y*w+x]) + .8f*(CAP - (float)av))); }
    }
    return E;
}
// The picture's brightness along an outline point's normal, every half pixel from -(reach+1) on; returns how many. Two samples 4 apart are 2 pixels apart.
static inline int Along(const Grey& g, const Pt& a, float reach, float* v) {
    const int n = int(2*reach/.5f + 1e-4f) + 5; float x = a.x - a.nx*(reach+1) - .5f, y = a.y - a.ny*(reach+1) - .5f, dx = a.nx*.5f, dy = a.ny*.5f; const int w = g.w; const float* G = g.v.data();
    const float X = x + dx*(n-1), Y = y + dy*(n-1); const bool in = std::min(x, X) >= 0 && std::min(y, Y) >= 0 && std::max(x, X) < w-1.01f && std::max(y, Y) < g.h-1.01f;
    if (in) for (int i = 0; i < n; ++i) { float u = x + dx*i, t = y + dy*i; int ix = (int)u, iy = (int)t; float p = u-ix, q = t-iy; const float* b = G + size_t(iy)*w + ix; v[i] = (1-q)*((1-p)*b[0]+p*b[1]) + q*((1-p)*b[w]+p*b[w+1]); }
    else for (int i = 0; i < n; ++i) v[i] = g.at(x + dx*i + .5f, y + dy*i + .5f);
    return n - 4;
}
// For each point of P: how far the nearest similar point of T is along P's normal (0 when none is within sqrt(most) pixels).
struct Near { std::vector<float> x, y, nx, ny; void Set(const std::vector<Pt>& T) { size_t n = T.size(); x.resize(n); y.resize(n); nx.resize(n); ny.resize(n); for (size_t i = 0; i < n; ++i) x[i] = T[i].x, y[i] = T[i].y, nx[i] = T[i].nx, ny[i] = T[i].ny; }
    float Get(const Pt& a, float most) const { const int n = (int)x.size(); static thread_local std::vector<float> d; d.resize(n + 8); float* D = d.data(); const float *X = x.data(), *Y = y.data(), *U = nx.data(), *V = ny.data(); const float ax = a.x, ay = a.y, bx = a.nx, by = a.ny;
        for (int i = 0; i < n; ++i) { float ux = X[i]-ax, uy = Y[i]-ay, dd = ux*ux + uy*uy, c = U[i]*bx + V[i]*by; D[i] = c > .6f ? dd : 1e9f; }
        float bd = most; int at = -1; for (int i = 0; i < n; ++i) if (D[i] < bd) bd = D[i], at = i; return at < 0 ? 0 : (X[at]-ax)*bx + (Y[at]-ay)*by; } };
struct Fit { Pose p; float score = 0, in = 0, con = 0, full = 1, lit = 0; }; // lit: how much of the outline is on something glaring, like a screen
// How much of its hull the outline fills: about 0.95 for a mouse, 0.6 for a joystick. A shape with character can't be mistaken for a
// box or a shadow, so there the outline itself is enough, and it may be dark in one place and light in another.
static float Fullness(const std::vector<Pt>& P) {
    auto area = [](const std::vector<Pt>& q) { float a = 0; for (size_t i = 0, j = q.size()-1; i < q.size(); j = i++) a += q[j].x*q[i].y - q[i].x*q[j].y; return fabsf(a)/2; };
    std::vector<Pt> s = P, h; std::sort(s.begin(), s.end(), [](const Pt& a, const Pt& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); }); auto cr = [](const Pt& o, const Pt& a, const Pt& b) { return (a.x-o.x)*(b.y-o.y)-(a.y-o.y)*(b.x-o.x); };
    for (int pass = 0; pass < 2; ++pass) { size_t base = h.size(); for (auto& q : s) { while (h.size() >= base+2 && cr(h[h.size()-2], h.back(), q) <= 0) h.pop_back(); h.push_back(q); } h.pop_back(); std::reverse(s.begin(), s.end()); }
    float H = area(h); return H > 1 ? area(P)/H : 1;
}
static bool Score(const Mesh& me, const Cam& c, const M3& W, const Grey& g, Pose p, Fit& o) {
    std::vector<Pt> P;
    if (!Outline(me, c, W, p, 120, P)) return false;
    int in = 0, cnt = 0, lit = 0; float con = 0; double si = 0, so = 0, si2 = 0, so2 = 0; int k = 0, pos = 0;
    for (const Pt& a : P) {
        float best = 0, off = 9, sg = 0, v_[64]; const int nv = Along(g, a, 3, v_); for (int i = 0; i < nv; ++i) { const float s = -3 + .5f*i, l = v_[i], r = v_[i+4]; if (!(l >= 0) || !(r >= 0)) continue; float q = (r-l)/(12+(r+l)/2); if (fabsf(q) > best) { best = fabsf(q); off = s; sg = q; } }
        float u = g.at(a.x - a.nx*5, a.y - a.ny*5), v = g.at(a.x + a.nx*5, a.y + a.ny*5); if (!(u >= 0) || !(v >= 0)) continue; ++cnt; lit += std::max(u, v) > g.glare; u = logf(12+u); v = logf(12+v); si += u; so += v; si2 += u*u; so2 += v*v; ++k;
        if (best > .10f && fabsf(off) <= 1.5f) { ++in; con += std::min(best, .6f); pos += sg > 0; }
    }
    if (cnt < 90) return false;
    double mi = si/k, mo = so/k, sd = sqrt(std::max(1e-6, (si2/k - mi*mi + so2/k - mo*mo)/2)); float sep = float(std::min(2.5, fabs(mi-mo)/(sd+.08)))/2.5f;
    float pol = in ? fabsf(2.f*pos/in - 1) : 0; // one side brighter all the way round
    o.lit = float(lit)/cnt; o.p = p; o.in = float(in)/cnt; o.con = con/std::max(1, in); o.score = o.in * (.40f + .30f*sep + .30f*pol);
    o.full = Fullness(P); if (o.full < .78f) o.score = std::max(o.score, o.in * (.80f + .20f*(.5f*sep + .5f*pol))); // a telling outline counts by itself
    return true;
}
// Moves the pose until the model's outline lies on the picture's edges, then scores it.
static bool Refine(const Mesh& me, const Cam& c, const M3& W, const Grey& g, Pose p, Fit& o, float reach0 = 9, int rounds = 12) {
    std::vector<Pt> P, Q[4]; const int n = 90;
    for (int it = 0; it < rounds; ++it) {
        if (!Outline(me, c, W, p, n, P)) return false;
        float H[4][4] = {}, b[4] = {}, reach = std::max(2.5f, reach0 * powf(.8f, float(it)));
        // How each outline point moves with x, y, distance, turn: by drawing the outline's 3D effect numerically on its middle
        const float z = p.t.z, ex = 2 / c.f * z; Pose S[4]; for (int k = 0; k < 4; ++k) S[k] = p; S[0].t.x += ex; S[1].t.y += ex; float dz = 3 * z / 100; S[2].t = p.t * (1 + dz/z); S[3].yaw += .05f;
        const float st[4] = { ex, ex, dz, .05f }; static thread_local std::vector<Pt> T;
        if (!Outline(me, c, W, S[3], n*4, T)) return false; static thread_local Near nr; nr.Set(T);
        for (const Pt& a : P) {
            float best = 0, off = 0, v_[96]; const int nv = Along(g, a, reach, v_);
            for (int i = 0; i < nv; ++i) { const float s = -reach + .5f*i, l = v_[i], r = v_[i+4]; if (!(l >= 0) || !(r >= 0)) continue; float q = fabsf(r-l)/(12+(r+l)/2) * (1 - .5f*fabsf(s)/reach); if (q > best) { best = q; off = s; } }
            if (best < .07f) continue;
            float J[4]; J[0] = a.nx * c.f/z * st[0]; J[1] = a.ny * c.f/z * st[1]; // moves about like the middle does
            float px = c.f*p.t.x/z + c.cx, py = c.f*p.t.y/z + c.cy; J[2] = -(a.nx*(a.x-px) + a.ny*(a.y-py)) * (dz/z) / (1 + dz/z);
            J[3] = nr.Get(a, 400);
            float w = best * std::max(0.f, 1 - off*off/(reach*reach*1.2f)); for (int i = 0; i < 4; ++i) { b[i] += w*J[i]*off; for (int j = 0; j < 4; ++j) H[i][j] += w*J[i]*J[j]; }
        }
        float tr = H[0][0]+H[1][1]+1e-6f; H[0][0] += tr*.01f; H[1][1] += tr*.01f; H[2][2] += tr*.004f; H[3][3] += tr*.02f;
        for (int i = 0; i < 4; ++i) for (int j = i+1; j < 4; ++j) { float f = H[j][i]/H[i][i]; for (int k = i; k < 4; ++k) H[j][k] -= f*H[i][k]; b[j] -= f*b[i]; }
        float x[4]; for (int i = 3; i >= 0; --i) { x[i] = b[i]; for (int k = i+1; k < 4; ++k) x[i] -= H[i][k]*x[k]; x[i] = std::max(-4.f, std::min(4.f, x[i]/H[i][i])); }
        p.t.x += x[0]*st[0]; p.t.y += x[1]*st[1]; p.t = p.t * (1 + x[2]*dz/z); p.yaw += x[3]*st[3];
        if (!(p.t.z > .15f && p.t.z < 2)) return false;
    }
    return Score(me, c, W, g, p, o);
}
// All six numbers at once, for the best few: takes up the small error in "up" too.
static bool Polish(const Mesh& me, const Cam& c, const M3& W, const Grey& g, Fit& f) {
    Pose p = f.p; const float ax = p.tx, az = p.tz; std::vector<Pt> P, T; const float st[6] = { 2/c.f*p.t.z, 2/c.f*p.t.z, .02f*p.t.z, .04f, .04f, .04f };
    auto step = [&](Pose q, int k, float s) { float* v[6] = { &q.t.x, &q.t.y, &q.t.z, &q.yaw, &q.tx, &q.tz }; if (k == 2) { float r = 1 + s/q.t.z; q.t = q.t * r; } else *v[k] += s; return q; };
    for (int it = 0; it < 8; ++it) {
        if (!Outline(me, c, W, p, 110, P)) return false; float H[6][6] = {}, b[6] = {}, reach = it < 4 ? 5.f : 3.f; std::vector<float> off(P.size(), 0), wt(P.size(), 0), J(P.size()*6, 0);
        for (size_t i = 0; i < P.size(); ++i) { const Pt& a = P[i]; float best = 0, v_[96]; const int nv = Along(g, a, reach, v_); for (int k = 0; k < nv; ++k) { const float s = -reach + .5f*k, l = v_[k], r = v_[k+4]; if (!(l >= 0) || !(r >= 0)) continue; float q = fabsf(r-l)/(12+(r+l)/2)*(1-.4f*fabsf(s)/reach); if (q > best) { best = q; off[i] = s; } } wt[i] = best < .06f ? 0 : std::min(best, .4f)*std::max(0.f, 1-off[i]*off[i]/(reach*reach*1.2f)); }
        for (int k = 0; k < 6; ++k) { if (!Outline(me, c, W, step(p, k, st[k]), 440, T)) return false; static thread_local Near nr; nr.Set(T); for (size_t i = 0; i < P.size(); ++i) { if (!wt[i]) continue; const Pt& a = P[i]; J[i*6+k] = nr.Get(a, 200); } }
        for (size_t i = 0; i < P.size(); ++i) for (int m = 0; m < 6; ++m) { b[m] += wt[i]*J[i*6+m]*off[i]; for (int k = 0; k < 6; ++k) H[m][k] += wt[i]*J[i*6+m]*J[i*6+k]; }
        float tr = (H[0][0]+H[1][1])/2 + 1e-6f; for (int k = 0; k < 6; ++k) H[k][k] += tr*(k < 2 ? .01f : k == 2 ? .01f : k == 3 ? .02f : .06f); b[4] -= tr*.03f*(p.tx-ax)/st[4]; b[5] -= tr*.03f*(p.tz-az)/st[5];
        for (int i = 0; i < 6; ++i) for (int j = i+1; j < 6; ++j) { float q = H[j][i]/H[i][i]; for (int k = i; k < 6; ++k) H[j][k] -= q*H[i][k]; b[j] -= q*b[i]; }
        float x[6]; for (int i = 5; i >= 0; --i) { x[i] = b[i]; for (int k = i+1; k < 6; ++k) x[i] -= H[i][k]*x[k]; x[i] = std::max(-2.f, std::min(2.f, x[i]/H[i][i])); }
        for (int k = 0; k < 6; ++k) p = step(p, k, x[k]*st[k]); p.tx = std::max(ax-.17f, std::min(ax+.17f, p.tx)); p.tz = std::max(az-.17f, std::min(az+.17f, p.tz)); if (!(p.t.z > .15f && p.t.z < 2)) return false;
    }
    Fit o; if (!Score(me, c, W, g, p, o) || o.score < f.score) return false; f = o; return true;
}
static float Differ(const Pose& a, const Pose& b) { return hypotf(hypotf(a.t.x/a.t.z - b.t.x/b.t.z, a.t.y/a.t.z - b.t.y/b.t.z), .5f*fabsf(logf(a.t.z/b.t.z))); }

// Most things stand level: if standing level explains the picture about as well, that is what it does.
static void PreferLevel(const Mesh& me, const Cam& c, const M3& W, const Grey& g, Fit& f, float slack = .035f) {
    if (hypotf(f.p.tx, f.p.tz) < .03f) return; Fit l = f; l.p.tx = l.p.tz = 0; Fit r; if (Refine(me, c, W, g, l.p, r, 5) && r.score > f.score - slack && Differ(r.p, f.p) < .05f) f = r;
}

static Mesh MakeMesh(std::vector<V3> v) { Mesh m; m.v = std::move(v);
    { std::vector<int> o(m.v.size()); for (size_t i = 0; i < o.size(); ++i) o[i] = (int)i; auto less = [&](int a, int b) { const V3 &p = m.v[a], &q = m.v[b]; return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z; }; std::sort(o.begin(), o.end(), less);
      m.ix.resize(o.size()); for (size_t i = 0; i < o.size(); ++i) { if (!i || less(o[i-1], o[i])) m.u.push_back(m.v[o[i]]); m.ix[o[i]] = (int)m.u.size() - 1; } }
    { struct E { int a, b, t; }; std::vector<E> e; for (int i = 0; i + 2 < (int)m.ix.size(); i += 3) for (int k = 0; k < 3; ++k) { int a = m.ix[i+k], b = m.ix[i+(k+1)%3]; if (a != b) e.push_back({ std::min(a, b), std::max(a, b), i/3 }); } std::sort(e.begin(), e.end(), [](const E& p, const E& q) { return p.a != q.a ? p.a < q.a : p.b != q.b ? p.b < q.b : p.t < q.t; });
      for (size_t i = 0; i < e.size();) { size_t j = i; while (j < e.size() && e[j].a == e[i].a && e[j].b == e[i].b) ++j; if (j - i == 2) m.side.push_back({ e[i].a, e[i].b, e[i].t, e[i+1].t }); else m.side.push_back({ e[i].a, e[i].b, e[i].t, -1 }); i = j; } }
    for (V3 a : m.v) m.r = std::max(m.r, sqrtf(a.x*a.x+a.y*a.y+a.z*a.z)); return m; }
// px: grey picture, about 640 wide. W: room -> camera rotation (only "up" matters). near / far: metres to search.
static Found Search(const Mesh& me, const uint8_t* px, const Cam& c, const M3& W, float near_ = .25f, float far_ = .85f, int threads = 0, int ring = 0) {
    // ring 0: standing level (up to about 10 degrees off). 1 and 2: leaning about 16 and 29 degrees, in eight directions.
    Grey g; g.w = c.w; g.h = c.h; g.v.assign(px, px + size_t(c.w)*c.h); SetGlare(g); Grey half = Half(Blur(g)); Edges E = FindEdges(half); Cam hc{ half.w, half.h, c.f/2, c.cx/2, c.cy/2 };
    if (me.r > .1f) { far_ = std::max(far_, std::min(1.3f, me.r * 8)); // big things can be seen from further away, and are often partly out of the picture: go on past its edges
        const int P = 44; for (auto& d : E.dt) { std::vector<uint8_t> o(size_t(E.w+2*P)*(E.h+2*P), 15); for (int y = 0; y < E.h; ++y) for (int x = 0; x < E.w; ++x) { bool rim = x < 3 || y < 3 || x >= E.w-3 || y >= E.h-3; if (!rim) o[size_t(y+P)*(E.w+2*P)+x+P] = d[size_t(y)*E.w+x]; } d.swap(o); }
        hc.w += 2*P; hc.h += 2*P; hc.cx += P; hc.cy += P; }
    struct Cand { float s; Pose p; float raw = 0; }; std::vector<Cand> all; const int Y = ring ? 20 : 30, B = ring ? 4 : 5, K = ring ? 8 : 1; const float zs = ring ? 1.15f : 1.1f, lean = ring == 1 ? .28f : ring == 2 ? .51f : 0; int nz = int(ceilf(logf(far_/near_)/logf(zs)));
    int nt = threads ? threads : std::max(1u, std::thread::hardware_concurrency()); std::vector<std::vector<Cand>> part(nt); std::vector<std::thread> th;
    for (int id = 0; id < nt; ++id) th.emplace_back([&, id] {
        std::vector<Pt> P; auto& mine = part[id];
        for (int job = id; job < Y*nz*B*K; job += nt) {
            int iy = job % Y, iz = job / Y % nz, ib = job / Y / nz % B, ik = job / Y / nz / B; float z = near_*powf(zs, iz+.5f), v = (ib+.5f)/B*hc.h, yaw = iy*6.2831853f/Y; Pose p; p.yaw = yaw; p.tx = lean*cosf(ik*6.2831853f/K); p.tz = lean*sinf(ik*6.2831853f/K); p.t = { 0, (v-hc.cy)/hc.f*z, z }; p.t.x = 0;
            if (!Outline(me, hc, W, p, 64, P)) continue; float ox = hc.cx, oy = v; int M = (int)P.size(); std::vector<int> X(M), Q(M), bn(M); int lx = 9999, hx = -9999, ly = 9999, hy = -9999;
            for (int i = 0; i < M; ++i) { X[i] = (int)floorf(P[i].x-ox); Q[i] = (int)floorf(P[i].y-oy); float a = atan2f(P[i].ny, P[i].nx); if (a < 0) a += 3.14159265f; bn[i] = int(a/3.14159265f*BINS+.5f)%BINS; lx = std::min(lx, X[i]); hx = std::max(hx, X[i]); ly = std::min(ly, Q[i]); hy = std::max(hy, Q[i]); }
            const int xa = -lx+1, xn = hc.w-hx-1 - xa; if (xn <= 0) continue; static thread_local std::vector<uint16_t> row; row.resize(xn + 32); int step = ring ? 3 : 2; std::vector<Cand> top; double sum = 0, sq = 0; long cnt = 0;
            for (int y = std::max(-ly+1, ib*hc.h/B); y < std::min(hc.h-hy-1, (ib+1)*hc.h/B); y += step) { uint16_t* A = row.data(); std::fill(A, A + xn, 0); for (int i = 0; i < M; ++i) { const uint8_t* d = &E.dt[bn[i]][size_t(y+Q[i])*hc.w] + X[i] + xa; for (int x = 0; x < xn; ++x) A[x] = uint16_t(A[x] + d[x]); } // a whole row at once
                for (int x = xa; x < xa + xn; x += step) { int s = A[x-xa]; float sc = s/(4.f*M); sum += sc; sq += sc*sc; ++cnt; if (sc > 4.6f) continue; if ((int)top.size() == 6 && sc >= top.back().s) continue;
                    Pose q = p; q.t = { (x-hc.cx)/hc.f*z, (y-hc.cy)/hc.f*z, z }; bool near1 = false; for (auto& t : top) if (fabsf(t.p.t.x-q.t.x) < 8*z/hc.f && fabsf(t.p.t.y-q.t.y) < 8*z/hc.f) { near1 = true; if (sc < t.s) { t.s = sc; t.p = q; } } if (!near1) top.push_back({ sc, q });
                    std::sort(top.begin(), top.end(), [](const Cand& a, const Cand& b) { return a.s < b.s; }); if (top.size() > 6) top.pop_back(); } }
            // Small, simple outlines match something by luck more often than large ones: what counts is how far it stands out for this one.
            if (cnt > 30) { double av = sum/cnt, sd = sqrt(std::max(.01, sq/cnt - av*av)); for (auto& t : top) { t.raw = t.s; t.s = float((t.s - av)/sd); } mine.insert(mine.end(), top.begin(), top.end()); }
        } });
    for (auto& t : th) t.join(); for (auto& m : part) all.insert(all.end(), m.begin(), m.end()); std::sort(all.begin(), all.end(), [](const Cand& a, const Cand& b) { return a.s < b.s; });
    // Half of the candidates by how far they stand out, half by the plain match: each finds items that the other misses.
    std::vector<Cand> keep; for (int way = 0; way < 2; ++way) {
        if (way) std::sort(all.begin(), all.end(), [](const Cand& a, const Cand& b) { return a.raw < b.raw; });
        const size_t most = 420 * (way + 1);
        for (auto& a : all) { if (keep.size() >= most) break; int same = 0; for (auto& k : keep) if (Differ(a.p, k.p) < .05f) { float d = fabsf(remainderf(a.p.yaw-k.p.yaw, 6.2831853f)) + hypotf(a.p.tx-k.p.tx, a.p.tz-k.p.tz); same += d < .3f ? 9 : 1; } if (same < (ring ? 8 : 4)) keep.push_back(a); }
    }
    { // A rough fit for all of these; only the best go on.
        std::vector<Fit> R(keep.size()); std::vector<char> ok(keep.size(), 0); std::vector<int> o; th.clear();
        for (int id = 0; id < nt; ++id) th.emplace_back([&, id] { for (size_t i = id; i < keep.size(); i += nt) ok[i] = Refine(me, c, W, g, keep[i].p, R[i], 9, 4); }); for (auto& t : th) t.join();
        for (size_t i = 0; i < keep.size(); ++i) if (ok[i]) o.push_back((int)i); std::sort(o.begin(), o.end(), [&](int a, int b) { return R[a].score > R[b].score; });
        std::vector<Cand> next; for (int i : o) { Cand k = keep[i]; k.p = R[i].p; int same = 0; for (auto& q : next) same += Differ(q.p, k.p) < .03f && fabsf(remainderf(q.p.yaw-k.p.yaw, 6.2831853f)) + hypotf(q.p.tx-k.p.tx, q.p.tz-k.p.tz) < .2f; if (!same) next.push_back(k); if (next.size() >= 64) break; } keep.swap(next);
    }
    std::vector<Fit> F(keep.size()); std::vector<char> good(keep.size(), 0); th.clear();
    for (int id = 0; id < nt; ++id) th.emplace_back([&, id] { for (size_t i = id; i < keep.size(); i += nt) good[i] = Refine(me, c, W, g, keep[i].p, F[i]); }); for (auto& t : th) t.join();
    { std::vector<int> o; for (size_t i = 0; i < F.size(); ++i) if (good[i]) o.push_back((int)i); std::sort(o.begin(), o.end(), [&](int a, int b) { return F[a].score > F[b].score; }); if (o.size() > 12) o.resize(12); th.clear(); for (int id = 0; id < nt; ++id) th.emplace_back([&, id] { for (size_t i = id; i < o.size(); i += nt) Polish(me, c, W, g, F[o[i]]); }); for (auto& t : th) t.join(); }
    for (size_t i = 0; i < F.size(); ++i) if (good[i] && (F[i].lit > .3f || F[i].p.t.z > far_*1.06f || F[i].p.t.z < near_*.85f)) good[i] = 0; // slid out of reach
    Found o; int bi = -1; for (size_t i = 0; i < F.size(); ++i) if (good[i] && (bi < 0 || F[i].score > F[bi].score)) bi = (int)i; if (bi < 0) return o;
    for (size_t i = 0; i < F.size(); ++i) if (good[i] && Differ(F[i].p, F[bi].p) > .06f) o.second = std::max(o.second, F[i].score);
    o.p = F[bi].p; o.score = F[bi].score; o.inliers = F[bi].in; o.contrast = F[bi].con; o.ok = true; std::vector<Pt> P; if (Outline(me, c, W, o.p, 240, P)) o.full = Fullness(P); return o;
}
// How clearly brightness changes across each direction, per half-size pixel, 0 to 255; [b] plain yes or no, [BINS+b] by strength and less what is usual around there.
// Unlike FindEdges this keeps weak edges beside strong ones: a dark item in front of clutter.
struct Clear { int w = 0, h = 0; std::vector<uint8_t> m[2*BINS]; };
static Clear FindClear(const Grey& half, int threads) {
    Clear C; const int w = C.w = half.w, h = C.h = half.h; std::vector<std::thread> th; std::atomic<int> job{ 0 };
    for (int id = 0; id < threads; ++id) th.emplace_back([&] { for (int b; (b = job++) < BINS;) {
        const float an = b*3.14159265f/BINS, nx = cosf(an), ny = sinf(an); std::vector<float> q(size_t(w)*h, 0), m(size_t(w)*h, 0);
        const int ix = (int)floorf(nx), iy = (int)floorf(ny), jx = (int)floorf(-nx), jy = (int)floorf(-ny); const float u = nx-ix, v = ny-iy, r = -nx-jx, t = -ny-jy; const float* G = half.v.data();
        auto mix = [&](const float* p, float a, float b) { return (1-b)*((1-a)*p[0]+a*p[1]) + b*((1-a)*p[w]+a*p[w+1]); };
        for (int y = 3; y < h-3; ++y) for (int x = 3; x < w-3; ++x) { float A = mix(G+size_t(y+iy)*w+x+ix, u, v), B = mix(G+size_t(y+jy)*w+x+jx, r, t); q[size_t(y)*w+x] = fabsf(A-B)/(12+(A+B)/2); }
        int d[5]; for (int k = -2; k <= 2; ++k) d[k+2] = (int)lroundf(ny*k)*w + (int)lroundf(nx*k);
        for (int y = 3; y < h-3; ++y) for (int x = 3; x < w-3; ++x) { const float* p = &q[size_t(y)*w+x]; m[size_t(y)*w+x] = std::max({ p[d[0]], p[d[1]], p[d[2]], p[d[3]], p[d[4]] }); }
        std::vector<float> in(size_t(w+1)*(h+1), 0); for (int y = 0; y < h; ++y) { float c = 0; for (int x = 0; x < w; ++x) { c += std::min(1.f, m[size_t(y)*w+x]*4); in[size_t(y+1)*(w+1)+x+1] = in[size_t(y)*(w+1)+x+1] + c; } }
        C.m[b].assign(size_t(w)*h, 0); C.m[BINS+b].assign(size_t(w)*h, 0); const int R = 14;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const size_t i = size_t(y)*w+x; int x0 = std::max(0, x-R), x1 = std::min(w, x+R+1), y0 = std::max(0, y-R), y1 = std::min(h, y+R+1); float av = (in[size_t(y1)*(w+1)+x1]-in[size_t(y0)*(w+1)+x1]-in[size_t(y1)*(w+1)+x0]+in[size_t(y0)*(w+1)+x0])/((x1-x0)*(y1-y0));
            C.m[b][i] = m[i] > .10f ? 255 : 0; C.m[BINS+b][i] = uint8_t(255 * (std::min(1.f, m[i]*4) + .8f*(1-av)) / 1.8f); }
    } }); for (auto& t : th) t.join(); return C;
}
// Looks for the item standing level with its lowest point within `slack` of the height `floor` (metres, room; camY: the camera's height in the room).
// Knowing the height leaves so few places that nearly all of them can be tried properly.
static std::vector<Fit> SearchAt(const Mesh& me, const uint8_t* px, const Cam& c, const M3& W, float camY, float floor, float slack, int threads, int most = 1200, float near_ = .25f, float far_ = .95f) {
    Grey g; g.w = c.w; g.h = c.h; g.v.assign(px, px + size_t(c.w)*c.h); SetGlare(g); const Grey half = Half(Blur(g)); const Clear C = FindClear(half, threads); const Cam hc{ half.w, half.h, c.f/2, c.cx/2, c.cy/2 };
    if (me.r > .1f) far_ = std::max(far_, std::min(1.3f, me.r * 8)); float low = 0; for (const V3& v : me.u) low = std::max(low, -v.y); const V3 up{ W.m[1], W.m[4], W.m[7] }; const float mid = floor + low - camY; // height of the item's middle above the camera
    struct Cand { Pose p; float a, b; }; std::vector<std::vector<Cand>> part(threads); std::vector<std::thread> th; const int Y = 36, B = 3, w = hc.w, h = hc.h; const float zs = 1.07f; const int nz = (int)ceilf(logf(far_/near_)/logf(zs)); std::atomic<int> next{ 0 };
    for (int id = 0; id < threads; ++id) th.emplace_back([&, id] { std::vector<Pt> P; std::vector<Cand> top; for (int job; (job = next++) < Y*nz*B;) {
        const int iy = job % Y, iz = job / Y % nz, ib = job / Y / nz; const float z = near_*powf(zs, iz+.5f), X = (ib+.5f)/B*w; if (fabsf(up.y) < .15f) continue; // looking straight up or down the edge of the desk: heights can't be told
        auto row = [&](float x, float at) { return ((at - up.x*(x-hc.cx)/hc.f*z - up.z*z) / (up.y*z)) * hc.f + hc.cy; }; // the picture row where that column is at that height
        Pose p; p.yaw = iy*6.2831853f/Y; const float V = row(X, mid); if (!(V > -h*.3f && V < h*1.3f)) continue; p.t = { (X-hc.cx)/hc.f*z, (V-hc.cy)/hc.f*z, z }; if (!Outline(me, hc, W, p, 80, P)) continue;
        const int M = (int)P.size(); int dx[96], dy[96], bn[96]; const int N = std::min(M, 96); for (int i = 0; i < N; ++i) { dx[i] = (int)floorf(P[i].x-X); dy[i] = (int)floorf(P[i].y-V); float a = atan2f(P[i].ny, P[i].nx); if (a < 0) a += 3.14159265f; bn[i] = int(a/3.14159265f*BINS+.5f)%BINS; }
        top.clear(); for (int x = int(ib*w/B); x < (ib+1)*w/B; x += 2) { float r0 = row((float)x, mid-slack), r1 = row((float)x, mid+slack); if (r0 > r1) std::swap(r0, r1); for (int y = std::max(0, (int)r0); y <= std::min(h-1.f, r1+1); y += 2) {
            int a = 0, b = 0, in = 0; for (int i = 0; i < N; ++i) { const int u = x+dx[i], v = y+dy[i]; if (u < 4 || v < 4 || u >= w-4 || v >= h-4) continue; ++in; const size_t k = size_t(v)*w+u; a += C.m[bn[i]][k]; b += C.m[BINS+bn[i]][k]; } if (in < N*7/10) continue;
            Cand q; q.p = p; q.p.t = { (x-hc.cx)/hc.f*z, (y-hc.cy)/hc.f*z, z }; q.a = float(a)/in; q.b = float(b)/in; const float s = q.a*.5f + q.b; bool near1 = false; for (auto& t : top) if (fabsf(t.p.t.x-q.p.t.x) < 6*z/hc.f && fabsf(t.p.t.y-q.p.t.y) < 6*z/hc.f) { near1 = true; if (s > t.a*.5f+t.b) t = q; } if (!near1) top.push_back(q); } }
        std::sort(top.begin(), top.end(), [](const Cand& a, const Cand& b) { return a.a*.5f+a.b > b.a*.5f+b.b; }); if (top.size() > 12) top.resize(12); part[id].insert(part[id].end(), top.begin(), top.end());
    } }); for (auto& t : th) t.join();
    std::vector<Cand> all, keep; for (auto& m : part) all.insert(all.end(), m.begin(), m.end());
    for (int way = 0; way < 2; ++way) { std::sort(all.begin(), all.end(), [&](const Cand& a, const Cand& b) { return way ? a.a > b.a : a.b > b.b; }); for (auto& a : all) { if ((int)keep.size() >= most*(way+1)/2) break; bool same = false; for (auto& k : keep) if (Differ(a.p, k.p) < .03f && fabsf(remainderf(a.p.yaw-k.p.yaw, 6.2831853f)) < .2f) { same = true; break; } if (!same) keep.push_back(a); } }
    auto each = [&](size_t n, auto f) { std::atomic<size_t> at{ 0 }; th.clear(); for (int id = 0; id < threads; ++id) th.emplace_back([&] { for (size_t i; (i = at++) < n;) f(i); }); for (auto& t : th) t.join(); };
    auto height = [&](const Pose& p) { return up.x*p.t.x + up.y*p.t.y + up.z*p.t.z - mid; };
    auto best = [&](std::vector<Fit>& R, std::vector<char>& ok, size_t n, float d) { std::vector<int> o; for (size_t i = 0; i < R.size(); ++i) if (ok[i] && fabsf(height(R[i].p)) < slack + .02f && R[i].p.t.z > near_*.8f && R[i].p.t.z < far_*1.05f && R[i].lit < .3f) o.push_back((int)i); std::sort(o.begin(), o.end(), [&](int a, int b) { return R[a].score > R[b].score; }); std::vector<Fit> F; for (int i : o) { bool same = false; for (auto& q : F) same = same || (Differ(q.p, R[i].p) < d && fabsf(remainderf(q.p.yaw-R[i].p.yaw, 6.2831853f)) < .25f); if (!same) F.push_back(R[i]); if (F.size() >= n) break; } return F; };
    std::vector<Fit> R(keep.size()); std::vector<char> ok(keep.size(), 0); each(keep.size(), [&](size_t i) { ok[i] = Refine(me, c, W, g, keep[i].p, R[i], 10, 4); }); std::vector<Fit> F = best(R, ok, 48, .02f);
    R.assign(F.size(), {}); ok.assign(F.size(), 0); each(F.size(), [&](size_t i) { ok[i] = Refine(me, c, W, g, F[i].p, R[i], 7, 8); }); F = best(R, ok, 8, .03f); each(F.size(), [&](size_t i) { Polish(me, c, W, g, F[i]); });
    std::sort(F.begin(), F.end(), [](const Fit& a, const Fit& b) { return a.score > b.score; }); return F;
}
} // namespace stl
