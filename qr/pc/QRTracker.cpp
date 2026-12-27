// QRTracker: receives QR code positions from the Equipment QR Tracker app on the Quest and keeps the newest in
// %LOCALAPPDATA%\AlphaViewsXR\qr_live.bin, where the modified Alpha Views XR layer reads them. GPL-3.0.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef int socklen;
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
typedef int SOCKET;
typedef socklen_t socklen;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <mutex>
#include <atomic>
#include <array>
#include <cstdarg>
#include <condition_variable>
#include <memory>
#include "places.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h" // public domain, github.com/nothings/stb
static FILE* g_logf = nullptr; static bool g_debug = false, g_gui = false; // gui: run by EquipmentTracker.exe, which reads what is said here and closes our input to end us
static void Say(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (g_gui) fflush(stdout); if (g_logf) { va_start(a, f); vfprintf(g_logf, f, a); va_end(a); fflush(g_logf); } }
#pragma pack(push, 4)
struct Tag { int32_t id; uint32_t count; double time; float q[4], dir[3], lens[3], err, pad; };
struct Live { char magic[8]; uint32_t seq0; Tag tag[16]; uint32_t seq1; };
struct HeadIn { char magic[8]; uint32_t seq0; double time; float p[3], q[4]; uint32_t seq1; };
struct Shot { char magic[4]; int32_t w, h, pad; int64_t cap, sent; float fx, fy, cx, cy, q[4], t[3]; int32_t end; };
#pragma pack(pop)
static double Now() {
#ifdef _WIN32
    LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return double(t.QuadPart) / double(f.QuadPart);
#else
    timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9;
#endif
}
struct Q { double x, y, z, w; };
static Q Mul(Q a, Q b) { return { a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x, a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z }; }
static void Rot(Q q, const double v[3], double o[3]) {
    double t[3] = { 2*(q.y*v[2] - q.z*v[1]), 2*(q.z*v[0] - q.x*v[2]), 2*(q.x*v[1] - q.y*v[0]) };
    o[0] = v[0] + q.w*t[0] + q.y*t[2] - q.z*t[1]; o[1] = v[1] + q.w*t[1] + q.z*t[0] - q.x*t[2]; o[2] = v[2] + q.w*t[2] + q.x*t[1] - q.y*t[0];
}
// For the threads that must keep up (pictures, head poses, following): as important as a normal program's. The search gives way to the simulator.
static void Quick() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
}
static int Stop(const char* s) { if (g_gui) { Say("STOPPED: %s\n", s); return 1; } Say("\n%s\nPress Enter to close.\n", s); getchar(); return 1; }
static std::string g_dir2; static std::mutex g_lock; static Live L{}; static FILE* g_live = nullptr; static std::atomic<int> g_shapes{ 0 }; static std::atomic<double> g_lastPic{ -99 }; static double g_shapeSeen[8]; static std::atomic<uint32_t> g_quest{ 0 }; static std::atomic<int> g_save{ 0 }; static std::atomic<double> g_noHead{ -99 }, g_clock{ 1e300 }, g_delay{ 0 }; static std::atomic<bool> g_two{ false }, g_newApp{ false }; static std::atomic<int> g_pics{ 0 }, g_latePics{ 0 }; static float g_shapeBest[8];
static void Publish() { ++L.seq0; L.seq1 = L.seq0; fseek(g_live, 0, SEEK_SET); fwrite(&L, sizeof L, 1, g_live); fflush(g_live); } // with g_lock held
struct HeadAt { double t; float p[3]; Q q; };
static HeadAt Between(const HeadAt& a, const HeadAt& b, double t) { double k = b.t > a.t ? (t - a.t) / (b.t - a.t) : 0, s = a.q.x*b.q.x + a.q.y*b.q.y + a.q.z*b.q.z + a.q.w*b.q.w < 0 ? -k : k; HeadAt o; o.t = t; for (int i = 0; i < 3; ++i) o.p[i] = float(a.p[i] + k*(b.p[i] - a.p[i]));
    Q q{ (1-k)*a.q.x + s*b.q.x, (1-k)*a.q.y + s*b.q.y, (1-k)*a.q.z + s*b.q.z, (1-k)*a.q.w + s*b.q.w }; double l = sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w); o.q = { q.x/l, q.y/l, q.z/l, q.w/l }; return o; }
struct Shape { double at = -99, searching = 0; double gone = -1; int follows = 0; // gone: since when its place is in view without it. how often it was followed: after a few, its place is known for sure
     bool on = false; std::shared_ptr<const stl::Mesh> m; long size = -1; bool have = false; double pos[3], yaw = 0, nextFull = 0; float full = 1, tx = 0, tz = 0; int step = 0; };
