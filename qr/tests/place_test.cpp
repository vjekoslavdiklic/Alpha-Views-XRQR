// Hand-placed models without a game: first place, dragging, turning, head movement, remembering. Built by qr/dev/test-linux.sh.
#include "../../layer.cpp"
static int bad = 0;
static void Check(bool ok, const char* what) { printf("%s: %s\n", ok ? "ok" : "FAIL", what); bad += !ok; }
static float Dist(XMFLOAT3 a, XMFLOAT3 b) { return sqrtf((a.x-b.x)*(a.x-b.x) + (a.y-b.y)*(a.y-b.y) + (a.z-b.z)*(a.z-b.z)); }
static Window* Find() { for (auto& w : g_windows) if (w.qr == 9) return &w; return nullptr; }
int main(int, char** v) {
    g_dir = v[1]; g_log = stdout; g_appName = "Test";
    XrSpace sp = (XrSpace)1;
    XMVECTOR head = XMVectorSet(0, 1.2f, 0, 0), look = XMQuaternionIdentity();
    XMVECTOR at = head; // the head gets there in a moment, not at once: a jump would mean that the game's zero point moved
    auto run = [&](int ms) { for (int i = 0; i < ms / 10; ++i) { XMVECTOR d = head - at; float l = XMVectorGetX(XMVector3Length(d)); at = l > 0.02f ? at + d * (0.02f / l) : head; QrUpdate(sp, at, look); usleep(10000); } };
    run(200);
    QrItem& it = g_qr[8];
    Check(it.loaded && it.placed && Find(), "appears in front of the head");
    Check(Dist(it.pos, { it.start.x, 1.2f + it.start.y, it.start.z }) < 1e-4f, "at the place set in the cutout maker");
    head = XMVectorSet(0, 2.6f, 0, 0); run(1500); // the headset starts tracking: the floor was not where it seemed
    Check(Dist(it.pos, { it.start.x, 2.6f + it.start.y, it.start.z }) < 1e-3f, "comes along when tracking starts late");
    head = XMVectorSet(0, 1.2f, 0, 0); run(900); QrToFront(); run(200);
    XMFLOAT3 p0 = it.pos;
    head = XMVectorSet(0.25f, 1.3f, 0.1f, 0); XMFLOAT4 r0 = Find()->rot; run(300);
    Check(Dist(p0, it.pos) < 1e-5f, "head movement doesn't move it");
    Check(fabsf(XMVectorGetX(XMQuaternionDot(XMLoadFloat4(&r0), XMLoadFloat4(&Find()->rot)))) < 0.999f, "its outline follows the head");
    // Drag: 10 cm right, 5 cm forward, turned 30 degrees about the window's middle
    g_hand[0].mode = GRAB_MOVE; g_hand[0].win = int(Find() - g_windows.data());
    XMVECTOR y = XMQuaternionRotationAxis(XMVectorSet(0, 1, 0, 0), XM_PI / 6);
    for (int k = 1; k <= 10; ++k) {
        Window* w = Find(); w->pos.x += 0.01f; w->pos.z -= 0.005f;
        if (k == 10) XMStoreFloat4(&w->rot, XMQuaternionMultiply(XMLoadFloat4(&w->rot), y));
        run(20);
    }
    XMFLOAT3 up; XMStoreFloat3(&up, XMVector3Rotate(XMVectorSet(0, 1, 0, 0), XMLoadFloat4(&it.rot)));
    float yaw = 2 * atan2f(it.rot.y, it.rot.w);
    g_hand[0].mode = GRAB_NONE; g_hand[0].win = -1; run(200);
    Check(Dist(it.pos, { p0.x + 0.10f, p0.y, p0.z - 0.05f }) < 0.02f, "follows the hand");
    Check(fabsf(yaw - XM_PI / 6) < 0.01f && up.y > 0.99999f, "turns with it and stays level");
    XMFLOAT3 p1 = it.pos; XMFLOAT4 q1 = it.rot;
    for (auto& e : g_qr) e = QrItem(); g_windows.clear(); g_qrPlacesRead = false; g_qrNextScan = 0; head = XMVectorSet(0, 1.2f, 0, 0); run(200);
    Check(Dist(it.pos, p1) < 1e-4f && fabsf(it.rot.y - q1.y) < 1e-4f, "remembered after a restart");
    g_windows.clear(); run(150); Check(Find() && Dist(it.pos, p1) < 1e-4f, "loading a preset doesn't lose it");
    QrToFront(); run(100); Check(Dist(it.pos, p0) < 1e-4f, "Ctrl+Alt+H brings it back in front");
    { // two items: each goes its own way
        QrItem& two = g_qr[9]; two.v = it.v; two.loaded = two.placed = two.settled = true; two.stamp = -1; two.pos = { it.pos.x + 0.4f, it.pos.y, it.pos.z }; g_qrNextScan = Now() + 60; run(300);
        XMFLOAT3 a0 = it.pos, b0 = two.pos; int wa = -1, wb = -1; for (int k = 0; k < (int)g_windows.size(); ++k) (g_windows[k].qr == 9 ? wa : g_windows[k].qr == 10 ? wb : wa) = k;
        g_hand[0].mode = GRAB_MOVE; g_hand[0].win = wb; for (int k = 0; k < 10; ++k) { g_windows[wb].pos.z -= 0.01f; run(20); } g_hand[0].mode = GRAB_NONE; g_hand[0].win = -1; run(200);
        Check(Dist(it.pos, a0) < 1e-5f && Dist(two.pos, { b0.x, b0.y, b0.z - 0.1f }) < 0.01f, "moving one item leaves the other alone");
    }
    Check(WriteWindows(g_dir + "/w.cfg") && ReadWindows(g_dir + "/w.cfg", nullptr) && g_windows.empty(), "never saved among normal windows");
    printf(bad ? "FAILED\n" : "hand placing: PASS\n"); return bad != 0;
}
