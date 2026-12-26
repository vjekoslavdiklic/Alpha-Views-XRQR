// QR-tracked equipment cutouts (an addition to Alpha Views XR, GPL-3.0 like the rest).
// QRTracker.exe receives QR code positions from the Quest app and keeps them in qr_live.bin. Each equipment_<id>.eqp
// holds a 3D model placed relative to its QR code. Every frame: QR in the head's frame + the head's pose = QR in the
// game's world; the model's outline, as seen from the head, becomes a free-shape window that follows it.
// Included by layer.cpp, after Window and its helpers. Called with g_mutex held.

static const int kQrMax = 8;
#pragma pack(push, 4)
struct QrLiveTag {
    int32_t id;      // 1..8, 0 = empty
    uint32_t count;  // goes up with every sighting
    double time;     // when the picture was taken, on Now()'s clock
    float q[4];      // QR -> head rotation (QR: x right, y up, z out of the paper)
    float dir[3];    // QR centre in the head's frame = dir * QR size + lens
    float lens[3];
    float err;       // fit error, camera pixels
    float pad;
};
struct QrLive {
    char magic[8];   // "AVQRLV1"
    uint32_t seq0;
    QrLiveTag tag[kQrMax];
    uint32_t seq1;   // same as seq0 when the file was read whole
};
#pragma pack(pop)

struct QrItem {
    bool loaded = false;
    float size = 0.06f, margin = 0.015f;
    int maxPts = 24;
    std::vector<XMFLOAT3> v; // triangles, metres, relative to the QR code
    long long stamp = -1;
    // Tracking
    uint32_t lastCount = 0;
    int good = 0;            // accepted sightings since it was (re)placed
    bool placed = false, haveCand = false;
    XMFLOAT3 pos{}, candPos{};
    XMFLOAT4 rot{ 0, 0, 0, 1 }, candRot{ 0, 0, 0, 1 };
    double candTime = 0, lastSeen = -1, nextOutline = 0;
    bool haveWin = false;
    Window win;
};
static QrItem g_qr[kQrMax];
struct QrHead { double t; XMFLOAT3 p; XMFLOAT4 q; };
static std::vector<QrHead> g_qrHead; // the last second of head poses
static XrSpace g_qrSpace = XR_NULL_HANDLE;
static float g_qrOff[3] = {}; // qr_settings.cfg: right / up / back correction in the head's frame, metres
static double g_qrNextScan = 0;

static long long QrStamp(const std::string& p) { // changes when the file does; -1 = no file
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return -1;
    long long h = 1469598103934665603LL;
    char b[4096];
    size_t n, total = 0;
    while ((n = fread(b, 1, sizeof b, f)) > 0) {
        for (size_t i = 0; i < n; i += 7) h = (long long)(((unsigned long long)h ^ (unsigned char)b[i]) * 1099511628211ULL);
        total += n;
        if (total > 4000000) break;
    }
    fclose(f);
    return (h & 0x7fffffffffffffffLL) ^ (long long)total;
}
static bool QrLoad(const std::string& path, int id, QrItem& it) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char m[8] = {};
    int32_t fid = 0, pts = 0, tris = 0;
    float size = 0, margin = 0;
    bool ok = fread(m, 1, 8, f) == 8 && !memcmp(m, "AVXREQ1", 8) && fread(&fid, 4, 1, f) == 1 && fread(&size, 4, 1, f) == 1 &&
        fread(&margin, 4, 1, f) == 1 && fread(&pts, 4, 1, f) == 1 && fread(&tris, 4, 1, f) == 1 && fid == id && tris > 0 && tris <= 40000 &&
        size > 0.005f && size < 1.0f;
    if (ok) {
        it.v.resize(size_t(tris) * 3);
        ok = fread(it.v.data(), sizeof(XMFLOAT3), it.v.size(), f) == it.v.size();
        for (auto& p : it.v) ok = ok && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    }
    fclose(f);
    if (!ok) return false;
    it.size = size;
    it.margin = std::clamp(margin, 0.0f, 0.3f);
    it.maxPts = std::clamp((int)pts, 6, kMaxShapePts);
    return true;
}
static void QrScanFiles() {
    FILE* f = fopen((g_dir + PATH_SEP "qr_settings.cfg").c_str(), "r");
    float o[3] = {};
    if (f) {
        if (fscanf(f, "%f %f %f", &o[0], &o[1], &o[2]) == 3)
            for (int i = 0; i < 3; ++i) g_qrOff[i] = std::isfinite(o[i]) ? std::clamp(o[i], -20.0f, 20.0f) / 100.0f : 0;
        fclose(f);
    }
    for (int i = 0; i < kQrMax; ++i) {
        std::string p = g_dir + PATH_SEP "equipment_" + std::to_string(i + 1) + ".eqp";
        long long s = QrStamp(p);
        if (s == g_qr[i].stamp) continue;
        g_qr[i].stamp = s;
        bool was = g_qr[i].loaded;
        g_qr[i].loaded = s != -1 && QrLoad(p, i + 1, g_qr[i]);
        g_qr[i].nextOutline = 0;
        if (g_qr[i].loaded)
            Log("QR %d: model loaded, %d triangles, code %.0f mm.\n", i + 1, (int)g_qr[i].v.size() / 3, g_qr[i].size * 1000);
        else if (s != -1) Log("QR %d: %s could not be read.\n", i + 1, p.c_str());
        else if (was) Log("QR %d: model removed.\n", i + 1);
    }
}