static bool LoadShape(int i, Shape& s, bool tell) { // placed_<i+1>.eqp, simplified. Flat things (desk areas) have no shape to find.
    char n[40]; snprintf(n, sizeof n, "/placed_%d.eqp", i + 1); FILE* f = fopen((g_dir2 + n).c_str(), "rb"); if (!f) { if (tell && s.size >= 0) Say("Shape %d: model removed.\n", i + 1); s = Shape(); return false; }
    long len = 17; { unsigned char q[4096]; size_t k; while ((k = fread(q, 1, sizeof q, f)) > 0) for (size_t j = 0; j < k; ++j) len = long((unsigned(len) * 31u + q[j]) & 0x7fffffff); } if (len == s.size) { fclose(f); return s.on; } s = Shape(); s.size = len; fseek(f, 0, SEEK_SET); char h[28]; int tri = 0; std::vector<stl::V3> v;
    if (fread(h, 1, 28, f) == 28 && !memcmp(h, "AVXREQ1", 8) && (memcpy(&tri, h + 24, 4), tri > 0 && tri <= 40000)) { v.resize(size_t(tri) * 3); if (fread(v.data(), 12, v.size(), f) != v.size()) v.clear(); } fclose(f); if (v.empty()) { if (tell) Say("Shape %d: placed_%d.eqp is not a model file from the cutout maker. Save it again there.\n", i + 1, i + 1); return false; }
    float lo[3] = { 9, 9, 9 }, hi[3] = { -9, -9, -9 }; for (auto& a : v) { const float* p = &a.x; for (int k = 0; k < 3; ++k) { if (!std::isfinite(p[k])) return false; lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } }
    if (hi[1] - lo[1] < .008f) { if (tell) Say("Shape %d: flat, so it can't be found by shape. Place it by hand.\n", i + 1); return false; }
    std::vector<stl::V3> o = std::move(v); // as it is: the cutout maker has already limited it, and a coarser one blurs the outline
    s.m = std::make_shared<const stl::Mesh>(stl::MakeMesh(o)); s.on = true; if (tell) Say("Shape %d: ready to look for it. Size %.1f x %.1f x %.1f cm (wide, high, deep).\n", i + 1, 100*(hi[0]-lo[0]), 100*(hi[1]-lo[1]), 100*(hi[2]-lo[2])); return true;
}
static void CountShapes(bool first) { // from the main loop: new or changed model files are noticed while running
    static Shape seen[8]; int n = 0; for (int i = 0; i < 8; ++i) n += LoadShape(i, seen[i], true); g_shapes = n;
    if (first && !n) Say("\nNO MODELS TO FIND BY SHAPE. In the cutout maker choose \"Shape or hand 1\", save, and put placed_1.eqp in:\n  %s\nIt is noticed within a few seconds.\n", g_dir2.c_str());
}
static bool ReadAll(SOCKET s, char* b, size_t n) { while (n) { int k = (int)recv(s, b, (int)std::min<size_t>(n, 65536), 0); if (k <= 0) return false; b += k; n -= k; } return true; }
static void SavePicture(int w, int h, const std::vector<uint8_t>& px) { // only after the person pressed Enter
    static int n = 0; std::string d = g_dir2 + "/camera_" + std::to_string(++n) + ".bmp"; int row = (w + 3) & ~3, size = 1078 + row * h; std::vector<uint8_t> b(size, 0); auto u4 = [&](int at, int v) { memcpy(&b[at], &v, 4); };
    b[0] = 'B'; b[1] = 'M'; u4(2, size); u4(10, 1078); u4(14, 40); u4(18, w); u4(22, h); b[26] = 1; b[28] = 8; u4(34, row * h); u4(46, 256); for (int i = 0; i < 256; ++i) u4(54 + 4 * i, i * 0x10101); for (int y = 0; y < h; ++y) memcpy(&b[1078 + size_t(row) * (h - 1 - y)], &px[size_t(y) * w], w);
    if (FILE* f = fopen(d.c_str(), "wb")) { fwrite(b.data(), 1, b.size(), f); fclose(f); Say("Saved %s\n", d.c_str()); } --g_save;
}
// One picture, with everything needed to place what is found in it. View: head -> camera -> room.
struct View {
    std::vector<uint8_t> px; stl::Cam c; stl::M3 W; Q hc, ch, inv; HeadAt H; float t[3]; double when; std::shared_ptr<View> other; /* the other camera's picture of the same moment */
    void ToRoom(const stl::Pose& p, double head[3], double room[3]) const { double a[3] = { p.t.x, p.t.y, p.t.z }, r[3]; Rot(ch, a, head); for (int j = 0; j < 3; ++j) head[j] += t[j]; Rot(H.q, head, r); for (int j = 0; j < 3; ++j) room[j] = r[j] + H.p[j]; }
    stl::V3 ToCamera(const double room[3]) const { double d[3] = { room[0]-H.p[0], room[1]-H.p[1], room[2]-H.p[2] }, e[3], r[3]; Rot(inv, d, e); for (int j = 0; j < 3; ++j) e[j] -= t[j]; Rot(hc, e, r); return { (float)r[0], (float)r[1], (float)r[2] }; }
};
// b as seen from a's camera
static stl::Second SecondOf(const View& a, const View& b, const stl::Grey& g) {
    auto to = [&](stl::V3 p) { stl::Pose q; q.t = p; double h[3], r[3]; a.ToRoom(q, h, r); return b.ToCamera(r); }; stl::Second s; s.g = &g; s.c = b.c; s.W = b.W; s.T = to({ 0, 0, 0 }); for (int k = 0; k < 3; ++k) { const stl::V3 e = to({ k == 0 ? 1.f : 0, k == 1 ? 1.f : 0, k == 2 ? 1.f : 0 }) - s.T; s.R.m[k] = e.x; s.R.m[3+k] = e.y; s.R.m[6+k] = e.z; } return s; }
