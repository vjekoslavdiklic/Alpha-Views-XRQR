// The game's zero point moves (a recentre by 17.5 degrees, as in Microsoft Flight Simulator) after an item was found, and nothing is found afterwards:
// its cutout must stay on the real item. jump_test <folder with placed_1.eqp> <own | blind | room | fast | flip>
//   own: our own spaces show the move.  blind: nothing but the head's pose does.  room: our spaces move, the game's doesn't.
//   fast: no move, only quick head turns.  flip: the game uses another space for a frame now and then.
#include "../../layer.cpp"
static double T0; static std::string mode; static double jumpT = 4; static bool own = true;
static const XMVECTOR kUp = XMVectorSet(0, 1, 0, 0);
static void Real(double t, XMVECTOR& p, XMVECTOR& q) { // the head in the real room
    t -= T0; const float u = mode == "fast" ? std::clamp(float(t - jumpT) / 0.6f, 0.0f, 1.0f) : 0, a = 0.3f * sinf(1.2f * t) * (1 - u) + 0.9f * sinf(3.5f * t) * u; // fast: up to 180 degrees a second
    p = XMVectorSet(0.05f * sinf(1.1f * t), 1.2f + 0.02f * sinf(1.7f * t), 0.04f * sinf(0.9f * t), 0); q = XMQuaternionNormalize(XMQuaternionRotationRollPitchYaw(-0.4f + 0.12f * sinf(1.3f * t), a, 0));
}
static QrMove Shift(double t, int which) { // room -> a space. which: 0 the game's, 1 ours
    QrMove m; const bool after = t - T0 > jumpT; bool moved = after && mode != "fast" && mode != "flip" && (which == 0 ? mode != "room" : mode == "room" || mode == "blind");
    if (moved) m.q = XMQuaternionRotationAxis(kUp, 17.5f / 57.3f), m.p = XMVectorSet(0.12f, -0.05f, 0.2f, 0); return m;
}
static QrMove Other() { QrMove m; m.q = XMQuaternionRotationAxis(kUp, -0.6f); m.p = XMVectorSet(-0.3f, 0.1f, 0.1f, 0); return m; }
static void Seen(double t, int which, XrSpace base, XMVECTOR& p, XMVECTOR& q) { Real(t, p, q); QrMove m = Shift(t, which); p = QrApply(m, p); q = XMQuaternionMultiply(q, m.q); if ((size_t)base == 2) { m = Other(); p = QrApply(m, p); q = XMQuaternionMultiply(q, m.q); } }
static XrResult XRAPI_CALL T_Time(XrInstance, const struct timespec* c, XrTime* t) { *t = c->tv_sec * 1000000000LL + c->tv_nsec + 5000000000LL; return XR_SUCCESS; }
static XrResult XRAPI_CALL T_Create(XrSession, const XrReferenceSpaceCreateInfo* i, XrSpace* s) { *s = (XrSpace)(size_t)(90 + i->referenceSpaceType); return XR_SUCCESS; }
static XrResult XRAPI_CALL T_Locate(XrSpace what, XrSpace base, XrTime xt, XrSpaceLocation* l) {
    const double t = (xt - 5000000000LL) * 1e-9; XMVECTOR p, q;
    if ((size_t)what == 90 + XR_REFERENCE_SPACE_TYPE_VIEW) Seen(t, 0, base, p, q);
    else { // ours in the game's: undo ours, then the game's
        QrMove o = Shift(t, 1), g = Shift(t, 0); XMVECTOR iq = XMQuaternionInverse(o.q); p = XMVector3Rotate(-o.p, iq); q = iq; p = QrApply(g, p); q = XMQuaternionMultiply(q, g.q); if ((size_t)base == 2) { o = Other(); p = QrApply(o, p); q = XMQuaternionMultiply(q, o.q); } }
    l->locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT; l->pose = { { XMVectorGetX(q), XMVectorGetY(q), XMVectorGetZ(q), XMVectorGetW(q) }, { XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p) } }; return XR_SUCCESS;
}
int main(int, char** v) {
    mode = v[2]; g_dir = v[1]; g_log = stdout; g_appName = "Test"; g_session = (XrSession)5; T0 = Now(); nQrToTime = T_Time; nCreateReferenceSpace = T_Create; nLocateSpace = T_Locate;
    const XMVECTOR item = XMVectorSet(-0.2f, 0.75f, -0.55f, 0), turn = XMQuaternionRotationAxis(kUp, 0.5f); QrLive L{}; memcpy(L.magic, "AVQRLV2", 8); const std::string live = g_dir + "/qr_live.bin", heads = g_dir + "/qr_head.bin"; fclose(fopen(heads.c_str(), "wb"));
    uint32_t c = 0; bool made = false; auto write = [&] { FILE* f = fopen(live.c_str(), made ? "r+b" : "wb"); made = true; fwrite(&L, sizeof L, 1, f); fclose(f); }; write(); double next = T0 + 0.5; float worst = 0, worstDeg = 0, tell = 0; int bad = 0, frames = 0;
    for (int f = 0; Now() - T0 < 9; ++f) {
        double now = Now(); XMVECTOR p, q; Real(now, p, q);
        if (now >= next && now - T0 < jumpT - 0.3) { next = now + 0.25; XMVECTOR inv = XMQuaternionConjugate(q), d = XMVector3Rotate(item - p, inv), r = XMQuaternionMultiply(turn, inv); QrLiveTag& t = L.tag[8]; t.id = 9; t.count = ++c; t.time = now; XMFLOAT4 o; XMStoreFloat4(&o, r); t.q[0] = o.x; t.q[1] = o.y; t.q[2] = o.z; t.q[3] = o.w; t.dir[0] = XMVectorGetX(d); t.dir[1] = XMVectorGetY(d); t.dir[2] = XMVectorGetZ(d); t.err = .9f; L.seq1 = ++L.seq0; write(); }
        const XrSpace sp = (XrSpace)(size_t)(mode == "flip" && now - T0 > jumpT && f % 17 < 3 ? 2 : 1); XMVECTOR gp, gq; Seen(now + 0.03, 0, sp, gp, gq); QrUpdate(sp, gp, gq); usleep(22000);
        if (now - T0 > jumpT - 0.2) { // where the item really is in the game's space now
            now = Now(); QrMove m = Shift(now - 0.022, 0); XMVECTOR w = QrApply(m, item), wq = XMQuaternionMultiply(turn, m.q); if ((size_t)sp == 2) { w = QrApply(Other(), w); wq = XMQuaternionMultiply(wq, Other().q); }
            const float e = 1000 * XMVectorGetX(XMVector3Length(w - XMLoadFloat3(&g_qr[8].pos))), a = 57.3f * QrAngle(g_qr[8].rot, [&] { XMFLOAT4 o; XMStoreFloat4(&o, wq); return o; }()); ++frames; bad += e > 15 || a > 2; if (now - T0 > jumpT + 0.3) worst = std::max(worst, e), worstDeg = std::max(worstDeg, a);
            QrHeadOut h; FILE* hf = fopen(heads.c_str(), "rb"); if (hf && fread(&h, sizeof h, 1, hf) == 1 && mode != "room") { XMVECTOR rp, rq; Real(h.time, rp, rq); tell = std::max(tell, 1000 * XMVectorGetX(XMVector3Length(rp - XMVectorSet(h.p[0], h.p[1], h.p[2], 0)))); } if (hf) fclose(hf); } // QRTracker's room must not move
    }
    const bool ok = g_qr[8].settled && worst < 10 && worstDeg < 1 && bad <= 4 && tell < 10; printf("zero point moves, %s: %s: worst %.1f mm / %.1f deg, %d of %d frames off, QRTracker's room %.1f mm\n", mode.c_str(), ok ? "PASS" : "FAIL", worst, worstDeg, bad, frames, tell); return !ok;
}
