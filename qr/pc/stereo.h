// Fitting the model to two pictures taken at the same moment, by the left and the right camera. One place in the room must fit both, which
// tells the distance (the cameras are as far apart as eyes) and turns down what only looks right from one side.
#pragma once
#include "stl_match.h"
namespace stl {
struct Second { const Grey* g = nullptr; Cam c; M3 W, R; V3 T; Pose Of(Pose p) const { p.t = R * p.t + T; return p; } }; // the other camera; R, T: from the first camera's axes to its own
struct Both { Pose p; Fit a, b; bool one = false; float Score() const { return one ? a.score : (a.score + b.score) / 2; } }; // one: the item isn't in the other picture
// From a pose near the right one. full: small leaning too.
static bool FitBoth(const Mesh& me, const Cam& c, const M3& W, const Grey& g, const Second& s, Pose p, Both& o, bool full, int rounds = 6, float reach0 = 6) {
    const int K = full ? 6 : 4; const float ax = p.tx, az = p.tz; static thread_local std::vector<Pt> P[2], T;
    auto step = [&](Pose q, int k, float v) { if (k == 2) q.t = q.t * (1 + v/q.t.z); else *(k == 0 ? &q.t.x : k == 1 ? &q.t.y : k == 3 ? &q.yaw : k == 4 ? &q.tx : &q.tz) += v; return q; };
    for (int it = 0; it < rounds; ++it) {
        if (!(p.t.z > .15f && p.t.z < 2)) return false; const float st[6] = { 2/c.f*p.t.z, 2/c.f*p.t.z, .02f*p.t.z, .04f, .04f, .04f }, reach = std::max(2.5f, reach0*powf(.75f, float(it))); float H[6][6] = {}, b[6] = {};
        for (int e = 0; e < 2; ++e) {
            const Cam& ca = e ? s.c : c; const M3& w = e ? s.W : W; const Grey& gr = e ? *s.g : g; auto Of = [&](const Pose& q) { return e ? s.Of(q) : q; };
            if (!Outline(me, ca, w, Of(p), 90, P[e])) { if (e) break; return false; }
            const size_t n = P[e].size(); float off[128], wt[128], J[128][6]; const size_t N = std::min<size_t>(n, 128);
            for (size_t i = 0; i < N; ++i) { const Pt& a = P[e][i]; float best = 0, v_[96]; off[i] = 0; const int nv = Along(gr, a, reach, v_); for (int k = 0; k < nv; ++k) { const float d = -reach + .5f*k, l = v_[k], r = v_[k+4]; if (!(l >= 0) || !(r >= 0)) continue; const float q = fabsf(r-l)/(12+(r+l)/2)*(1-.45f*fabsf(d)/reach); if (q > best) best = q, off[i] = d; } wt[i] = best < .06f ? 0 : std::min(best, .4f)*std::max(0.f, 1-off[i]*off[i]/(reach*reach*1.2f)); }
            for (int k = 0; k < K; ++k) { if (!Outline(me, ca, w, Of(step(p, k, st[k])), 360, T)) return false; static thread_local Near nr; nr.Set(T); for (size_t i = 0; i < N; ++i) J[i][k] = wt[i] ? nr.Get(P[e][i], 200) : 0; }
            for (size_t i = 0; i < N; ++i) if (wt[i]) for (int m = 0; m < K; ++m) { b[m] += wt[i]*J[i][m]*off[i]; for (int k = 0; k < K; ++k) H[m][k] += wt[i]*J[i][m]*J[i][k]; }
        }
        const float tr = (H[0][0]+H[1][1])/2 + 1e-6f, damp[6] = { .01f, .01f, .003f, .02f, .06f, .06f }; for (int k = 0; k < K; ++k) H[k][k] += tr*damp[k]; if (full) b[4] -= tr*.03f*(p.tx-ax)/st[4], b[5] -= tr*.03f*(p.tz-az)/st[5];
        for (int i = 0; i < K; ++i) for (int j = i+1; j < K; ++j) { const float q = H[j][i]/H[i][i]; for (int k = i; k < K; ++k) H[j][k] -= q*H[i][k]; b[j] -= q*b[i]; }
        float x[6]; for (int i = K-1; i >= 0; --i) { x[i] = b[i]; for (int k = i+1; k < K; ++k) x[i] -= H[i][k]*x[k]; x[i] = std::max(-3.f, std::min(3.f, x[i]/H[i][i])); }
        for (int k = 0; k < K; ++k) p = step(p, k, x[k]*st[k]); if (full) p.tx = std::max(ax-.17f, std::min(ax+.17f, p.tx)), p.tz = std::max(az-.17f, std::min(az+.17f, p.tz));
    }
    if (!(p.t.z > .15f && p.t.z < 2) || !Score(me, c, W, g, p, o.a)) return false; o.p = p; o.one = !Score(me, s.c, s.W, *s.g, s.Of(p), o.b); return true;
}
} // namespace stl