static stl::Grey ToGrey(const View& v) { stl::Grey g; g.w = v.c.w; g.h = v.c.h; g.v.assign(v.px.begin(), v.px.end()); stl::SetGlare(g); return g; }
// The long search runs by itself, one at a time, so items that are already found are followed on every picture meanwhile.
// For each item it keeps every place where it might be, and picks one when enough pictures agree (places.h).
// The other camera must agree with a find that is taken from one picture alone
static bool Holds(const stl::Mesh& me, const View& w, const stl::Grey& g, const stl::Second* s, stl::Found& f) {
    stl::Both b; if (!s || !stl::FitBoth(me, w.c, w.W, g, *s, f.p, b, true, 5) || b.one) return true; const bool ok = stl::Apart(b.p.t, f.p.t) < .05f && b.Score() > (f.full < .78f ? .55f : .70f); if (ok) f.p = b.p; return ok; }
struct Searcher {
    std::mutex m; std::condition_variable cv; bool busy = false, done = false; std::shared_ptr<const View> v, used; std::shared_ptr<const stl::Mesh> me; int item = 0, world = 0; std::vector<float> floors; bool has = false; stl::V3 now3{}; // what to do; has, now3: where the item is thought to be
    bool found = false, judged = false; /* the place it is thought to be at was compared too */ stl::Place at; float score = 0, full = 1, best = 0, lead = 0; int places = 0; double took = 0; const char* how = ""; // what came out
    stl::Places all[8]; std::shared_ptr<const stl::Mesh> was[8]; int step[8] = {}, band[8] = {}, in[8] = {};
    void Run() {
#ifndef _WIN32
        if (nice(10)) {} // this thread and those it starts; on Windows the whole program is below normal and Quick() lifts the others
#endif
        const int threads = std::max(2u, std::min(8u, std::thread::hardware_concurrency() / 2)); const int BANDS = 12;
        for (;;) { { std::unique_lock<std::mutex> k(m); cv.wait(k, [&] { return busy && !done; }); }
            const double t = Now(); const int i = item; if (was[i] != me || in[i] != world) { was[i] = me; in[i] = world; all[i].p.clear(); step[i] = band[i] = 0; } stl::Places& P = all[i]; const int s = step[i]++; const bool swap = v->other && s % 2; const std::shared_ptr<const View> mine = swap ? v->other : v, his = swap ? v : v->other; const View& w = *mine; // both cameras' pictures are searched, in turn
            const stl::Grey g = ToGrey(w); stl::Usual u; u.Set(g, threads); stl::Eye e; e.g = &g; e.u = &u; e.c = w.c; e.W = w.W; e.when = w.when; e.toCam = [&](stl::V3 a) { double d[3] = { a.x, a.y, a.z }; return w.ToCamera(d); }; e.toRoom = [&](stl::V3 a) { stl::Pose p; p.t = a; double h[3], o[3]; w.ToRoom(p, h, o); return stl::V3{ (float)o[0], (float)o[1], (float)o[2] }; };
            e.pos = e.toRoom({ 0, 0, 0 }); e.dir = e.toRoom({ 0, 0, 1 }) - e.pos; float fl = 1; { std::vector<stl::Pt> o; stl::Pose p; p.t = { 0, 0, .6f }; if (stl::Outline(*me, w.c, w.W, p, 240, o)) fl = stl::Fullness(o); } const float low = stl::Places::Low(*me);
            stl::Grey g2; stl::Usual u2; stl::Second sec; if (his) { g2 = ToGrey(*his); u2.Set(g2, threads); sec = SecondOf(w, *his, g2); e.two = &sec; e.u2 = &u2; auto room2 = [&](stl::V3 a) { stl::Pose p; p.t = a; double h[3], o[3]; his->ToRoom(p, h, o); return stl::V3{ (float)o[0], (float)o[1], (float)o[2] }; }; e.pos2 = room2({ 0, 0, 0 }); e.dir2 = room2({ 0, 0, 1 }) - e.pos2; }
            P.Look(*me, e, threads); stl::Found f;
            if (s % 3 == 2) { f = stl::Search(*me, w.px.data(), w.c, w.W, .25f, .85f, threads, std::array<int, 4>{ 0, 1, 0, 2 }[s / 3 % 4]); if (f.ok) { stl::Fit a; a.p = f.p; a.score = f.score; a.in = f.inliers; if (f.Sure()) stl::PreferLevel(*me, w.c, w.W, g, a); f.p = a.p; P.Add(*me, e, a); } } // any height, and leaning
            else { const float y = !floors.empty() && (s % 3 == 0 || s % 6 == 1) ? floors[(s % 3 + s / 3) % floors.size()] : e.pos.y - .20f - .05f*((band[i]++ * 5) % BANDS); for (auto& a : stl::SearchAt(*me, w.px.data(), w.c, w.W, e.pos.y, y, .03f, threads)) P.Add(*me, e, a); }
            float bv = 0, ld = 0; const stl::Place* b = P.Best(floors, low, fl < .78f, band[i] >= BANDS, &bv, &ld); stl::Place o; const char* why = b && b->looks.size() < 2 ? "seen well from one side" : "seen from several sides"; float sc = bv; bool ok = b && b->last == e.when; if (ok) o = *b; // and really seen in this picture
            else if (b) {}
            else if (f.ok && f.Sure() && u.Proof(*me, w.c, w.W, g, f.p) > -.06f && Holds(*me, w, g, his ? &sec : nullptr, f)) { o.at = e.toRoom(f.p.t); o.yaw = f.p.yaw; o.tx = f.p.tx; o.tz = f.p.tz; sc = f.score; why = "clear at once"; ok = o.at.y < e.pos.y - .10f; }
            bool cur = false; if (has) for (auto& q : P.p) cur = cur || (q.seen >= 2 && stl::Apart(q.at, now3) < .05f);
            std::lock_guard<std::mutex> k(m); found = ok; judged = cur; used = mine; at = o; score = sc; full = fl; best = bv; lead = ld; places = (int)P.p.size(); how = why; took = Now() - t; done = true; }
    }
};
// Follows a found item: from where it was in the room, and if it isn't quite there (moved a little, or the head's pose was off), from close by.
static int g_bothN = 0, g_bothBad = 0; static double g_bothOff = 0; // for the log: how well the two cameras agree
static bool Follow(const Shape& m, const View& v, const stl::Grey& g, const stl::Second* s2, stl::Pose& p, float& score) {
    const stl::V3 at = v.ToCamera(m.pos); const float z = at.z; if (!(z > .15f && z < 2)) return false;
    const float x = v.c.f*at.x/z + v.c.cx, y = v.c.f*at.y/z + v.c.cy; if (x < -60 || y < -60 || x > v.c.w + 60 || y > v.c.h + 60) return false; // out of view
    // Where it was found before, less proof is needed than for a new place
    auto good = [&](const stl::Fit& f, float more) { const bool same = stl::Apart(f.p.t, at) < .03f && stl::Turned(f.p.yaw, (float)m.yaw) < .2f; return f.lit < .3f && f.score > (m.full < .78f ? (same ? .50f : .60f) : (same ? .62f : .76f)) + more; };
    auto from = [&](stl::Pose q, stl::Fit& f, int rounds) { return stl::Refine(*m.m, v.c, v.W, g, q, f, 9, rounds); };
    stl::Pose q; q.t = at; q.yaw = (float)m.yaw; q.tx = m.tx; q.tz = m.tz; stl::Fit f; bool ok = from(q, f, 7) && (stl::Polish(*m.m, v.c, v.W, g, f), good(f, 0));
    if (!ok) { stl::Fit best; for (int i = 0; i < 9*3; ++i) { const float px = 14; stl::Pose s = q; s.t.x += (i%3 - 1)*px*z/v.c.f; s.t.y += (i/3%3 - 1)*px*z/v.c.f; s.yaw += (i/9 - 1)*.3f; stl::Fit t; if (from(s, t, 5) && t.score > best.score) best = t; }
        if (best.score > 0) { f = best; if (from(best.p, f, 6)) stl::Polish(*m.m, v.c, v.W, g, f); else f = best; ok = good(f, .02f); } }
    if (!ok) return false; if (s2) { stl::Both b; if (stl::FitBoth(*m.m, v.c, v.W, g, *s2, f.p, b, true, 5, 5) && !b.one) { ++g_bothN; g_bothOff += stl::Apart(b.p.t, f.p.t); if (b.Score() > f.score - .12f && stl::Apart(b.p.t, f.p.t) < .06f) { p = b.p; score = b.Score(); return true; } ++g_bothBad; } }
    stl::PreferLevel(*m.m, v.c, v.W, g, f); p = f.p; score = f.score; return true;
}
// 0: the connection is gone, 1: a spoiled picture, 2: fine
static int ReadPicture(SOCKET s, Shot& h, std::vector<uint8_t>& px) {
    if (!ReadAll(s, (char*)&h, 76) || memcmp(h.magic, "AV", 2) || (h.magic[2] != 'I' && h.magic[2] != 'L') || (h.magic[3] != 'M' && h.magic[3] != 'J') || h.w < 160 || h.h < 120 || h.w > 2000 || h.h > 2000) return 0; px.resize(size_t(h.w) * h.h);
    if (h.magic[3] == 'M') return ReadAll(s, (char*)px.data(), px.size()) ? 2 : 0;
    if (h.pad < 100 || h.pad > 4000000) return 0; std::vector<uint8_t> z(h.pad); if (!ReadAll(s, (char*)z.data(), z.size())) return 0; int w = 0, y = 0, n = 0; uint8_t* o = stbi_load_from_memory(z.data(), (int)z.size(), &w, &y, &n, 1); const bool ok = o && w == h.w && y == h.h; if (ok) memcpy(px.data(), o, px.size()); stbi_image_free(o); return ok ? 2 : 1; }
