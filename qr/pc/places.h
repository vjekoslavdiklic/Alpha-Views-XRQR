// Which of the possible places is the real one? One picture can fool the shape search: clutter, a dark item in a dim room. But the real place
// stays put in the room while the head moves, and wrong ones don't fit any more from elsewhere. So every possible place is kept, looked at
// again in each new picture, and judged by how well it fits from all sides together.
#pragma once
#include "stereo.h"
#include <array>
#include <functional>
#include <thread>
namespace stl {
static inline float Apart(V3 a, V3 b) { V3 d = a - b; return sqrtf(d.x*d.x + d.y*d.y + d.z*d.z); }
// How usual clear changes of brightness are around each spot: matching an edge where edges are everywhere proves little, missing one where the outline should show says much.
struct Usual { int w = 0, h = 0; std::vector<float> m[BINS];
    void Set(const Grey& g, int threads) { const Clear C = FindClear(Half(Blur(g)), threads); w = C.w; h = C.h; std::atomic<int> job{ 0 }; std::vector<std::thread> th; for (int id = 0; id < threads; ++id) th.emplace_back([&] { for (int b; (b = job++) < BINS;) { std::vector<int> in(size_t(w+1)*(h+1), 0); for (int y = 0; y < h; ++y) { int q = 0; for (int x = 0; x < w; ++x) { q += C.m[b][size_t(y)*w+x] > 0; in[size_t(y+1)*(w+1)+x+1] = in[size_t(y)*(w+1)+x+1] + q; } } m[b].resize(size_t(w)*h); const int R = 12; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { int x0 = std::max(0, x-R), x1 = std::min(w, x+R+1), y0 = std::max(0, y-R), y1 = std::min(h, y+R+1); m[b][size_t(y)*w+x] = float(in[size_t(y1)*(w+1)+x1]-in[size_t(y0)*(w+1)+x1]-in[size_t(y1)*(w+1)+x0]+in[size_t(y0)*(w+1)+x0])/((x1-x0)*(y1-y0)); } } }); for (auto& t : th) t.join(); }
    float Proof(const Mesh& me, const Cam& c, const M3& W, const Grey& g, const Pose& p) const { std::vector<Pt> P; if (!w || !Outline(me, c, W, p, 200, P)) return 0; float L = 0; int n = 0; for (auto& q : P) { const int x = int(q.x/2), y = int(q.y/2); if (x < 4 || y < 4 || x >= w-4 || y >= h-4) continue; ++n; float v[64], best = 0; const int k = Along(g, q, 2, v); for (int i = 0; i < k; ++i) { const float l = v[i], r = v[i+4]; if (l >= 0 && r >= 0) best = std::max(best, fabsf(r-l)/(12+(r+l)/2)); }
        float a = atan2f(q.ny, q.nx); if (a < 0) a += 3.14159265f; const float u = std::min(.95f, std::max(.05f, m[int(a/3.14159265f*BINS+.5f)%BINS][size_t(y)*w+x])); L += best > .10f ? logf(.85f/u) : logf(.15f/(1-.8f*u)); } return n > 100 ? std::max(-.25f, std::min(.1f, L/n)) : 0; }
};
struct Eye { const Grey* g; const Usual* u; Cam c; M3 W; std::function<V3(V3)> toCam, toRoom; V3 pos, dir; double when; const Second* two = nullptr; const Usual* u2 = nullptr; V3 pos2{}, dir2{}; }; // dir: where the camera looks, room. two: the other camera's picture of the same moment
struct Place {
    V3 at; float yaw = 0, tx = 0, tz = 0; int seen = 0, bad = 0; double last = 0; struct Look { V3 pos, dir; float s, away; double t; }; std::vector<Look> looks;
    float Mean() const { float s = 0, low = 9; for (auto& l : looks) s += l.s, low = std::min(low, l.s); const size_t n = looks.size(); return n == 0 ? 0 : n < 3 ? s / n : (s - low) / (n - 1); } // from three sides on, the worst one doesn't count: a hand may have been in the way
    // One look from a new side is worth far more than another from the same side
    void Note(const Eye& e, float s, bool both = false) { ++seen; last = e.when; bad = looks.size() && s < Mean() - .15f ? bad + 1 : 0;
        if (bad >= 4) { looks.clear(); seen = 1; bad = 0; } // the item was taken away
        From(e.pos, e.dir, s, e.when); if (both) From(e.pos2, e.dir2, s, e.when); }
    void From(V3 pos, V3 dir, float s, double when) {
        for (auto& l : looks) { V3 d = l.pos - pos; if (d.x*d.x + d.y*d.y + d.z*d.z < .05f*.05f && l.dir.x*dir.x + l.dir.y*dir.y + l.dir.z*dir.z > .995f) { l.s += .4f*(s - l.s); l.t = when; l.away = Apart(at, pos); return; } }
        looks.push_back({ pos, dir, s, Apart(at, pos), when }); if (looks.size() > 14) looks.erase(looks.begin()); }
};
static inline float Turned(float a, float b) { return fabsf(remainderf(a - b, 6.2831853f)); }
struct Places {
    std::vector<Place> p;
    static float Far(const Mesh& me) { return me.r > .1f ? std::max(.95f, std::min(1.3f, me.r * 8)) : .95f; }
    static float Low(const Mesh& me) { float l = 0; for (const V3& v : me.u) l = std::max(l, -v.y); return l; }
    // How well a fit holds: in this picture, and in the other camera's at the same place. Moves the fit to where both agree best.
    static float Judge(const Mesh& me, const Eye& e, Fit& f, bool& both) {
        both = false; float s = f.score + e.u->Proof(me, e.c, e.W, *e.g, f.p); if (!e.two) return s;
        Both b; if (!FitBoth(me, e.c, e.W, *e.g, *e.two, f.p, b, false, 4, 5) || b.one || b.a.lit > .3f) return s;
        both = true; const bool here = Apart(b.p.t, f.p.t) < .05f; const Pose p2 = e.two->Of(b.p); if (!here) return .5f*s; // the other picture wants it somewhere else
        s = b.Score() + .5f*(e.u->Proof(me, e.c, e.W, *e.g, b.p) + e.u2->Proof(me, e.two->c, e.two->W, *e.two->g, p2)); f.p = b.p; f.score = b.Score(); return s;
    }
    void Add(const Mesh& me, const Eye& e, Fit f) {
        bool both = false; const float s = Judge(me, e, f, both);
        const V3 at = e.toRoom(f.p.t); if (at.y > e.pos.y - .10f) return; // what you handle is below your eyes; screens and shelves behind the desk aren't
        for (auto& q : p) if (Apart(q.at, at) < .03f && Turned(q.yaw, f.p.yaw) < .25f) { if (q.seen < 3 && f.score > q.Mean()) { q.at = at; q.yaw = f.p.yaw; q.tx = f.p.tx; q.tz = f.p.tz; } return; }
        Place n; n.at = at; n.yaw = f.p.yaw; n.tx = f.p.tx; n.tz = f.p.tz; n.Note(e, s, both); p.push_back(n);
    }
    // Looks at every place again in this picture.
    void Look(const Mesh& me, const Eye& e, int threads) {
        std::vector<Fit> F(p.size()); std::vector<char> view(p.size(), 0), two(p.size(), 0); std::vector<float> S(p.size(), .1f); std::atomic<size_t> next{ 0 }; std::vector<std::thread> th;
        for (int id = 0; id < threads; ++id) th.emplace_back([&] { for (size_t i; (i = next++) < p.size();) { const Place& q = p[i]; Pose s; s.t = e.toCam(q.at); s.yaw = q.yaw; s.tx = q.tx; s.tz = q.tz; const float z = s.t.z; if (z < .18f || z > Far(me)*1.1f) continue;
            const float x = e.c.f*s.t.x/z + e.c.cx, y = e.c.f*s.t.y/z + e.c.cy, r = .6f*me.r*e.c.f/z; if (x < r || y < r || x > e.c.w - r || y > e.c.h - r) continue; view[i] = 1; // well in view
            for (int j = 0; j < 13; ++j) { Pose t = s; if (j < 9) { t.t.x += ((j + 4)%9%3 - 1)*9*z/e.c.f; t.t.y += ((j + 4)%9/3 - 1)*9*z/e.c.f; } else t.yaw += std::array<float, 4>{ -.28f, -.14f, .14f, .28f }[j - 9]; Fit f; // moved a little, or turned a little: it may be stuck beside the best fit
                if (!Refine(me, e.c, e.W, *e.g, t, f, 7, 6) || f.lit > .3f || f.score <= F[i].score) continue; if (Apart(e.toRoom(f.p.t), q.at) < .05f && Turned(f.p.yaw, q.yaw) < .3f) F[i] = f; }
            if (F[i].score > 0) { bool b = false; S[i] = Judge(me, e, F[i], b); two[i] = b; } } });
        for (auto& t : th) t.join();
        for (size_t i = 0; i < p.size(); ++i) if (view[i]) { Place& q = p[i]; const float s = S[i]; q.Note(e, s, two[i]); if (s > .4f && s > q.Mean() - .08f) { const V3 a = e.toRoom(F[i].p.t); const float k = std::max(.2f, 1.f/q.seen); q.at = q.at + (a - q.at)*k; q.yaw += k*remainderf(F[i].p.yaw - q.yaw, 6.2831853f); } }
        // The same place found twice; hopeless ones; no more than 90
        std::sort(p.begin(), p.end(), [](const Place& a, const Place& b) { return a.Mean() > b.Mean(); }); std::vector<Place> o; for (auto& q : p) { bool drop = (q.seen >= 3 && q.Mean() < .36f) || e.when - q.last > 60 || o.size() >= 90; for (auto& k : o) drop = drop || (Apart(k.at, q.at) < .02f && Turned(k.yaw, q.yaw) < .2f); if (!drop) o.push_back(q); } p.swap(o);
    }
    // The real one, once it is clear enough which that is. floors: heights where other items stand; tell: the outline has much character.
    const Place* Best(const std::vector<float>& floors, float low, bool tell, bool allTried, float* value = nullptr, float* lead = nullptr) const {
        // Seen from few sides, or further off than you can reach (small things fit anywhere): believed a little less
        auto val = [&](const Place& q) { float v = q.Mean() - .06f/q.looks.size() - .35f*std::max(0.f, q.looks.back().away - .95f) - (hypotf(q.tx, q.tz) > .17f ? .05f : 0); for (float f : floors) if (fabsf(q.at.y - low - f) < .03f) { v += .06f; break; } return v; };
        auto reach = [&](const Place& q) { for (auto& l : q.looks) if (l.away < (q.looks.size() > 1 ? 1.1f : .95f)) return true; return false; }; // nobody handles something further off: not counted at all
        const Place* b = nullptr; float bv = 0, sv = 0, tv = 0; for (auto& q : p) if (q.seen >= 3 && reach(q) && val(q) > bv) { b = &q; bv = val(q); } if (!b) return nullptr;
        // The runner-up elsewhere, and one right there but turned differently, which matters less
        for (auto& q : p) if (q.seen >= 2 && &q != b && reach(q)) { if (Apart(q.at, b->at) > .07f) sv = std::max(sv, val(q)); else if (Turned(q.yaw, b->yaw) > .45f) tv = std::max(tv, val(q)); }
        if (value) *value = bv; if (lead) *lead = bv - sv;
        const int n = (int)b->looks.size(); bool at = false; for (float f : floors) at = at || fabsf(b->at.y - low - f) < .03f; if (!at && !allTried && bv < .75f) return nullptr; // the right height may not have had its turn yet
        return bv >= (tell ? .52f : .61f) && bv - tv >= .015f && bv - sv >= (n >= 3 ? .035f : n == 2 ? .045f : at ? .055f : .09f) ? b : nullptr;
    }
};
} // namespace stl
