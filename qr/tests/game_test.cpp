// A slow game that draws ahead of time, as Microsoft Flight Simulator does: 30 frames a second, each for a moment 90 ms from now, with now and
// then a frame in another space, while the head keeps moving. An item found in camera pictures must end up where it really is.
// Built by qr/dev/test-linux.sh. "plain" as second argument: a runtime without the clock extension.
#include "../../layer.cpp"
static const double kAhead = 0.09;
static double T0;
static void HeadTrue(double t, XMVECTOR& p, XMVECTOR& q) { // looks around slowly: up to about 20 degrees a second
    t -= T0;
    p = XMVectorSet(0.05f * sinf(1.1f * t), 1.2f + 0.02f * sinf(1.7f * t), 0.04f * sinf(0.9f * t), 0);
    q = XMQuaternionNormalize(XMQuaternionRotationRollPitchYaw(-0.4f + 0.12f * sinf(1.3f * t), 0.3f * sinf(1.2f * t), 0));
}
static XrResult XRAPI_CALL T_Time(XrInstance, const struct timespec* c, XrTime* t) { *t = c->tv_sec * 1000000000LL + c->tv_nsec + 5000000000LL; return XR_SUCCESS; }
static XrResult XRAPI_CALL T_Create(XrSession, const XrReferenceSpaceCreateInfo* i, XrSpace* s) { if (i->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_VIEW) return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED; *s = (XrSpace)99; return XR_SUCCESS; }
static XrResult XRAPI_CALL T_Locate(XrSpace, XrSpace, XrTime t, XrSpaceLocation* l) {
    XMVECTOR p, q; HeadTrue((t - 5000000000LL) * 1e-9, p, q);
    l->locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    l->pose = { { XMVectorGetX(q), XMVectorGetY(q), XMVectorGetZ(q), XMVectorGetW(q) }, { XMVectorGetX(p), XMVectorGetY(p), XMVectorGetZ(p) } }; return XR_SUCCESS;
}
int main(int n, char** v) {
    const bool plain = n > 2; g_dir = v[1]; g_log = stdout; g_appName = "Test"; g_session = (XrSession)5; T0 = Now();
    if (!plain) nQrToTime = T_Time; nCreateReferenceSpace = T_Create; nLocateSpace = T_Locate;
    const XMVECTOR item = XMVectorSet(-0.2f, 0.75f, -0.55f, 0), turn = XMQuaternionRotationAxis(XMVectorSet(0, 1, 0, 0), 0.5f);
    QrLive L{}; memcpy(L.magic, "AVQRLV2", 8); std::string live = g_dir + "/qr_live.bin"; uint32_t c = 0; double nextPic = T0 + 0.5, foundAt = -1; unsigned rnd = 7;
    auto write = [&] { FILE* f = fopen(live.c_str(), c ? "r+b" : "wb"); fwrite(&L, sizeof L, 1, f); fclose(f); }; write();
    std::vector<std::pair<double, QrLiveTag>> way; // pictures take 0.15 s to be worked out
    for (int f = 0; Now() - T0 < 12; ++f) {
        double now = Now();
        if (now >= nextPic) { nextPic = now + 0.3; XMVECTOR p, q; HeadTrue(now, p, q); XMVECTOR inv = XMQuaternionConjugate(q), d = XMVector3Rotate(item - p, inv), r = XMQuaternionMultiply(turn, inv);
            QrLiveTag t{}; t.id = 9; t.count = ++c; t.time = now; XMFLOAT4 o; XMStoreFloat4(&o, r); t.q[0] = o.x; t.q[1] = o.y; t.q[2] = o.z; t.q[3] = o.w; for (int k = 0; k < 3; ++k) { rnd = rnd * 1103515245 + 12345; t.dir[k] = (k == 0 ? XMVectorGetX(d) : k == 1 ? XMVectorGetY(d) : XMVectorGetZ(d)) + (int((rnd >> 16) % 100) - 50) * 0.00006f; } t.err = .9f; way.push_back({ now + 0.15, t }); }
        while (!way.empty() && now >= way[0].first) { L.tag[8] = way[0].second; L.seq1 = ++L.seq0; write(); way.erase(way.begin()); }
        XMVECTOR p, q; HeadTrue(now + kAhead, p, q); QrUpdate((XrSpace)(size_t)(f % 40 == 39 ? 2 : 1), p, q);
        if (foundAt < 0 && g_qr[8].settled) foundAt = now - T0 - 0.5;
        usleep(33000);
    }
    XMFLOAT3 e; XMStoreFloat3(&e, XMLoadFloat3(&g_qr[8].pos) - item); float mm = 1000 * sqrtf(e.x * e.x + e.y * e.y + e.z * e.z), deg = 57.3f * 2 * acosf(std::min(1.f, fabsf(XMVectorGetX(XMQuaternionDot(XMLoadFloat4(&g_qr[8].rot), turn)))));
    const bool ok = foundAt >= 0 && foundAt < 4 && mm < 8 && deg < 2; printf("%s: found after %.1f s, %.1f mm / %.1f deg off\n", ok ? "slow game, moving head: PASS" : "slow game, moving head: FAIL", foundAt, mm, deg); return !ok;
}
