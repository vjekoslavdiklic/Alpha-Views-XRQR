// QR-tracked equipment cutouts (an addition to Alpha Views XR, GPL-3.0 like the rest).
// QRTracker.exe receives QR code positions from the Quest app and keeps them in qr_live.bin. Each equipment_<id>.eqp
// holds a 3D model placed relative to its QR code. Every frame: QR in the head's frame + the head's pose = QR in the
// game's world; the model's outline, as seen from the head, becomes a free-shape window that follows it.
// Without a QR code: placed_<1-8>.eqp holds a model you put in place by hand, once, with the normal edit mode. It keeps its lean (none, unless it was found
// leaning) and
// is remembered; its outline follows your head in the same way.
// Included by layer.cpp, after Window and its helpers. Called with g_mutex held.

static const int kQrMax = 8;  // QR codes
static const int kQrAll = 16; // and after them the hand-placed ones
#pragma pack(push, 4)
struct QrLiveTag {
    int32_t id;      // 1..8 = QR code, 9..16 = placed_<1-8>.eqp found by its shape, 0 = empty
    uint32_t count;  // goes up with every sighting
    double time;     // when the picture was taken, on Now()'s clock
    float q[4];      // QR -> head rotation (QR: x right, y up, z out of the paper)
    float dir[3];    // QR centre in the head's frame = dir * QR size + lens
    float lens[3];
    float err;       // fit error, camera pixels
    float pad;
};
struct QrLive {
    char magic[8];   // "AVQRLV2"
    uint32_t seq0;
    QrLiveTag tag[kQrAll];
    uint32_t seq1;   // same as seq0 when the file was read whole
};
// The other way: where the head is, for QRTracker's shape search (qr_head.bin).
struct QrHeadOut {
    char magic[8]; // "AVQRHD1"
    uint32_t seq0;
    double time;
    float p[3], q[4];
    uint32_t seq1;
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
    int agree = 0;           // new sightings in a row that agree
    int good = 0;            // accepted sightings since it was (re)placed
    bool placed = false, haveCand = false;
    XMFLOAT3 pos{}, candPos{};
    XMFLOAT4 rot{ 0, 0, 0, 1 }, candRot{ 0, 0, 0, 1 };
    double candTime = 0, lastSeen = -1, nextOutline = 0;
    bool haveWin = false;
    Window win;
    // Hand-placed ones
    XMFLOAT3 start{ 0, -0.35f, -0.55f }; // where it first appears, from the head
    bool toFront = false, unsaved = false;
    bool settled = false;    // moved by hand or found: until then it stays near the head
    double farSince = -1;
};
static QrItem g_qr[kQrAll];
static bool g_qrPlacesRead = false;
struct QrHead { double t; XMFLOAT3 p; XMFLOAT4 q; };
static std::vector<QrHead> g_qrHead; // the last seconds of head poses: a shape search can take a while
static XrSpace g_qrSpace = XR_NULL_HANDLE;
// Where the head really is now. Games draw for a moment that is still to come (a slow game a tenth of a second ahead), so the pose
// they draw with doesn't belong to a camera picture taken now. With the runtime's clock conversion the pose for "now" can be asked for.
static XrSpace g_qrView = XR_NULL_HANDLE;    // the head, as a space; made when first needed, gone with the session
static bool g_qrViewTried = false, g_qrExact = false;
#ifdef _WIN32
static const char* const kQrTimeExt = "XR_KHR_win32_convert_performance_counter_time";
typedef XrResult(XRAPI_PTR* PFN_QrToTime)(XrInstance, const LARGE_INTEGER*, XrTime*);
#else
static const char* const kQrTimeExt = "XR_KHR_convert_timespec_time";
typedef XrResult(XRAPI_PTR* PFN_QrToTime)(XrInstance, const struct timespec*, XrTime*);
#endif
static PFN_QrToTime nQrToTime = nullptr;
// Two spaces of our own that stay with the real room: when the game's zero point moves (it recentres, or uses another space), they show by how much.
struct QrAnchor { XrSpace space = XR_NULL_HANDLE; bool now = false, had = false; XMFLOAT3 p{}, p0{}; XMFLOAT4 q{ 0, 0, 0, 1 }, q0{ 0, 0, 0, 1 }; }; // its pose in the game's space: this frame, the frame before
static QrAnchor g_qrAnchor[2]; // STAGE, LOCAL
static bool QrHeadNow(XrSpace space, QrHead& h) {
    for (auto& a : g_qrAnchor) a.now = false;
    if (!nQrToTime || !g_session || !nCreateReferenceSpace || !nLocateSpace) return false;
    if (!g_qrViewTried) {
        g_qrViewTried = true;
        XrReferenceSpaceCreateInfo ci{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
        ci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        ci.poseInReferenceSpace.orientation.w = 1;
        if (XR_FAILED(nCreateReferenceSpace(g_session, &ci, &g_qrView))) g_qrView = XR_NULL_HANDLE;
        for (int i = 0; i < 2; ++i) {
            ci.referenceSpaceType = i ? XR_REFERENCE_SPACE_TYPE_LOCAL : XR_REFERENCE_SPACE_TYPE_STAGE;
            g_qrAnchor[i] = QrAnchor();
            if (XR_FAILED(nCreateReferenceSpace(g_session, &ci, &g_qrAnchor[i].space))) g_qrAnchor[i].space = XR_NULL_HANDLE;
        }
    }
    if (g_qrView == XR_NULL_HANDLE) return false;
#ifdef _WIN32
    LARGE_INTEGER c, f;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    const double t = double(c.QuadPart) / double(f.QuadPart);
#else
    timespec c;
    clock_gettime(CLOCK_MONOTONIC, &c);
    const double t = c.tv_sec + c.tv_nsec * 1e-9;
#endif
    XrTime xt = 0;
    XrSpaceLocation loc{ XR_TYPE_SPACE_LOCATION };
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if (XR_FAILED(nQrToTime(g_instance, &c, &xt)) || xt <= 0 || XR_FAILED(nLocateSpace(g_qrView, space, xt, &loc)) ||
        (loc.locationFlags & need) != need)
        return false;
    for (auto& a : g_qrAnchor) {
        XrSpaceLocation l{ XR_TYPE_SPACE_LOCATION };
        if (a.space == XR_NULL_HANDLE || XR_FAILED(nLocateSpace(a.space, space, xt, &l)) || (l.locationFlags & need) != need) continue;
        a.now = true;
        a.p = { l.pose.position.x, l.pose.position.y, l.pose.position.z };
        XMStoreFloat4(&a.q, XMQuaternionNormalize(Q(l.pose.orientation)));
    }
    h.t = t;
    h.p = { loc.pose.position.x, loc.pose.position.y, loc.pose.position.z };
    XMStoreFloat4(&h.q, XMQuaternionNormalize(Q(loc.pose.orientation)));
    return true;
}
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
    XMFLOAT3 st;
    if (ok && id > kQrMax && fread(&st, sizeof st, 1, f) == 1 && std::isfinite(st.x) && std::isfinite(st.y) && std::isfinite(st.z))
        it.start = { std::clamp(st.x, -1.5f, 1.5f), std::clamp(st.y, -1.5f, 1.5f), std::clamp(st.z, -2.0f, -0.2f) };
    fclose(f);
    if (!ok) return false;
    it.size = size;
    it.margin = std::clamp(margin, 0.0f, 0.3f);
    it.maxPts = std::clamp((int)pts, 6, kMaxShapePts);
    return true;
}
// Hand-placed models' places, per game: placed_<game>.cfg, one line each: number, position, rotation.
static std::string QrPlacesPath() {
    std::string p = ConfigPath();
    size_t k = p.rfind("windows_");
    return k == std::string::npos ? p + ".placed" : p.replace(k, 8, "placed_");
}
static void QrReadPlaces() {
    FILE* f = fopen(QrPlacesPath().c_str(), "r");
    if (!f) return;
    int n;
    XMFLOAT3 p;
    XMFLOAT4 q;
    while (fscanf(f, "%d %f %f %f %f %f %f %f", &n, &p.x, &p.y, &p.z, &q.x, &q.y, &q.z, &q.w) == 8) {
        float l = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
        if (n < 1 || n > kQrMax || !std::isfinite(p.x + p.y + p.z) || !(l > 0.5f && l < 2)) continue;
        QrItem& it = g_qr[kQrMax + n - 1];
        it.pos = p;
        XMStoreFloat4(&it.rot, XMQuaternionNormalize(XMLoadFloat4(&q)));
        it.placed = it.settled = true;
    }
    fclose(f);
}
static void QrSavePlaces() {
    FILE* f = fopen(QrPlacesPath().c_str(), "w");
    if (!f) return;
    for (int i = kQrMax; i < kQrAll; ++i) {
        const QrItem& it = g_qr[i];
        if (it.placed && it.settled)
            fprintf(f, "%d %f %f %f %f %f %f %f\n", i - kQrMax + 1, it.pos.x, it.pos.y, it.pos.z, it.rot.x, it.rot.y, it.rot.z, it.rot.w);
    }
    fclose(f);
}
// Ctrl+Alt+H: every hand-placed model comes back in front of you.
static void QrToFront() {
    for (int i = kQrMax; i < kQrAll; ++i) g_qr[i].toFront = g_qr[i].loaded;
}
static void QrScanFiles() {
    FILE* f = fopen((g_dir + PATH_SEP "qr_settings.cfg").c_str(), "r");
    float o[3] = {};
    if (f) {
        if (fscanf(f, "%f %f %f", &o[0], &o[1], &o[2]) == 3)
            for (int i = 0; i < 3; ++i) g_qrOff[i] = std::isfinite(o[i]) ? std::clamp(o[i], -20.0f, 20.0f) / 100.0f : 0;
        fclose(f);
    }
    for (int i = 0; i < kQrAll; ++i) {
        const bool byHand = i >= kQrMax;
        const char* what = byHand ? "Hand-placed" : "QR";
        const int no = byHand ? i - kQrMax + 1 : i + 1;
        std::string p = g_dir + (byHand ? PATH_SEP "placed_" : PATH_SEP "equipment_") + std::to_string(no) + ".eqp";
        long long s = QrStamp(p);
        if (s == g_qr[i].stamp) continue;
        g_qr[i].stamp = s;
        bool was = g_qr[i].loaded;
        g_qr[i].loaded = s != -1 && QrLoad(p, i + 1, g_qr[i]);
        g_qr[i].nextOutline = 0;
        if (g_qr[i].loaded)
            Log("%s %d: model loaded, %d triangles.\n", what, no, (int)g_qr[i].v.size() / 3);
        else if (s != -1) Log("%s %d: %s could not be read.\n", what, no, p.c_str());
        else if (was) Log("%s %d: model removed.\n", what, no);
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

static bool QrHeld(int at);
// The head's place, about 50 times a second, into the file QRTracker made.
static void QrTellHead(const QrHead& h) {
    static FILE* f = nullptr;
    static double next = 0, nextOpen = 0;
    static uint32_t seq = 0;
    if (h.t < next) return;
    next = h.t + 0.02;
    if (!f) {
        if (h.t < nextOpen) return;
        nextOpen = h.t + 2;
        f = fopen((g_dir + PATH_SEP "qr_head.bin").c_str(), "r+b");
        if (!f) return;
        setvbuf(f, nullptr, _IONBF, 0);
    }
    QrHeadOut o{ { 'A', 'V', 'Q', 'R', 'H', 'D', '1', 0 }, ++seq, h.t, { h.p.x, h.p.y, h.p.z }, { h.q.x, h.q.y, h.q.z, h.q.w }, seq };
    if (fseek(f, 0, SEEK_SET) || fwrite(&o, sizeof o, 1, f) != 1) {
        fclose(f);
        f = nullptr;
    }
}

// New sightings: only used when the head was nearly still, so the small delay of the camera doesn't matter.
static float QrAngle(const XMFLOAT4& a, const XMFLOAT4& b) {
    return 2 * acosf(std::min(1.0f, fabsf(XMVectorGetX(XMQuaternionDot(XMLoadFloat4(&a), XMLoadFloat4(&b))))));
}
// The head's pose at a time, between the two nearest known ones.
static bool QrHeadAt(double t, QrHead& o) {
    const QrHead *a = nullptr, *b = nullptr;
    for (auto& e : g_qrHead) {
        if (e.t <= t) a = &e;
        else {
            b = &e;
            break;
        }
    }
    if (!a || !b || t - a->t > 0.12 || b->t - t > 0.12) return false;
    const float k = float((t - a->t) / (b->t - a->t));
    o.t = t;
    XMStoreFloat3(&o.p, XMVectorLerp(XMLoadFloat3(&a->p), XMLoadFloat3(&b->p), k));
    XMStoreFloat4(&o.q, XMQuaternionNormalize(XMQuaternionSlerp(XMLoadFloat4(&a->q), XMLoadFloat4(&b->q), k)));
    return true;
}
static void QrOne(const QrLiveTag& t, double now);
// ---- Staying with the real room ----
// The game's zero point can move against the real room: a recentre, or the game starts using another space. The cockpit moves with it, so the game
// looks right, but the real items don't. Everything of ours is carried over then: new place = old place turned about the vertical by q, plus p.
struct QrMove { XMVECTOR q = XMQuaternionIdentity(), p = XMVectorZero(); };
static XMFLOAT4 g_qrTurned{ 0, 0, 0, 1 }; // all moves so far: QRTracker gets head poses without them, so for it the room never moves
static XMFLOAT3 g_qrMoved{};
static XMVECTOR QrApply(const QrMove& m, XMVECTOR v) { return XMVector3Rotate(v, m.q) + m.p; }
static float QrYaw(XMVECTOR q) { return 2 * atan2f(XMVectorGetY(q), XMVectorGetW(q)); }
static void QrCarry(const QrMove& m, double before, const char* why) { // before: head poses known until then are from the old zero point
    auto pos = [&](XMFLOAT3& p) { XMStoreFloat3(&p, QrApply(m, XMLoadFloat3(&p))); };
    auto rot = [&](XMFLOAT4& q) { XMStoreFloat4(&q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&q), m.q))); };
    for (auto& it : g_qr) {
        pos(it.pos), rot(it.rot), pos(it.candPos), rot(it.candRot), pos(it.win.pos), rot(it.win.rot);
        if (it.settled) it.unsaved = true;
    }
    for (auto& w : g_windows)
        if (w.qr) pos(w.pos), rot(w.rot);
    for (auto& h : g_qrHead)
        if (h.t < before) pos(h.p), rot(h.q);
    pos(g_qrMoved), rot(g_qrTurned);
    static int told = 0;
    if (++told <= 60)
        Log("The game's zero point moved against the room (%.1f deg, %.0f mm at the head; %s): cutouts carried along.\n", 57.3f * remainderf(QrYaw(m.q), XM_2PI),
            g_qrHead.empty() ? 0.0f : 1000 * XMVectorGetX(XMVector3Length(QrApply(m, XMLoadFloat3(&g_qrHead.back().p)) - XMLoadFloat3(&g_qrHead.back().p))), why);
}
// The move that takes one pose to another. False unless it is only a turn about the vertical and a shift, as recentring is.
static bool QrBetween(XMVECTOR p0, XMVECTOR q0, XMVECTOR p1, XMVECTOR q1, QrMove& m) {
    XMVECTOR d = XMQuaternionNormalize(XMQuaternionMultiply(XMQuaternionInverse(q0), q1));
    const XMVECTOR up = XMVectorSet(0, 1, 0, 0);
    const float tilt = acosf(std::clamp(XMVectorGetY(XMVector3Rotate(up, d)), -1.0f, 1.0f));
    m.q = XMQuaternionRotationAxis(up, QrYaw(d));
    m.p = p1 - XMVector3Rotate(p0, m.q);
    return tilt < 0.035f;
}
// Called with every new head pose, before it joins the others. The real head moves smoothly; a jump is the zero point's.
static bool QrKeepRoom(const QrHead& h) { // false: wait a frame before using this pose
    static bool pending = false; // a jump that only the head's pose shows: the next frame tells whether the head really just moved fast
    static QrMove jump;
    static double jumpAt = 0;
    const size_t n = g_qrHead.size();
    const bool fresh = n < 2 || h.t - g_qrHead[n - 1].t > 0.15;
    if (n && h.t - g_qrHead[n - 1].t < 1e-4) return true;
    const XMVECTOR hp = XMLoadFloat3(&h.p), hq = XMLoadFloat4(&h.q);
    // Where the head would be now if it had gone on as before
    XMVECTOR ep = hp, eq = hq;
    float speed = 0, turning = 0;
    if (n) {
        const QrHead& a = g_qrHead[n - 1];
        ep = XMLoadFloat3(&a.p), eq = XMLoadFloat4(&a.q);
        if (!fresh && !(pending && n < 3)) {
            const QrHead &b = pending ? g_qrHead[n - 3] : g_qrHead[n - 2], &c = pending ? g_qrHead[n - 2] : a; // the last two before any jump
            const float k = float(std::min(2.0, (h.t - a.t) / std::max(0.004, c.t - b.t)));
            const XMVECTOR v = XMLoadFloat3(&c.p) - XMLoadFloat3(&b.p);
            XMVECTOR w = XMQuaternionMultiply(XMQuaternionInverse(XMLoadFloat4(&b.q)), XMLoadFloat4(&c.q));
            if (XMVectorGetW(w) < 0) w = -w;
            ep += v * k;
            eq = XMQuaternionNormalize(XMQuaternionMultiply(eq, XMQuaternionSlerpV(XMQuaternionIdentity(), w, XMVectorReplicate(std::min(1.0f, k)))));
            speed = XMVectorGetX(XMVector3Length(v)) * k;
            turning = 2 * acosf(std::min(1.0f, fabsf(XMVectorGetW(w)))) * k;
        }
    }
    auto miss = [&](XMVECTOR p, XMVECTOR q) { // how far the head is from there, in metres; a degree counts as a centimetre
        return XMVectorGetX(XMVector3Length(hp - p)) + 0.573f * 2 * acosf(std::min(1.0f, fabsf(XMVectorGetX(XMQuaternionDot(hq, q)))));
    };
    // 1. Our own spaces tell exactly how the game's space moved. If they moved instead (the room's zero point), the head goes on smoothly as it is.
    bool carried = false;
    for (auto& a : g_qrAnchor) {
        QrMove m;
        if (n && !carried && a.now && a.had && QrBetween(XMLoadFloat3(&a.p0), XMLoadFloat4(&a.q0), XMLoadFloat3(&a.p), XMLoadFloat4(&a.q), m)) {
            const XMVECTOR p = QrApply(m, ep), q = XMQuaternionMultiply(eq, m.q);
            const float size = XMVectorGetX(XMVector3Length(p - ep)) + 0.573f * fabsf(remainderf(QrYaw(m.q), XM_2PI));
            if (size > 0.004f && miss(p, q) < miss(ep, eq) - 0.4f * size) {
                QrCarry(m, 1e300, &a == g_qrAnchor ? "seen by the room's space" : "seen by our own space");
                carried = true;
            }
        }
    }
    for (auto& a : g_qrAnchor) a.had = a.now, a.p0 = a.p, a.q0 = a.q;
    if (carried || fresh || !n) {
        pending = false;
        return true;
    }
    // 2. Without their help: the head itself jumped
    if (pending) {
        pending = false;
        if (miss(ep, eq) < 0.03f + 0.5f * (speed + 0.573f * turning)) QrCarry(jump, jumpAt, "the head jumped"); // it went on smoothly after the jump
        return true;
    }
    const float m = miss(ep, eq);
    QrMove j;
    if (m > 0.05f + 1.5f * (speed + 0.573f * turning) && QrBetween(ep, eq, hp, hq, j)) pending = true, jump = j, jumpAt = h.t;
    return !pending;
}
// Counts for the log: why finds are or aren't used.
static int g_qrGot[kQrAll], g_qrUsed[kQrAll], g_qrMoving[kQrAll], g_qrLate[kQrAll];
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
    if (memcmp(L.magic, "AVQRLV2", 8) || L.seq0 != L.seq1) return;
    // Each waits a moment, until the head's movement just after its picture is known too. Newer ones can arrive meanwhile.
    static std::vector<QrLiveTag> wait;
    for (const QrLiveTag& t : L.tag) {
        if (t.id < 1 || t.id > kQrAll) continue;
        QrItem& it = g_qr[t.id - 1];
        if (!it.loaded || t.count == it.lastCount) continue;
        it.lastCount = t.count;
        if (wait.size() < 64) wait.push_back(t);
    }
    for (size_t i = 0; i < wait.size();) {
        const QrLiveTag t = wait[i];
        if (now - t.time < 0.10 && now >= t.time - 1) {
            ++i;
            continue;
        }
        wait.erase(wait.begin() + i);
        ++g_qrGot[t.id - 1];
        QrOne(t, now);
    }
    static double nextNote = 0;
    if (now > nextNote) {
        nextNote = now + 20;
        for (int i = 0; i < 2; ++i) { // slow drifts, which QrKeepRoom can't judge: noted when it's different from the last time
            static float was[2] = { -99, -99 };
            const QrAnchor& a = g_qrAnchor[i];
            const float y = 57.3f * remainderf(QrYaw(XMLoadFloat4(&a.q)), XM_2PI), k = y + 100 * (a.p.x + 2 * a.p.y + 3 * a.p.z);
            if (a.now && fabsf(k - was[i]) > 0.5f) was[i] = k, Log("The room's zero point (%s) in the game's space: %.3f %.3f %.3f, %.1f deg.\n", i ? "seated" : "floor", a.p.x, a.p.y, a.p.z, y);
        }
        for (int i = 0; i < kQrAll; ++i) {
            if (!g_qrGot[i]) continue;
            static int notes = 0;
            if (++notes <= 60)
                Log("%s %d, last 20 s: %d finds, %d used, %d while the head moved, %d too late.\n", i < kQrMax ? "QR" : "Shape", i < kQrMax ? i + 1 : i - kQrMax + 1,
                    g_qrGot[i], g_qrUsed[i], g_qrMoving[i], g_qrLate[i]);
            g_qrGot[i] = g_qrUsed[i] = g_qrMoving[i] = g_qrLate[i] = 0;
        }
    }
}
static void QrOne(const QrLiveTag& t, double now) {
    {
        const bool shape = t.id > kQrMax;
        QrItem& it = g_qr[t.id - 1];
        if (!it.loaded) return;
        if (now - t.time > (shape ? 7.0 : 0.8) || t.time > now) { // the shape search can take a while
            ++g_qrLate[t.id - 1];
            return;
        }
        bool finite = true;
        for (float v : t.q) finite = finite && std::isfinite(v);
        for (float v : t.dir) finite = finite && std::isfinite(v);
        for (float v : t.lens) finite = finite && std::isfinite(v);
        if (!finite) return;
        QrHead at;
        if (!QrHeadAt(t.time, at)) {
            ++g_qrLate[t.id - 1];
            return;
        }
        const QrHead* h = &at;
        float move = 0, turn = 0;
        bool before = false, after = false;
        for (auto& e : g_qrHead) {
            if (fabs(e.t - t.time) > 0.12) continue;
            (e.t < t.time ? before : after) = true;
            move = std::max(move, XMVectorGetX(XMVector3Length(XMLoadFloat3(&e.p) - XMLoadFloat3(&h->p))));
            turn = std::max(turn, QrAngle(e.q, h->q));
        }
        // Nearly still: 12 mm, about 1 degree. When the head's pose at the picture's own time is known, slow movement is fine too.
        const bool easy = shape && g_qrExact;
        if (!before || !after || move > (easy ? 0.030f : 0.012f) || turn > (easy ? 0.06f : 0.02f)) {
            ++g_qrMoving[t.id - 1];
            return;
        }
        const XMVECTOR hq = XMLoadFloat4(&h->q);
        const float size = shape ? 1.0f : it.size;
        XMVECTOR inHead = XMVectorSet(t.dir[0] * size + t.lens[0] + g_qrOff[0], t.dir[1] * size + t.lens[1] + g_qrOff[1],
            t.dir[2] * size + t.lens[2] + g_qrOff[2], 0);
        XMVECTOR p = XMVector3Rotate(inHead, hq) + XMLoadFloat3(&h->p);
        XMVECTOR q = XMQuaternionNormalize(XMQuaternionMultiply(XMVectorSet(t.q[0], t.q[1], t.q[2], t.q[3]), hq));
        if (shape) { // it may lean; the tracker has already decided whether it stands level
            bool held = false;
            for (int k = 0; k < (int)g_windows.size(); ++k)
                if (g_windows[k].qr == t.id) held = held || QrHeld(k);
            if (held) return;
        }
        it.lastSeen = now;
        ++g_qrUsed[t.id - 1];
        auto off = [&](const XMFLOAT3& a, const XMFLOAT4& b, float& mm, float& rad) {
            mm = XMVectorGetX(XMVector3Length(p - XMLoadFloat3(&a)));
            rad = 2 * acosf(std::min(1.0f, fabsf(XMVectorGetX(XMQuaternionDot(q, XMLoadFloat4(&b))))));
        };
        float d, a;
        if (it.placed) {
            off(it.pos, it.rot, d, a);
            if (d < (shape ? 0.03f : 0.02f) && a < (shape ? 0.35f : 0.07f) && (!shape || it.good > 0)) { // the same place: average it
                float s = std::max(d > 0.008f ? 0.12f : 0.05f, 1.0f / ++it.good); // steady when it's still, quicker when it moves
                XMStoreFloat3(&it.pos, XMVectorLerp(XMLoadFloat3(&it.pos), p, s));
                XMStoreFloat4(&it.rot, XMQuaternionNormalize(XMQuaternionSlerp(XMLoadFloat4(&it.rot), q, s)));
                it.haveCand = false;
                it.agree = 0;
                if (shape) it.unsaved = it.settled = true, it.nextOutline = std::min(it.nextOutline, now);
                return;
            }
        }
        // Somewhere new: believe it when two sightings in a row are close to each other.
        if (it.haveCand) off(it.candPos, it.candRot, d, a);
        bool agree = it.haveCand && now - it.candTime < (shape ? 10 : 2.5) && d < 0.04f && a < 0.2f;
        XMStoreFloat3(&it.candPos, p);
        XMStoreFloat4(&it.candRot, q);
        it.candTime = now;
        it.haveCand = true;
        it.agree = agree ? it.agree + 1 : 0;
        if (it.agree < (shape ? 2 : 1)) return; // a shape needs three in a row
        it.agree = 0;
        if (!it.placed || XMVectorGetX(XMVector3Length(p - XMLoadFloat3(&it.pos))) > 0.05f)
            Log(shape ? "Shape %d: found at %.3f %.3f %.3f (score %.2f).\n" : "QR %d: placed at %.3f %.3f %.3f (fit error %.2f px).\n",
                shape ? t.id - kQrMax : t.id, XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p), t.err);
        it.pos = it.candPos;
        it.rot = it.candRot;
        it.placed = true;
        it.good = 1;
        it.nextOutline = 0;
        if (shape) it.haveWin = false, it.unsaved = it.settled = true; // the window moves there with its next outline
    }
}

