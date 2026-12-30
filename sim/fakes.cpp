// Fake hardware for the PC build: a scripted keyboard, a clock that only moves
// when told to, a player that pretends, and plain POSIX sockets.
#include "fakes.h"
#include <arpa/inet.h>
#include <deque>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../src/audio/player.h"
#include "../src/audio/source.h"
#include "../src/core/storage.h"
#include "../src/core/util.h"
#include "../src/net/http.h"
#include "../src/net/wifi.h"
#include "../src/services/ble.h"
#include "../src/hal/ir.h"

namespace sim {
static std::deque<Key> keys;
static uint32_t now = 1000;
static int64_t epoch0 = 0;
bool wifiSaved = true;
int wifiState = wifi::Off;
static LGFX_Sprite* fb() { static LGFX_Sprite* s = [] { auto* p = new LGFX_Sprite; p->setColorDepth(16); p->createSprite(240, 135); return p; }(); return s; }
void press(const Key& k) { keys.push_back(k); }
bool pending() { return !keys.empty(); }
void advance(uint32_t ms) { now += ms; }
void setEpoch(int64_t t) { epoch0 = t - now / 1000; }
void savePng(const std::string& path) {
    size_t len = 0;
    void* p = fb()->createPng(&len, 0, 0, 240, 135);
    if (FILE* f = fopen(path.c_str(), "wb")) { fwrite(p, 1, len, f); fclose(f); }
    free(p);
}
}
namespace hal {
void begin() {}
uint32_t ms() { return sim::now; }
int64_t epoch() { return sim::epoch0 ? sim::epoch0 + sim::now / 1000 : 0; }
void setEpoch(int64_t t) { sim::setEpoch(t); }
bool accel(float& x, float& y, float& z) { x = 0.12f; y = -0.06f; z = 0.98f; return true; }
LovyanGFX& screen() { return *sim::fb(); }
void brightness(uint8_t) {}
void screenSleep(bool) {}
void waitInput(uint32_t) { sim::now += 20; }
bool nextKey(Key& k, bool) { if (sim::keys.empty()) return false; k = sim::keys.front(); sim::keys.pop_front(); return true; }
bool keyHeld() { return false; }
int batteryPercent() { return 82; }
bool usbHost() { return false; }
uint32_t freeHeap() { return 180000; }
uint32_t largestBlock() { return 120000; }
void cpuMhz(int) {}
void lightSleep(uint32_t) {}
void deepSleep() {}
void lockI2c() {}
void unlockI2c() {}
}
namespace wifi {
static std::vector<std::string> nets = {"Home Wi-Fi"};
void begin() {}
void tick() {}
State state() { return (State)sim::wifiState; }
bool active() { return sim::wifiState == On; }
bool scanning() { return false; }
std::string ssid() { return sim::wifiState == On ? nets[0] : ""; }
bool hasSaved() { return sim::wifiSaved; }
std::vector<std::string> saved() { return sim::wifiSaved ? nets : std::vector<std::string>(); }
bool ensure() { sim::wifiState = On; return true; }
std::vector<Network> scan() { return {{"Home Wi-Fi", -48, true, 6, 3}, {"BT-Hub6-X2F9", -61, true, 1, 4}, {"VM8829471", -66, true, 11, 5}, {"Cafe Free Wi-Fi", -72, false, 6, 0}, {"eduroam", -77, true, 1, 6}, {"DIRECT-7a-HP", -81, true, 6, 3}, {"SKY9F2A1", -84, true, 11, 3}}; }
const char* authName(uint8_t a) { static const char* n[] = {"Open","WEP","WPA","WPA2","WPA/2","WPA3","WPA2/3"}; return a < 7 ? n[a] : "Secured"; }
void hold(int, bool) {}
void touch() {}
void save(const std::string& s, const std::string&) { nets = {s}; sim::wifiSaved = true; }
void forget(const std::string&) { sim::wifiSaved = false; }
}
namespace player {
static Status st;
static uint32_t last = 0;
static uint32_t gSleepAt = 0;
void sleepIn(int minutes) { gSleepAt = minutes > 0 ? hal::ms() + (uint32_t)minutes * 60000u : 0; }
int sleepLeft() { if (!gSleepAt) return 0; uint32_t now = hal::ms(); return now < gSleepAt ? (int)((gSleepAt - now) / 1000) : 0; }
int cycleSleep() { int m = sleepLeft() / 60; int n = m == 0 ? 15 : m <= 15 ? 30 : m <= 30 ? 45 : m <= 45 ? 60 : m <= 60 ? 90 : 0; sleepIn(n); return n; }
static std::vector<uint8_t> gArt; static bool gArtPng = false;
bool lockArt(const uint8_t*& d, size_t& n, bool& png) { if (gArt.empty()) return false; d = gArt.data(); n = gArt.size(); png = gArtPng; return true; }
void unlockArt() {}
void begin() {}
void tick() {
    uint32_t d = hal::ms() - last; last = hal::ms();
    if (st.state == Playing) { st.positionMs += d; if (st.durationMs && st.positionMs >= st.durationMs) { st.state = Stopped; st.endedCount++; } }
}
void playFile(const std::string& p) {
    uint32_t e = st.endedCount;
    st = Status(); st.endedCount = e; gArt.clear();
    std::string err;
    auto s = FileSource::open(storage::path(p), err);
    if (!s) { st.state = Failed; st.error = err; return; }
    st.state = Playing; st.title = s->title; st.artist = s->artist; st.durationMs = s->durationMs;
    st.codec = s->codec == Codec::Mp3 ? "MP3 44.1 kHz" : s->codec == Codec::Flac ? "FLAC 44.1 kHz" : "HE-AAC v2 44.1 kHz";
    gArt = s->art; gArtPng = s->artPng;
}
void playUrl(const std::string&) { uint32_t e = st.endedCount; st = Status(); st.endedCount = e; gArt.clear(); st.stream = true; st.state = Playing; st.title = "Weightless Part 1"; st.artist = "Marconi Union"; st.codec = "HE-AAC v2 44.1 kHz"; }
void stop() { uint32_t e = st.endedCount; st = Status(); st.endedCount = e; gArt.clear(); }
void pause(bool on) { if (on && st.state == Playing) st.state = Paused; else if (!on && st.state == Paused) st.state = Playing; }
void seekBy(int d) { int64_t p = (int64_t)st.positionMs + d; st.positionMs = p < 0 ? 0 : p; }
void setVolume(int) {}
void beep(int, int) {}
Status status() { return st; }
}
class PosixSocket : public Socket {
    int _fd = -1;
public:
    ~PosixSocket() override { close(); }
    bool connect(const std::string& host, int port, bool tls) override {
        if (tls) return false;
        addrinfo hints = {}, *r = nullptr;
        hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_INET;
        if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &r)) return false;
        _fd = socket(r->ai_family, r->ai_socktype, 0);
        bool ok = ::connect(_fd, r->ai_addr, r->ai_addrlen) == 0;
        freeaddrinfo(r);
        return ok;
    }
    int read(char* b, int n, int t) override { pollfd p = {_fd, POLLIN, 0}; if (poll(&p, 1, t) <= 0) return 0; int r = recv(_fd, b, n, 0); return r > 0 ? r : -1; }
    bool write(const char* d, size_t n) override { return send(_fd, d, n, MSG_NOSIGNAL) == (ssize_t)n; }
    bool connected() override { char c; return _fd >= 0 && recv(_fd, &c, 1, MSG_PEEK | MSG_DONTWAIT) != 0; }
    void close() override { if (_fd >= 0) ::close(_fd); _fd = -1; }
};
std::unique_ptr<Socket> Socket::create() { return std::unique_ptr<Socket>(new PosixSocket); }