// The model's outline seen from the head, as a flat free-shape window through its middle. False if it can't be drawn.
static bool QrOutline(const QrItem& it, XMVECTOR head, Window& out) {
    static std::vector<XMFLOAT2> P;
    static std::vector<uint8_t> g, fat;
    static std::vector<float> dist;
    static std::vector<int> lab, st;
    const XMVECTOR rot = XMLoadFloat4(&it.rot), pos = XMLoadFloat3(&it.pos);
    const size_t n = it.v.size();
    XMVECTOR lo = XMVectorReplicate(1e9f), hi = XMVectorReplicate(-1e9f);
    static std::vector<XMFLOAT3> W;
    W.resize(n);
    for (size_t i = 0; i < n; ++i) {
        XMVECTOR w = XMVector3Rotate(XMLoadFloat3(&it.v[i]), rot) + pos;
        XMStoreFloat3(&W[i], w);
        lo = XMVectorMin(lo, w);
        hi = XMVectorMax(hi, w);
    }
    const XMVECTOR c = (lo + hi) * 0.5f, toHead = head - c;
    const float D = XMVectorGetX(XMVector3Length(toHead));
    if (D < 0.12f || D > 6) return false;
    const XMVECTOR nn = toHead / D;
    const XMVECTOR upRef = fabsf(XMVectorGetY(nn)) > 0.98f ? XMVectorSet(0, 0, -1, 0) : XMVectorSet(0, 1, 0, 0);
    const XMVECTOR r = XMVector3Normalize(XMVector3Cross(upRef, nn)), u = XMVector3Cross(nn, r);
    P.resize(n);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (size_t i = 0; i < n; ++i) {
        XMVECTOR d = XMLoadFloat3(&W[i]) - head;
        float z = -XMVectorGetX(XMVector3Dot(d, nn));
        if (z < 0.05f) {
            P[i].x = NAN;
            continue;
        }
        XMVECTOR p = d * (D / z) + toHead; // on the window's plane, from its middle
        P[i] = { XMVectorGetX(XMVector3Dot(p, r)), XMVectorGetX(XMVector3Dot(p, u)) };
        x0 = std::min(x0, P[i].x), x1 = std::max(x1, P[i].x), y0 = std::min(y0, P[i].y), y1 = std::max(y1, P[i].y);
    }
    if (!(x1 > x0) || x1 - x0 > 8 || y1 - y0 > 8) return false;
    const float m = it.margin, step = std::max(x1 - x0 + 2 * m, y1 - y0 + 2 * m) / 170;
    const float R = std::max(m / step, 1.0f);
    const int pad = (int)ceilf(R) + 2, w = (int)ceilf((x1 - x0) / step) + 2 * pad, h = (int)ceilf((y1 - y0) / step) + 2 * pad;
    g.assign(size_t(w) * h, 0);
    auto X = [&](size_t i) { return XMFLOAT2{ (P[i].x - x0) / step + pad, (P[i].y - y0) / step + pad }; };
    auto line = [&](XMFLOAT2 a, XMFLOAT2 b) {
        int k = std::max(1, (int)ceilf(std::max(fabsf(b.x - a.x), fabsf(b.y - a.y))));
        for (int i = 0; i <= k; ++i) g[size_t(int(a.y + (b.y - a.y) * i / k)) * w + int(a.x + (b.x - a.x) * i / k)] = 1;
    };
    for (size_t i = 0; i + 2 < n; i += 3) {
        if (std::isnan(P[i].x) || std::isnan(P[i + 1].x) || std::isnan(P[i + 2].x)) continue;
        const XMFLOAT2 t[3] = { X(i), X(i + 1), X(i + 2) };
        for (int e = 0; e < 3; ++e) line(t[e], t[(e + 1) % 3]);
        int a = (int)ceilf(std::min({ t[0].y, t[1].y, t[2].y }) - 0.5f), b = (int)floorf(std::max({ t[0].y, t[1].y, t[2].y }) - 0.5f);
        for (int y = a; y <= b; ++y) {
            float q = y + 0.5f, l = 1e9f, rr = -1e9f;
            for (int e = 0; e < 3; ++e) {
                const XMFLOAT2 &s = t[e], &o = t[(e + 1) % 3];
                if ((s.y <= q) == (o.y <= q)) continue;
                float v = s.x + (q - s.y) * (o.x - s.x) / (o.y - s.y);
                l = std::min(l, v), rr = std::max(rr, v);
            }
            for (int x = (int)ceilf(l - 0.5f); x <= (int)floorf(rr - 0.5f); ++x) g[size_t(y) * w + x] = 1;
        }
    }
    // Margin: everything within R pixels.
    dist.assign(g.size(), 1e6f);
    for (int x = 0; x < w; ++x) {
        float d = 1e6f;
        for (int y = 0; y < h; ++y) dist[size_t(y) * w + x] = d = g[size_t(y) * w + x] ? 0 : d + 1;
        d = 1e6f;
        for (int y = h - 1; y >= 0; --y) {
            d = g[size_t(y) * w + x] ? 0 : d + 1;
            dist[size_t(y) * w + x] = std::min(dist[size_t(y) * w + x], d);
        }
    }
    fat.assign(g.size(), 0);
    const int k = (int)ceilf(R);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x)
            for (int i = std::max(-k, -x); i <= std::min(k, w - 1 - x); ++i) {
                float d = dist[size_t(y) * w + x + i];
                if (d * d + i * i <= R * R) {
                    fat[size_t(y) * w + x] = 1;
                    break;
                }
            }
    // The biggest connected part.
    lab.assign(g.size(), 0);
    int best = 0, bestN = 0, bestS = 0, id = 0;
    for (int s = 0; s < w * h; ++s) {
        if (!fat[s] || lab[s]) continue;
        int cnt = 0;
        st.assign(1, s);
        lab[s] = ++id;
        while (!st.empty()) {
            int q = st.back();
            st.pop_back();
            ++cnt;
            for (int o : { q - 1, q + 1, q - w, q + w })
                if (fat[o] && !lab[o]) lab[o] = id, st.push_back(o);
        }
        if (cnt > bestN) best = id, bestN = cnt, bestS = s;
    }
    if (!best) return false;
    // Walk its edge, keeping the part on the left (counter-clockwise).
    std::vector<XMFLOAT2> e;
    {
        auto on = [&](int x, int y) { return lab[size_t(y) * w + x] == best; };
        static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
        static const int lx[4] = { 0, -1, -1, 0 }, ly[4] = { 0, 0, -1, -1 }, rx[4] = { 0, 0, -1, -1 }, ry[4] = { -1, 0, 0, -1 };
        int sx = bestS % w, sy = bestS / w, x = sx, y = sy, d = 0;
        do {
            e.push_back({ (float)x, (float)y });
            x += dx[d], y += dy[d];
            bool L = on(x + lx[d], y + ly[d]), Rr = on(x + rx[d], y + ry[d]);
            if (L && Rr) d = (d + 3) % 4;
            else if (!L) d = (d + 1) % 4;
        } while ((x != sx || y != sy) && e.size() < 20000);
    }
    // Drop the points that change the outline least.
    const int ne = (int)e.size();
    std::vector<int> pr(ne), nx(ne), live(ne);
    std::vector<float> ar(ne);
    auto area = [&](int i) {
        const XMFLOAT2 &a = e[pr[i]], &b = e[i], &q = e[nx[i]];
        return fabsf((b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x)) * 0.5f;
    };
    for (int i = 0; i < ne; ++i) pr[i] = (i + ne - 1) % ne, nx[i] = (i + 1) % ne, live[i] = i;
    for (int i = 0; i < ne; ++i) ar[i] = area(i);
    while ((int)live.size() > it.maxPts) {
        int bi = 0;
        for (int i = 1; i < (int)live.size(); ++i)
            if (ar[live[i]] < ar[live[bi]]) bi = i;
        int i = live[bi], a = pr[i], q = nx[i];
        float v = ar[i];
        live[bi] = live.back();
        live.pop_back();
        nx[a] = q, pr[q] = a;
        ar[a] = std::max(area(a), v), ar[q] = std::max(area(q), v);
    }
    std::sort(live.begin(), live.end());
    if (live.size() < 3) return false;
    Window res;
    for (int i : live) res.pts.push_back({ (e[i].x - pad) * step + x0, (e[i].y - pad) * step + y0 });
    XMStoreFloat3(&res.pos, c);
    XMMATRIX M(r, u, nn, XMVectorSet(0, 0, 0, 1));
    XMStoreFloat4(&res.rot, XMQuaternionNormalize(XMQuaternionRotationMatrix(M)));
    RecentreShape(res);
    res.lock = LOCK_ALL;
    out = std::move(res);
    return true;
}