static void Shrink(Shot& h, std::vector<uint8_t>& px) { // the search works at about 640 wide; larger only makes it slower
    if (h.w <= 700) return; double k = 640. / h.w; int W = 640, H = int(h.h * k); std::vector<uint8_t> o((size_t)W * H); for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { int s = 0; for (int j = 0; j < 4; ++j) { double u = (x + .25 + .5*(j&1)) / k - .5, v = (y + .25 + .5*(j>>1)) / k - .5; int a = std::min(h.w-2, std::max(0, (int)u)), b = std::min(h.h-2, std::max(0, (int)v)); double p = std::max(0., u-a), q = std::max(0., v-b); const uint8_t* e = &px[size_t(b)*h.w + a]; s += int((1-q)*((1-p)*e[0]+p*e[1]) + q*((1-p)*e[h.w]+p*e[h.w+1]) + .5); } o[size_t(y)*W+x] = uint8_t(s / 4); }
    px.swap(o); h.fx *= (float)k; h.fy *= (float)k; h.cx *= (float)k; h.cy *= (float)k; h.w = W; h.h = H; }
static std::shared_ptr<View> MakeView(const Shot& h, const std::vector<uint8_t>& px, const HeadAt& H, double when) {
    const double ql = sqrt(h.q[0]*h.q[0]+h.q[1]*h.q[1]+h.q[2]*h.q[2]+h.q[3]*h.q[3]); if (!(ql > .5)) return nullptr; auto view = std::make_shared<View>(); View& v = *view;
    v.hc = { h.q[0]/ql, h.q[1]/ql, h.q[2]/ql, h.q[3]/ql }; v.ch = { -v.hc.x, -v.hc.y, -v.hc.z, v.hc.w }; v.inv = { -H.q.x, -H.q.y, -H.q.z, H.q.w }; const Q wc = Mul(v.hc, v.inv); // head->camera, camera->head, world->camera
    for (int k = 0; k < 3; ++k) { double e[3] = { k == 0 ? 1. : 0., k == 1 ? 1. : 0., k == 2 ? 1. : 0. }, r[3]; Rot(wc, e, r); for (int j = 0; j < 3; ++j) v.W.m[3*j+k] = (float)r[j]; }
    v.px = px; v.c = { h.w, h.h, (h.fx + h.fy) / 2, h.cx, h.cy }; v.H = H; for (int j = 0; j < 3; ++j) v.t[j] = h.t[j]; v.when = when; return view; }