namespace ir { void send(const IrCode&) {} void sendSignal(const IrSignal&) {} }
namespace ble {
static std::vector<Device> all = {
    {"Pixel 8", "6b:1f:2a:90:c4:de", -44, 1, "Google"},
    {"Galaxy Buds2", "4c:87:19:ab:00:71", -52, 2, "Samsung"},
    {"Mi Band 7", "e0:9f:2a:14:88:03", -61, 3, "Xiaomi"},
    {"", "7c:64:56:0a:1d:ff", -66, 4, "Apple"},
    {"Tile", "d1:55:a0:3e:9c:22", -74, 5, ""},
    {"", "55:b2:cc:19:7f:40", -88, 0, ""},
};
static std::vector<Device> cur; static uint32_t start = 0; static int ver = 0;
static void upd() { if (start && cur.empty() && hal::ms() - start >= 1200) { cur = all; ver++; } }
void scan(int) { start = hal::ms(); cur.clear(); ver++; }
void release() {}
void stop() {}
bool scanning() { upd(); return start && hal::ms() - start < 1200; }
const std::vector<Device>& devices() { upd(); return cur; }
int version() { upd(); return ver; }
bool supported() { return true; }
std::string error() { return ""; }
}

namespace net {
    int tlsReservedKB() { return 0; }
    void netBusy(bool) {}
    void netReserveBoot() {}
}

#include "../src/services/ancs.h"
namespace ancs {
static bool on = false; static int ver = 0;
static std::vector<Note> demo = {
    {1001, Social, "Messages", "Ana", "On my way, 5 min \xF0\x9F\x9A\x97", 0},
    {1002, Social, "WhatsApp", "RODAB group", "mux test looks good tonight", 0},
    {1003, Email, "Mail", "Ofcom", "Your licence application update", 0},
    {1004, Schedule, "Calendar", "Studio booking", "Tomorrow 14:00", 0},
};
void begin() {}
void enable(bool v) { on = v; ver++; }
bool enabled() { return on; }
void forgetPairings() {}
int  state() { return on ? 3 : 0; }
const char* status() { return on ? "Ready" : "Off"; }
uint8_t crashStage() { return 0; }
std::string debug() { return "con1 dis0 rsn0 enc0 / svc1 chr3 sub2 / ns4 ds4"; }
void tick() {}
std::vector<Note> list() { return on ? demo : std::vector<Note>{}; }
int  version() { return ver; }
void clear() { demo.clear(); ver++; }
bool callRinging() { return false; }
std::string callLabel() { return ""; }
void dismissCall() {}
bool popToast(std::string&, uint8_t&) { return false; }
void suspend() {} void resume() {}
}