// New sightings: only used when the head was nearly still, so the small delay of the camera doesn't matter.
static void QrSightings(double now) {
    static FILE* f = nullptr;
    static double nextOpen = 0;
    if (!f) {
        if (now < nextOpen) return;
        nextOpen = now + 2;
        f = fopen((g_dir + PATH_SEP "qr_live.bin").c_str(), "rb");
        if (!f) return;
        setvbuf(f, nullptr, _IONBF, 0);
        Log("QR tracking: QRTracker data found.\n");
    }
    QrLive L;
    if (fseek(f, 0, SEEK_SET) || fread(&L, sizeof L, 1, f) != 1) {
        fclose(f);
        f = nullptr;
        return;
    }
    if (memcmp(L.magic, "AVQRLV1", 8) || L.seq0 != L.seq1) return;
    for (const QrLiveTag& t : L.tag) {
        if (t.id < 1 || t.id > kQrMax) continue;
        QrItem& it = g_qr[t.id - 1];
        if (!it.loaded || t.count == it.lastCount) continue;
        if (now - t.time < 0.10) continue; // wait until the head's movement just after the picture is known too
        it.lastCount = t.count;
        if (now - t.time > 0.8 || t.time > now) continue;
        bool finite = true;
        for (float v : t.q) finite = finite && std::isfinite(v);
        for (float v : t.dir) finite = finite && std::isfinite(v);
        for (float v : t.lens) finite = finite && std::isfinite(v);
        if (!finite) continue;
        const QrHead* h = nullptr;
        float move = 0, turn = 0;
        bool before = false, after = false;
        for (auto& e : g_qrHead)
            if (!h || fabs(e.t - t.time) < fabs(h->t - t.time)) h = &e;
        if (!h || fabs(h->t - t.time) > 0.05) continue;
        for (auto& e : g_qrHead) {
            if (fabs(e.t - t.time) > 0.12) continue;
            (e.t < t.time ? before : after) = true;
            move = std::max(move, XMVectorGetX(XMVector3Length(XMLoadFloat3(&e.p) - XMLoadFloat3(&h->p))));
            float d = fabsf(XMVectorGetX(XMQuaternionDot(XMLoadFloat4(&e.q), XMLoadFloat4(&h->q))));
            turn = std::max(turn, 2 * acosf(std::min(1.0f, d)));
        }
        if (!before || !after || move > 0.012f || turn > 0.02f) continue; // 12 mm, about 1 degree
        const XMVECTOR hq = XMLoadFloat4(&h->q);
        XMVECTOR inHead = XMVectorSet(t.dir[0] * it.size + t.lens[0] + g_qrOff[0], t.dir[1] * it.size + t.lens[1] + g_qrOff[1],
            t.dir[2] * it.size + t.lens[2] + g_qrOff[2], 0);
        XMVECTOR p = XMVector3Rotate(inHead, hq) + XMLoadFloat3(&h->p);
        XMVECTOR q = XMQuaternionNormalize(XMQuaternionMultiply(XMVectorSet(t.q[0], t.q[1], t.q[2], t.q[3]), hq));
        it.lastSeen = now;
        auto off = [&](const XMFLOAT3& a, const XMFLOAT4& b, float& mm, float& rad) {
            mm = XMVectorGetX(XMVector3Length(p - XMLoadFloat3(&a)));
            rad = 2 * acosf(std::min(1.0f, fabsf(XMVectorGetX(XMQuaternionDot(q, XMLoadFloat4(&b))))));
        };
        float d, a;
        if (it.placed) {
            off(it.pos, it.rot, d, a);
            if (d < 0.02f && a < 0.07f) { // the same place: average it
                float s = std::max(0.12f, 1.0f / ++it.good);
                XMStoreFloat3(&it.pos, XMVectorLerp(XMLoadFloat3(&it.pos), p, s));
                XMStoreFloat4(&it.rot, XMQuaternionNormalize(XMQuaternionSlerp(XMLoadFloat4(&it.rot), q, s)));
                it.haveCand = false;
                continue;
            }
        }
        // Somewhere new: believe it when two sightings in a row are close to each other.
        if (it.haveCand) off(it.candPos, it.candRot, d, a);
        bool agree = it.haveCand && now - it.candTime < 2.5 && d < 0.04f && a < 0.2f;
        XMStoreFloat3(&it.candPos, p);
        XMStoreFloat4(&it.candRot, q);
        it.candTime = now;
        it.haveCand = true;
        if (!agree) continue;
        if (!it.placed || XMVectorGetX(XMVector3Length(p - XMLoadFloat3(&it.pos))) > 0.05f)
            Log("QR %d: placed at %.3f %.3f %.3f (fit error %.2f px).\n", t.id, XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p), t.err);
        it.pos = it.candPos;
        it.rot = it.candRot;
        it.placed = true;
        it.good = 1;
        it.nextOutline = 0;
    }
}