static void SaveShot(const char* name, const Shot& h, const HeadAt& H, const std::vector<uint8_t>& px) { if (FILE* f = fopen((g_dir2 + name).c_str(), "wb")) { fwrite(&h, 76, 1, f); float p[7] = { H.p[0], H.p[1], H.p[2], (float)H.q.x, (float)H.q.y, (float)H.q.z, (float)H.q.w }; fwrite(p, 4, 7, f); fwrite(px.data(), 1, px.size(), f); fclose(f); } }
static void Shapes() { // takes pictures from the Quest and looks for the models in them
    Quick();
    Shape sh[8]; auto load = [&] { for (int i = 0; i < 8; ++i) LoadShape(i, sh[i], false); }; load();
    std::vector<HeadAt> heads; std::mutex hl; std::atomic<int> world{ 0 }; int inWorld = 0; std::string hp = g_dir2 + "/qr_head.bin";
    if (FILE* f = fopen(hp.c_str(), "ab")) fclose(f);
    std::thread([&] { Quick(); uint32_t last = 0; FILE* f = nullptr; bool told = false; for (;;) { std::this_thread::sleep_for(std::chrono::milliseconds(8)); if (!f) { f = fopen(hp.c_str(), "rb"); if (f) setvbuf(f, nullptr, _IONBF, 0); continue; } HeadIn h; fseek(f, 0, SEEK_SET); if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.magic, "AVQRHD1", 8) || h.seq0 != h.seq1 || h.seq0 == last || fabs(Now() - h.time) > 5) continue; const bool restarted = h.seq0 < last; last = h.seq0; if (!told) { told = true; Say("Alpha Views is running.\n"); } std::lock_guard<std::mutex> k(hl); if (restarted) { ++world; heads.clear(); } /* another program: its room has another zero point */ heads.push_back({ h.time, { h.p[0], h.p[1], h.p[2] }, { h.q[0], h.q[1], h.q[2], h.q[3] } }); while (heads.size() > 400) heads.erase(heads.begin()); } }).detach();
    std::vector<uint8_t> px; double nextLoad = 0; static Searcher find; std::thread([] { find.Run(); }).detach();
    for (;;) {
        uint32_t ip = g_quest; if (!ip || g_shapes <= 0) { std::this_thread::sleep_for(std::chrono::milliseconds(300)); continue; }
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(47991); to.sin_addr.s_addr = ip; static bool said = false;
#ifdef _WIN32
        DWORD wait = 6000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&wait, sizeof wait);