// Is a hand holding this window (or all of them)?
static bool QrHeld(int at) {
    for (auto& h : g_hand)
        if (h.mode == GRAB_ALL || (h.mode != GRAB_NONE && at >= 0 && h.win == at)) return true;
    return false;
}
// Hand-placed models: take over what the edit mode did to their windows, and put new ones in front of the head.
static void QrByHand(XMVECTOR head, XMVECTOR headRot) {
    if (!g_qrPlacesRead) {
        g_qrPlacesRead = true;
        QrReadPlaces();
    }
    bool held = false, save = false;
    for (int i = kQrMax; i < kQrAll; ++i) {
        QrItem& it = g_qr[i];
        if (!it.loaded) continue;
        if (!it.placed || it.toFront) {
            XMVECTOR f = XMVector3Rotate(XMVectorSet(0, 0, -1, 0), headRot);
            float yaw = atan2f(-XMVectorGetX(f), -XMVectorGetZ(f));
            XMVECTOR q = XMQuaternionRotationAxis(XMVectorSet(0, 1, 0, 0), yaw);
            XMStoreFloat3(&it.pos, head + XMVector3Rotate(XMLoadFloat3(&it.start), q));
            XMStoreFloat4(&it.rot, q);
            it.placed = true;
            it.settled = it.unsaved = false;
            it.toFront = it.haveWin = false;
            it.farSince = -1;
            it.nextOutline = 0;
            Log("Hand-placed %d: put in front of you. Ctrl+Alt+E, then drag it onto the real one.\n", i - kQrMax + 1);
            for (auto& h : g_hand)
                if (h.mode == GRAB_ALL || (h.win >= 0 && h.win < (int)g_windows.size() && g_windows[h.win].qr == i + 1)) h.mode = GRAB_NONE, h.win = -1;
            continue;
        }
        // Put out before the headset was tracking, it can end up on the floor. Not settled yet: bring it back when it's out of reach.
        // Remembered from an earlier time: only when it's nowhere near a seated person, and only at the start.
        const float away = XMVectorGetX(XMVector3Length(XMLoadFloat3(&it.pos) - head));
        const float below = XMVectorGetY(head) - it.pos.y;
        static double since = -1;
        if (since < 0) since = Now();
        const bool lost = it.settled ? (Now() - since < 20 && (away > 2.5f || below > 1.1f)) : (away > 1.1f || below > 0.9f);
        if (!lost) it.farSince = -1;
        else if (it.farSince < 0) it.farSince = Now();
        else if (Now() - it.farSince > 1.0) {
            it.toFront = true;
            continue;
        }
        if (!it.haveWin) continue;
        for (int k = 0; k < (int)g_windows.size(); ++k) {
            Window& w = g_windows[k];
            if (w.qr != i + 1) continue;
            held = held || QrHeld(k);
            it.win.see = w.see;
            XMVECTOR p0 = XMLoadFloat3(&it.win.pos), p1 = XMLoadFloat3(&w.pos), q0 = XMLoadFloat4(&it.win.rot), q1 = XMLoadFloat4(&w.rot);
            float dp = XMVectorGetX(XMVector3Length(p1 - p0)), dq = fabsf(XMVectorGetX(XMQuaternionDot(q0, q1)));
            if (dp < 1e-5f && dq > 0.9999999f) break;
            // Only turning about the vertical counts, so it stays level.
            XMVECTOR d = XMQuaternionMultiply(XMQuaternionInverse(q0), q1);
            XMVECTOR y = XMQuaternionRotationAxis(XMVectorSet(0, 1, 0, 0), 2 * atan2f(XMVectorGetY(d), XMVectorGetW(d)));
            XMStoreFloat3(&it.pos, p1 + XMVector3Rotate(XMLoadFloat3(&it.pos) - p0, y));
            XMStoreFloat4(&it.rot, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&it.rot), y)));
            it.win.pos = w.pos;
            it.win.rot = w.rot;
            it.unsaved = it.settled = true;
            it.good = 0; // moved by hand
            it.nextOutline = 0;
            break;
        }
        save = save || it.unsaved;
    }
    if (save && !held) {
        QrSavePlaces();
        for (auto& it : g_qr) it.unsaved = false;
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
    g_qrSpace = space; // another space is no new world: QrKeepRoom carries everything over
    if (any) {
        QrHead h{ now, {}, {} }, real;
        XMStoreFloat3(&h.p, head);
        XMStoreFloat4(&h.q, headRot);
        // The real one can't be far from the one the game draws with; if it is, something is odd: go by the game's.
        const bool exact = QrHeadNow(space, real) && XMVectorGetX(XMVector3Length(XMLoadFloat3(&real.p) - head)) < 0.6f && QrAngle(real.q, h.q) < 1.2f;
        static int told = -1;
        if (told < 0 || (exact && !told)) {
            told = exact;
            Log(exact ? "QR tracking: using the headset's pose at each picture's own time (the game draws %.0f mm / %.1f deg away from it now).\n"
                      : "QR tracking: only the game's own head pose is known: keep your head still while items are found.\n",
                exact ? 1000 * XMVectorGetX(XMVector3Length(XMLoadFloat3(&real.p) - head)) : 0.0f, exact ? 57.3f * QrAngle(real.q, h.q) : 0.0f);
        }
        static double lastExact = -99;
        if (exact) lastExact = now;
        if (exact || now - lastExact > 1) { // the two don't mix: a short gap is better
            if (exact != g_qrExact) g_qrHead.clear();
            g_qrExact = exact;
            if (exact) h = real;
            if (g_qrHead.empty() || h.t > g_qrHead.back().t) {
                const bool sure = QrKeepRoom(h);
                g_qrHead.push_back(h);
                if (sure) { // for QRTracker, without the moves
                    const XMVECTOR back = XMQuaternionInverse(XMLoadFloat4(&g_qrTurned));
                    QrHead o{ h.t, {}, {} };
                    XMStoreFloat3(&o.p, XMVector3Rotate(XMLoadFloat3(&h.p) - XMLoadFloat3(&g_qrMoved), back));
                    XMStoreFloat4(&o.q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&h.q), back)));
                    QrTellHead(o);
                }
            }
        }
        while (!g_qrHead.empty() && now - g_qrHead.front().t > 8.0) g_qrHead.erase(g_qrHead.begin());
        QrSightings(now);
        if (!g_calibrating) QrByHand(head, headRot);
        // One outline per frame at most, each about 12 times a second.
        QrItem* due = nullptr;
        for (int i = 0; i < kQrAll; ++i) {
            QrItem& it = g_qr[i];
            if (!it.loaded || !it.placed || now < it.nextOutline || (due && it.nextOutline >= due->nextOutline)) continue;
            int at = -1;
            for (int k = 0; i >= kQrMax && k < (int)g_windows.size(); ++k)
                if (g_windows[k].qr == i + 1) at = k;
            if (at < 0 || !QrHeld(at)) due = &it; // its shape waits while a hand holds it
        }
        if (due) {
            const float see = due->win.see;
            due->haveWin = QrOutline(*due, head, due->win);
            if (due >= g_qr + kQrMax) {
                due->win.see = see;
                due->win.lock = LOCK_TILT | LOCK_ROLL | LOCK_SIZE | LOCK_DEPTH | LOCK_SHAPE; // slide and turn, always level
            }
            due->nextOutline = now + 0.08;
        }
    }
    if (g_calibrating) return; // depth calibration hides every other window
    for (int i = 0; i < kQrAll; ++i) {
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
            if (g_selected >= at) g_selected = -1;
            for (auto& hd : g_hand)
                if (hd.win >= at) {
                    hd.mode = GRAB_NONE;
                    hd.win = -1;
                }
        }
    }
}