static void QrUpdate(XrSpace space, XMVECTOR head, XMVECTOR headRot) {
    const double now = Now();
    if (now >= g_qrNextScan) {
        g_qrNextScan = now + 3;
        QrScanFiles();
    }
    bool any = false;
    for (auto& it : g_qr) any = any || it.loaded;
    if (space != g_qrSpace) { // a new world: old places mean nothing there
        g_qrSpace = space;
        g_qrHead.clear();
        for (auto& it : g_qr) it.placed = it.haveCand = it.haveWin = false;
    }
    if (any) {
        QrHead h{ now, {}, {} };
        XMStoreFloat3(&h.p, head);
        XMStoreFloat4(&h.q, headRot);
        g_qrHead.push_back(h);
        while (!g_qrHead.empty() && now - g_qrHead.front().t > 1.0) g_qrHead.erase(g_qrHead.begin());
        QrSightings(now);
        // One outline per frame at most, each about 12 times a second.
        QrItem* due = nullptr;
        for (auto& it : g_qr)
            if (it.loaded && it.placed && now >= it.nextOutline && (!due || it.nextOutline < due->nextOutline)) due = &it;
        if (due) {
            due->haveWin = QrOutline(*due, head, due->win);
            due->nextOutline = now + 0.08;
        }
    }
    if (g_calibrating) return; // depth calibration hides every other window
    for (int i = 0; i < kQrMax; ++i) {
        QrItem& it = g_qr[i];
        const bool show = it.loaded && it.placed && it.haveWin;
        int at = -1;
        for (int k = (int)g_windows.size() - 1; k >= 0; --k)
            if (g_windows[k].qr == i + 1) {
                if (at >= 0) g_windows[at].see = 0; // never two for one code
                at = k;
            }
        if (show) {
            it.win.qr = i + 1;
            if (at >= 0) g_windows[at] = it.win;
            else if ((int)g_windows.size() < kMaxWindows) g_windows.push_back(it.win);
        } else if (at >= 0) {
            g_windows.erase(g_windows.begin() + at);
            g_selected = -1;
            for (auto& hd : g_hand)
                if (hd.win >= at) {
                    hd.mode = GRAB_NONE;
                    hd.win = -1;
                }
        }
    }
}