#else
        timeval wait{ 6, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
#endif
        if (connect(s, (sockaddr*)&to, sizeof to)) { if (!said) Say("Can't fetch pictures from the Quest. Is tracking started in the headset app? If so, install the app again.\n"); said = true; closesocket(s); std::this_thread::sleep_for(std::chrono::seconds(1)); continue; }
        std::deque<std::pair<double, double>> off; bool first = true;
        for (;;) {
            Shot h, h2; std::vector<uint8_t> px2; int got = ReadPicture(s, h, px); if (!got) break; const bool pair = h.magic[2] == 'L'; if (pair) { const int k = ReadPicture(s, h2, px2); if (!k) break; got = std::min(got, k); } if (got < 2) continue; g_two = pair; // 2: fine, 1: spoiled
            if (first) { first = false; Say("Camera: f %.1f %.1f, centre %.1f %.1f, turn %.4f %.4f %.4f %.4f, place %.4f %.4f %.4f\n", h.fx, h.fy, h.cx, h.cy, h.q[0], h.q[1], h.q[2], h.q[3], h.t[0], h.t[1], h.t[2]); said = false; Say("Pictures are arriving (%d x %d).\n", h.w, h.h); }
            if (g_save > 0) SavePicture(h.w, h.h, px);
            double now = Now(); g_lastPic = now; off.push_back({ now, now - h.sent * 1e-9 }); while (now - off.front().first > 30) off.pop_front(); double o = 1e300; for (auto& e : off) o = std::min(o, e.second); o = std::min(o, g_clock.load()); /* a big picture takes a while to arrive, the small messages don't: they tell the clocks' difference */ double when = h.cap * 1e-9 + o; ++g_pics; g_delay = now - when;
            const double when2 = pair ? h2.cap * 1e-9 + o : 0; Shrink(h, px); if (pair) Shrink(h2, px2);
            if (now > nextLoad) { nextLoad = now + 3; load(); } if (now - when > 2.5) { ++g_latePics; continue; } // stale: catch up
            auto headAt = [&](double when) { HeadAt H{}; for (int tries = 0; tries < 12 && !H.t; ++tries) { // the head's pose just before and just after the picture; in a slow game the latter takes a moment
                if (tries) std::this_thread::sleep_for(std::chrono::milliseconds(15)); std::lock_guard<std::mutex> k(hl); const HeadAt *a = nullptr, *b = nullptr; for (auto& e : heads) { if (e.t <= when) a = &e; else { b = &e; break; } }
                if (a && when - a->t > .25) break; if (b && b->t - when > .25) break; if (a && b) H = Between(*a, *b, when); } return H; };
            const HeadAt H = headAt(when); if (!H.t) { g_noHead = now; continue; } auto view = MakeView(h, px, H, when); if (!view) continue; HeadAt Hr{}; if (pair) { Hr = fabs(when2 - when) < .003 ? H : headAt(when2); if (Hr.t) view->other = MakeView(h2, px2, Hr, when2); } View& v = *view;
            static double nextShot = 0; static int shotNo = 0; if (g_debug && now > nextShot) { // everything needed to repeat the search later
                nextShot = now + 4; const std::string n = "/shot_" + std::to_string(shotNo++ % 15); SaveShot((n + ".bin").c_str(), h, H, px); if (view->other) SaveShot((n + "_r.bin").c_str(), h2, Hr, px2); }
            auto found = [&](int i, const View& v, const stl::Pose& p, float score) { // keep it, and tell Alpha Views
                Shape& m = sh[i]; double e[3]; v.ToRoom(p, e, m.pos); m.yaw = p.yaw; m.tx = p.tx; m.tz = p.tz; m.have = true;
                Q q = Mul(v.inv, Mul({ sin(p.tx / 2.), 0, 0, cos(p.tx / 2.) }, Mul({ 0, 0, sin(p.tz / 2.), cos(p.tz / 2.) }, { 0, sin(p.yaw / 2.), 0, cos(p.yaw / 2.) }))); std::lock_guard<std::mutex> k(g_lock); Tag& g = L.tag[8 + i]; g.id = 9 + i; ++g.count; g.time = v.when; g.q[0] = (float)q.x; g.q[1] = (float)q.y; g.q[2] = (float)q.z; g.q[3] = (float)q.w; for (int j = 0; j < 3; ++j) { g.dir[j] = (float)e[j]; g.lens[j] = 0; } g.err = score; g_shapeSeen[i] = Now(); g_shapeBest[i] = score; Publish(); };
            if (inWorld != world) { inWorld = world; for (auto& m : sh) m.have = false, m.follows = 0; }
            { std::lock_guard<std::mutex> k(find.m); if (find.busy && find.done) { // a long search has ended
                const int i = find.item; Shape& m = sh[i]; find.busy = find.done = false; const bool lost = !m.have || now - g_shapeSeen[i] > 1; if (!lost || !m.searching) m.searching = now; m.nextFull = now + (!lost ? 3 : m.follows >= 5 && !(m.gone > 0 && now - m.gone < 40) ? 1 + find.took : now - m.searching < 40 ? std::max(.1, find.took * .4) : .5 + find.took); // leave the simulator some room
                if (m.on && m.m == find.me && find.world == inWorld) { m.full = find.full; double at[3] = { find.at.at.x, find.at.at.y, find.at.at.z }; const stl::V3 now3{ (float)m.pos[0], (float)m.pos[1], (float)m.pos[2] }; const bool other = stl::Apart(find.at.at, now3) > .06f || stl::Turned(find.at.yaw, (float)m.yaw) > .5f;
                    static double nextSay[8] = {}; // Once an item's place is sure, it stays there: looking away or a hand over it must not send it elsewhere. Only strong proof of a new place moves it.
                    const bool tell = find.full < .78f, strong = find.how[0] == 's' && find.at.looks.size() >= 2 && find.at.seen >= 5 && find.score >= (tell ? .62f : .80f) && find.lead >= (lost ? .08f : .12f);
                    const bool gone = lost && m.gone > 0 && now - m.gone > 2 && find.found && (find.how[0] == 's' ? (find.at.seen >= 4 && find.score >= (tell ? .58f : .75f) && find.lead >= .07f) || (find.score >= (tell ? .62f : .85f) && find.lead >= .2f) : find.score >= (tell ? .75f : .90f)); // it isn't where it was, and it is clearly somewhere else
                    const bool better = find.judged && find.how[0] == 's' && find.at.seen >= 4 && find.at.looks.size() >= 2 && find.lead >= .07f; // it fits clearly better there than where it is thought to be: that was wrong
                    if (find.found && (lost || other) && (m.follows < 5 || !other || strong || gone || better)) { if (other) m.follows = 0; stl::Pose p; p.t = find.used->ToCamera(at); p.yaw = find.at.yaw; p.tx = find.at.tx; p.tz = find.at.tz; found(i, *find.used, p, find.score); m.at = now; Say("Shape %d FOUND (%s), score %.2f, lead %.2f, %.2f s. In the room: %.2f %.2f %.2f\n", i + 1, find.how, find.score, find.lead, find.took, at[0], at[1], at[2]); }
                    else if (lost && now > nextSay[i]) { nextSay[i] = now + 5; Say("Shape %d: looking, %d possible places, best %.2f, lead %.2f, %.2f s\n", i + 1, find.places, find.best, find.lead, find.took); } if (lost && !find.found) { std::lock_guard<std::mutex> k(g_lock); g_shapeBest[i] = find.best; } } } }
            stl::Grey grey = ToGrey(v), grey2; stl::Second s2, s1; if (v.other) { grey2 = ToGrey(*v.other); s2 = SecondOf(v, *v.other, grey2); s1 = SecondOf(*v.other, v, grey); }
            for (int i = 0; i < 8; ++i) if (sh[i].on && sh[i].have) { stl::Pose p; float score; if (Follow(sh[i], v, grey, v.other ? &s2 : nullptr, p, score)) { ++sh[i].follows; sh[i].gone = -1; found(i, v, p, score); } else if (v.other && Follow(sh[i], *v.other, grey2, &s1, p, score)) { ++sh[i].follows; sh[i].gone = -1; found(i, *v.other, p, score); } // only the other camera sees it well
                else { const stl::V3 a = v.ToCamera(sh[i].pos); const float x = v.c.f*a.x/a.z + v.c.cx, y = v.c.f*a.y/a.z + v.c.cy, e = 40; const bool seen = a.z > .2f && x > e && y > e && x < v.c.w - e && y < v.c.h - e; if (!seen) sh[i].gone = -1; else if (sh[i].gone < 0) sh[i].gone = now; } }
            static int last = -1; { std::lock_guard<std::mutex> k(find.m); if (!find.busy) for (int k = 1; k <= 8; ++k) { int i = (last + k) % 8; Shape& m = sh[i]; if (!m.on || now < m.nextFull) continue; // look for what isn't being followed, in turn; now and then check the others too
                last = i; find.item = i; find.v = view; find.me = m.m; find.world = inWorld; find.has = m.have; find.now3 = { (float)m.pos[0], (float)m.pos[1], (float)m.pos[2] }; find.floors.clear(); for (int j = 0; j < 8; ++j) if (sh[j].on && sh[j].have && (j == i || now - g_shapeSeen[j] < 60)) find.floors.push_back(float(sh[j].pos[1]) - stl::Places::Low(*sh[j].m)); find.busy = true; find.cv.notify_one(); break; } }
        }
        closesocket(s);
    }
}
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) { if (!strcmp(argv[i], "debug")) g_debug = true; if (!strcmp(argv[i], "gui")) g_gui = true; }
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); Quick();
    // Windows slows down programs behind a full-screen game (more so on laptops): ask it not to. The long search still gives way to the simulator.
    { struct { ULONG Version, ControlMask, StateMask; } off{ 1, 1 | 4, 0 }; // PROCESS_POWER_THROTTLING_STATE: execution speed and timer resolution
      typedef BOOL(WINAPI* Fn)(HANDLE, int, void*, DWORD); if (Fn f = (Fn)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation")) if (!f(GetCurrentProcess(), 4, &off, sizeof off)) { off.ControlMask = 1; f(GetCurrentProcess(), 4, &off, sizeof off); } }
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    const char* la = getenv("LOCALAPPDATA"); std::string dir = std::string(la ? la : ".") + "\\AlphaViewsXR"; CreateDirectoryA(dir.c_str(), nullptr); std::string path = dir + "\\qr_live.bin";
#else
    setvbuf(stdout, nullptr, _IOLBF, 0); std::string dir = getenv("ALPHA_VIEWS_DIR"), path = dir + "/qr_live.bin";
#endif
    Say("Equipment QR Tracker 0.15\n\nKeep this window open while you fly. If Windows asks, allow it on private networks.\n");
    FILE* f = fopen(path.c_str(), "r+b"); if (!f) f = fopen(path.c_str(), "w+b");
    if (!f) return Stop("Could not write to the AlphaViewsXR folder.");
    setvbuf(f, nullptr, _IONBF, 0);
    g_logf = fopen((dir + "/tracker_log.txt").c_str(), "w"); Say("Version 0.15%s\n", g_debug ? ", debug: a camera picture is saved every 4 seconds" : "");
    memcpy(L.magic, "AVQRLV2", 8); L.seq0 = L.seq1 = 1; fwrite(&L, sizeof L, 1, f); fflush(f); g_live = f; g_dir2 = dir; for (double& v : g_shapeSeen) v = -99;
    int models = 0; for (int i = 1; i <= 8; ++i) { char n[40]; snprintf(n, sizeof n, "/placed_%d.eqp", i); if (FILE* e = fopen((dir + n).c_str(), "rb")) { ++models; fclose(e); } }
    for (int i = 1; i <= 8; ++i) { char n[40]; snprintf(n, sizeof n, "/equipment_%d.eqp", i); if (FILE* e = fopen((dir + n).c_str(), "rb")) { ++models; fclose(e); Say("Model found for code %d.\n", i); } }
    if (!models) Say("No models yet. Save them from the cutout maker into:\n  %s\n", dir.c_str());
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(47991); a.sin_addr.s_addr = INADDR_ANY;
    if (s == INVALID_SOCKET || bind(s, (sockaddr*)&a, sizeof a)) return Stop("Port 47991 is in use. Is QRTracker already open?");
#ifdef _WIN32
    DWORD to = 1000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
#else
    timeval to{ 1, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof to);
#endif
    CountShapes(true); std::thread(Shapes).detach(); std::thread([] { Say("Press Enter to save 5 camera pictures, to see what the headset sees.\n"); int c; while ((c = getchar()) != EOF) if (c == '\n') { g_save = 5; Say("Saving the next 5 pictures...\n"); } if (g_gui) { fflush(nullptr); _exit(0); } }).detach(); double nextCount = Now() + 3;
    Say("\nWaiting for the Quest...\n");
    std::deque<std::pair<double, double>> off; // (when, PC clock - Quest clock); the smallest is the one with the least network delay
    double lastPkt = -99, lastReply = -99, lastPrint = 0, seen[9]; for (double& v : seen) v = -99; bool linked = false; long long lastSeq = -1; char b[4096], from[64] = "";
    for (;;) {
        sockaddr_in r{}; socklen rl = sizeof r; int n = (int)recvfrom(s, b, sizeof b - 1, 0, (sockaddr*)&r, &rl); double now = Now(); if (now > nextCount) { nextCount = now + 3; CountShapes(false); }
        if (n > 0) {
            b[n] = 0; char* p = b; if (!strncmp(p, "AVQR2 ", 6)) { g_newApp = true; static std::string was; if (was != p + 6) { was = p + 6; Say("Quest: %s\n", p + 6); } continue; } if (strncmp(p, "AVQR1 ", 6)) continue; p += 6;
            long long seq = strtoll(p, &p, 10), cap = strtoll(p, &p, 10), sent = strtoll(p, &p, 10);
            double v[7]; for (double& x : v) x = strtod(p, &p); int k = (int)strtol(p, &p, 10);
            if (k < 0 || k > 8 || cap <= 0 || sent < cap || sent - cap > 2000000000LL) continue;
            if (now - lastPkt > 5 || seq < lastSeq) off.clear(); lastSeq = seq; lastPkt = now;
            off.push_back({ now, now - sent * 1e-9 }); while (now - off.front().first > 30) off.pop_front();
            double o = 1e300; for (auto& e : off) if (e.second < o) o = e.second; g_clock = o;
            if (now - lastReply > 1) { sendto(s, g_shapes > 0 ? "AVQR1-PC PIC JPG TWO" : "AVQR1-PC", g_shapes > 0 ? 20 : 8, 0, (sockaddr*)&r, rl); lastReply = now; inet_ntop(AF_INET, &r.sin_addr, from, sizeof from); g_quest = r.sin_addr.s_addr; }
            double ql = sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3]); if (!(ql > 0.5)) continue;
            Q inv{ -v[0]/ql, -v[1]/ql, -v[2]/ql, v[3]/ql }; // Android gives head -> camera
            std::lock_guard<std::mutex> hold(g_lock);
            for (int i = 0; i < k; ++i) {
                int id = (int)strtol(p, &p, 10); double t[8]; for (double& x : t) x = strtod(p, &p); if (id < 1 || id > 8) break;
                Tag& g = L.tag[id - 1]; Q q = Mul(inv, { t[0], t[1], t[2], t[3] }); double d[3]; Rot(inv, t + 4, d);
                g.id = id; ++g.count; g.time = cap * 1e-9 + o; g.q[0] = (float)q.x; g.q[1] = (float)q.y; g.q[2] = (float)q.z; g.q[3] = (float)q.w;
                for (int j = 0; j < 3; ++j) { g.dir[j] = (float)d[j]; g.lens[j] = (float)v[4 + j]; } g.err = (float)t[7]; seen[id] = now;
            }
            if (k) Publish();
        }
        bool on = now - lastPkt < 3; if (on != linked) { linked = on; Say(on ? "Quest connected (%s).\n" : "Quest not sending. Is tracking started in the headset app?\n", from); }
        if (on && now - lastPrint > 2) { lastPrint = now; std::string t; for (int i = 1; i <= 8; ++i) if (now - seen[i] < 2) t += " " + std::to_string(i); Say("Codes in view:%s", t.empty() ? " none" : t.c_str());
            if (g_shapes > 0) { std::lock_guard<std::mutex> hold(g_lock); Say("   Shapes found:"); bool any = false; for (int i = 0; i < 8; ++i) if (now - g_shapeSeen[i] < 3) { any = true; Say(" %d (%.2f)", i + 1, g_shapeBest[i]); } if (!any) Say(now - g_lastPic > 5 ? " no pictures yet" : now - g_noHead < 3 ? " waiting: start the test scene or MSFS in VR" : " none"); }
            else Say("   No models to find by shape");
            if (g_shapes > 0) { static double t0 = 0; const int n = g_pics.exchange(0), z = g_latePics.exchange(0); if (n) Say("   (%.1f pictures a second, %.2f s old, %s%s)", n / std::max(.5, now - t0), g_delay.load(), g_two ? "both cameras" : "one camera", z ? ", some too late" : ""); t0 = now; }
            Say("\n"); static int old = 0; if (g_shapes > 0 && !g_newApp && now - g_lastPic < 3 && ++old % 15 == 8) Say("*** The Quest runs an old version of the app, with one camera. Connect it by USB, run Install Quest app.bat, then press Start tracking again. ***\n"); static double nextBoth = 0; if (now > nextBoth) { nextBoth = now + 20; if (g_bothN) Say("Two cameras: %d fits, %.1f mm from one camera's on average, %d didn't agree.\n", g_bothN, 1000*g_bothOff/g_bothN, g_bothBad); g_bothN = g_bothBad = 0; g_bothOff = 0; } }
    }
}
