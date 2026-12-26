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
#pragma pack(push, 4)
struct Tag { int32_t id; uint32_t count; double time; float q[4], dir[3], lens[3], err, pad; };
struct Live { char magic[8]; uint32_t seq0; Tag tag[8]; uint32_t seq1; };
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
static int Stop(const char* s) { printf("\n%s\nPress Enter to close.\n", s); getchar(); return 1; }
int main() {
#ifdef _WIN32
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    const char* la = getenv("LOCALAPPDATA"); std::string dir = std::string(la ? la : ".") + "\\AlphaViewsXR"; CreateDirectoryA(dir.c_str(), nullptr); std::string path = dir + "\\qr_live.bin";
#else
    setvbuf(stdout, nullptr, _IOLBF, 0); std::string dir = getenv("ALPHA_VIEWS_DIR"), path = dir + "/qr_live.bin";
#endif
    printf("Equipment QR Tracker\n\nKeep this window open while you fly. If Windows asks, allow it on private networks.\n");
    FILE* f = fopen(path.c_str(), "r+b"); if (!f) f = fopen(path.c_str(), "w+b");
    if (!f) return Stop("Could not write to the AlphaViewsXR folder.");
    setvbuf(f, nullptr, _IONBF, 0);
    Live L{}; memcpy(L.magic, "AVQRLV1", 8); L.seq0 = L.seq1 = 1; fwrite(&L, sizeof L, 1, f); fflush(f);
    int models = 0; for (int i = 1; i <= 8; ++i) { char n[40]; snprintf(n, sizeof n, "/equipment_%d.eqp", i); if (FILE* e = fopen((dir + n).c_str(), "rb")) { ++models; fclose(e); printf("Model found for code %d.\n", i); } }
    if (!models) printf("No models yet. Save them from the cutout maker into:\n  %s\n", dir.c_str());
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(47991); a.sin_addr.s_addr = INADDR_ANY;
    if (s == INVALID_SOCKET || bind(s, (sockaddr*)&a, sizeof a)) return Stop("Port 47991 is in use. Is QRTracker already open?");
#ifdef _WIN32
    DWORD to = 1000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
#else
    timeval to{ 1, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof to);
#endif
    printf("\nWaiting for the Quest...\n");
    std::deque<std::pair<double, double>> off; // (when, PC clock - Quest clock); the smallest is the one with the least network delay
    double lastPkt = -99, lastReply = -99, lastPrint = 0, seen[9]; for (double& v : seen) v = -99; bool linked = false; long long lastSeq = -1; char b[4096], from[64] = "";
    for (;;) {
        sockaddr_in r{}; socklen rl = sizeof r; int n = (int)recvfrom(s, b, sizeof b - 1, 0, (sockaddr*)&r, &rl); double now = Now();
        if (n > 0) {
            b[n] = 0; char* p = b; if (strncmp(p, "AVQR1 ", 6)) continue; p += 6;
            long long seq = strtoll(p, &p, 10), cap = strtoll(p, &p, 10), sent = strtoll(p, &p, 10);
            double v[7]; for (double& x : v) x = strtod(p, &p); int k = (int)strtol(p, &p, 10);
            if (k < 0 || k > 8 || cap <= 0 || sent < cap || sent - cap > 2000000000LL) continue;
            if (now - lastPkt > 5 || seq < lastSeq) off.clear(); lastSeq = seq; lastPkt = now;
            off.push_back({ now, now - sent * 1e-9 }); while (now - off.front().first > 30) off.pop_front();
            double o = 1e300; for (auto& e : off) if (e.second < o) o = e.second;
            if (now - lastReply > 1) { sendto(s, "AVQR1-PC", 8, 0, (sockaddr*)&r, rl); lastReply = now; inet_ntop(AF_INET, &r.sin_addr, from, sizeof from); }
            double ql = sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3]); if (!(ql > 0.5)) continue;
            Q inv{ -v[0]/ql, -v[1]/ql, -v[2]/ql, v[3]/ql }; // Android gives head -> camera
            for (int i = 0; i < k; ++i) {
                int id = (int)strtol(p, &p, 10); double t[8]; for (double& x : t) x = strtod(p, &p); if (id < 1 || id > 8) break;
                Tag& g = L.tag[id - 1]; Q q = Mul(inv, { t[0], t[1], t[2], t[3] }); double d[3]; Rot(inv, t + 4, d);
                g.id = id; ++g.count; g.time = cap * 1e-9 + o; g.q[0] = (float)q.x; g.q[1] = (float)q.y; g.q[2] = (float)q.z; g.q[3] = (float)q.w;
                for (int j = 0; j < 3; ++j) { g.dir[j] = (float)d[j]; g.lens[j] = (float)v[4 + j]; } g.err = (float)t[7]; seen[id] = now;
            }
            if (k) { ++L.seq0; L.seq1 = L.seq0; fseek(f, 0, SEEK_SET); fwrite(&L, sizeof L, 1, f); fflush(f); }
        }
        bool on = now - lastPkt < 3; if (on != linked) { linked = on; printf(on ? "Quest connected (%s).\n" : "Quest not sending. Is tracking started in the headset app?\n", from); }
        if (on && now - lastPrint > 2) { lastPrint = now; std::string t; for (int i = 1; i <= 8; ++i) if (now - seen[i] < 2) t += " " + std::to_string(i); printf("Codes in view:%s\n", t.empty() ? " none" : t.c_str()); }
    }
}
