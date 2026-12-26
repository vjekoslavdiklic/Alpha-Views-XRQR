// Pretend Quest for the shape search: writes a test model, then sends pictures of it on a cluttered desk to QRTracker.
// shape_feed model <file.eqp>            shape_feed send x y z yaw count [new x] [absent]
#define SHAPE_NO_MAIN
#include "shape_sim.cpp"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static int64_t Ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000LL + t.tv_nsec + 7000000000LL; }
int main(int n, char** a) {
    if (!strcmp(a[1], "model")) { auto v = Mouse(); FILE* f = fopen(a[2], "wb"); int id = 9, pts = 24, tri = int(v.size() / 3); float size = .08f, margin = .008f, st[3] = { 0, -.35f, -.55f }; fwrite("AVXREQ1\0", 1, 8, f); fwrite(&id, 4, 1, f); fwrite(&size, 4, 1, f); fwrite(&margin, 4, 1, f); fwrite(&pts, 4, 1, f); fwrite(&tri, 4, 1, f); fwrite(v.data(), 12, v.size(), f); fwrite(st, 4, 3, f); fclose(f); return 0; }
    float pitch = .55f, cp = cosf(pitch), sp = sinf(pitch); M3 W{ { 1,0,0, 0,-cp,sp, 0,-sp,-cp } }; Cam c{ 640, 480, 435, 320, 240 }; V3 pos{ (float)atof(a[2]), (float)atof(a[3]), (float)atof(a[4]) }; float yaw = atof(a[5]); int count = atoi(a[6]);
    bool absent = n > 8; float x2 = n > 7 ? atof(a[7]) : pos.x; V3 T{ -.032f, -.018f, -.066f };
    int s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(47991); to.sin_addr.s_addr = inet_addr("127.0.0.1"); while (connect(s, (sockaddr*)&to, sizeof to)) usleep(200000);
    for (int i = 0; i < count; ++i) {
        rng.seed(3); V3 p = pos; if (i >= count / 2) p.x = x2; V3 d{ p.x-T.x, p.y-T.y, p.z-T.z }, t = W * d, plane = t + V3{ W.m[1], W.m[4], W.m[7] } * -.019f; Scene sc; sc.desk = 1; sc.base = 150; if (!absent) sc.o.push_back({ Mouse(), Turn(W, yaw), t, 35, 0 });
        V3 mid = W * V3{ -T.x, p.y-T.y, -.6f-T.z }; mid = mid + V3{ W.m[1], W.m[4], W.m[7] } * -.019f; float X[4] = { -.05f, -.22f, .25f, .05f }, Z[4] = { -.22f, .02f, -.05f, .16f }; for (int k = 0; k < 4; ++k) { float h = k ? .03f : .025f; sc.o.push_back({ Box(0,0,0, k ? .07f : .4f, h, k ? .09f : .14f), Turn(W, k*.4f), mid + W * V3{ X[k], h/2, Z[k] }, k == 0 ? 40.f : 60.f*k, k == 0 }); }
        rng.seed(i + 1); int64_t cap = Ns(); std::vector<uint8_t> px; Render(sc, c, W, plane, px, 2, 3); cap = Ns(); // the picture is "taken" when it is ready
        char h[76] = "AVIM"; int32_t wh[3] = { 640, 480, 0 }; memcpy(h + 4, wh, 12); memcpy(h + 16, &cap, 8); float th = 3.14159265f + pitch, k[11] = { 435, 435, 320, 240, sinf(th/2), 0, 0, cosf(th/2), T.x, T.y, T.z }; memcpy(h + 32, k, 44); int64_t now = Ns(); memcpy(h + 24, &now, 8);
        if (send(s, h, 76, MSG_NOSIGNAL) < 0 || send(s, px.data(), px.size(), MSG_NOSIGNAL) < 0) break; if (i == 0) { FILE* f = fopen("camera.pgm", "wb"); fprintf(f, "P5 640 480 255\n"); fwrite(px.data(), 1, px.size(), f); fclose(f); } usleep(150000);
    }
    close(s);
}
