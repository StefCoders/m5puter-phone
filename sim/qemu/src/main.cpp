// Runs the real player, queue, shell and apps on an emulated ESP32-S3.
#include <Arduino.h>
#include <LittleFS.h>
#include <M5GFX.h>
#include <M5Unified.h>
#include <deque>
#include <mutex>
#include "../../../src/audio/player.h"
#include "../../../src/core/boot.h"
#include "../../../src/core/shell.h"
#include "../../../src/core/storage.h"
#include "../../../src/hal/hal.h"
#include "../../../src/net/http.h"
#include "../../../src/net/wifi.h"
#include "../../../src/services/queue.h"

FakeM5 M5;
#define F(n) extern const uint8_t n##_s[] asm("_binary_data_" #n "_start"); extern const uint8_t n##_e[] asm("_binary_data_" #n "_end");
F(hev2_aac) F(hev1_aac) F(lc_aac) F(m_mp3) F(f_flac) F(h_m4a) F(s_wav)

static std::deque<Key> keys;
static std::recursive_mutex i2c;
namespace hal {
void begin() {}
uint32_t ms() { return millis(); }
int64_t epoch() { return 1798465215 + millis() / 1000; }
LovyanGFX& screen() { static M5Canvas* c = [] { auto* p = new M5Canvas; p->setColorDepth(1); p->createSprite(240, 135); return p; }(); return *c; }
void brightness(uint8_t) {} void screenSleep(bool) {}
void waitInput(uint32_t t) { if (keys.empty()) delay(t < 20 ? t : 20); }
bool nextKey(Key& k, bool) { if (keys.empty()) return false; k = keys.front(); keys.pop_front(); return true; }
bool keyHeld() { return false; } int batteryPercent() { return 77; } bool usbHost() { return false; }
uint32_t freeHeap() { return ESP.getFreeHeap(); } uint32_t largestBlock() { return ESP.getMaxAllocHeap(); }
void cpuMhz(int) {} void lightSleep(uint32_t) {} void deepSleep() {}
void lockI2c() { i2c.lock(); } void unlockI2c() { i2c.unlock(); }
}
static int wst = 0;
namespace wifi {
void begin() {} void tick() {} State state() { return (State)wst; } bool active() { return false; } std::string ssid() { return "qemu"; }
bool hasSaved() { return true; } std::vector<std::string> saved() { return {"qemu"}; } bool ensure() { wst = 2; return true; }
std::vector<Network> scan() { return {}; } void hold(int, bool) {} void touch() {} void save(const std::string&, const std::string&) {} void forget(const std::string&) {}
}
// A radio station: joins mid-frame, sends song titles, about 8x real time at first, then real time.
static int drops = 0;
class RadioSocket : public Socket {
    std::string head, path; size_t pos = 777; int left = 4096; uint32_t t0; size_t sent = 0; bool up = true;
public:
    bool connect(const std::string&, int, bool) override { t0 = millis(); return true; }
    bool write(const char* d, size_t n) override { std::string r(d, n); path = r.substr(4, r.find(' ', 4) - 4);
        head = path == "/gone" ? "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n" : "ICY 200 OK\r\nicy-metaint:4096\r\nContent-Type: audio/aacp\r\n\r\n"; return true; }
    int read(char* b, int n, int) override {
        if (!head.empty()) { int k = min<int>(n, head.size()); memcpy(b, head.data(), k); head.erase(0, k); return k; }
        if (path == "/drop" && sent > 30000) { drops++; up = false; return -1; }
        while (sent > 16000 + (millis() - t0) * 6) delay(5);
        if (left == 0) { std::string m = "StreamTitle='Artist - Song " + std::to_string(sent / 4096) + "';"; m.resize((m.size() + 15) / 16 * 16); left = 4096; b[0] = m.size() / 16; head = m; return 1; }
        size_t len = hev2_aac_e - hev2_aac_s; int k = min(min(n, left), (int)min<size_t>(len - pos, 700));
        memcpy(b, hev2_aac_s + pos, k); pos = (pos + k) % len; left -= k; sent += k; return k;
    }
    bool connected() override { return up; } void close() override {}
};
std::unique_ptr<Socket> Socket::create() { return std::unique_ptr<Socket>(new RadioSocket); }

static void put(const char* p, const uint8_t* s, const uint8_t* e) { storage::writeAll(p, std::string((const char*)s, e - s)); }
static size_t low = ~0u;
static void run(uint32_t ms) { for (uint32_t t = millis(); millis() - t < ms;) { shell::loop(); low = min(low, (size_t)ESP.getFreeHeap()); } }
static void report(const char* what) {
    auto s = player::status();
    printf("%-12s state=%d pos=%u/%u codec='%s' title='%s' err='%s' rate=%u 440=%.0f 1000=%.0f underruns=%u free=%u low=%u\n", what, s.state, (unsigned)s.positionMs, (unsigned)s.durationMs, s.codec.c_str(),
           s.title.c_str(), s.error.c_str(), (unsigned)M5.Speaker.rate.load(), M5.Speaker.t440, M5.Speaker.t1000, (unsigned)M5.Speaker.underruns.load(), (unsigned)ESP.getFreeHeap(), (unsigned)low);
    low = ~0u; M5.Speaker.underruns = 0;
}
static void key(K c, char ch = 0) { Key k; k.code = c; k.ch = ch; keys.push_back(k); }
void setup() {
    printf("start free=%u\n", (unsigned)ESP.getFreeHeap());
    // The full firmware has 47 KB less heap than this image, and Wi-Fi takes about 48 KB more.
    for (int kb = 47 + 48 - 4; kb > 0; kb -= 7) if (!malloc(min(kb, 7) * 1024)) printf("NO BALLAST\n");
    if (!LittleFS.begin(true, "/flash", 6, "storage")) printf("NO FS\n");
    storage::setRoot("/flash", true);
    put("/Music/1 v2.aac", hev2_aac_s, hev2_aac_e); put("/Music/2 v1.aac", hev1_aac_s, hev1_aac_e); put("/Music/3 lc.aac", lc_aac_s, lc_aac_e);
    put("/Music/4.mp3", m_mp3_s, m_mp3_e); put("/Music/5.flac", f_flac_s, f_flac_e); put("/Music/6.m4a", h_m4a_s, h_m4a_e); put("/Music/7.wav", s_wav_s, s_wav_e);
    shell::splash();
    bootApps();
    run(300); report("booted");
    for (const char* f : {"/Music/1 v2.aac", "/Music/2 v1.aac", "/Music/3 lc.aac", "/Music/4.mp3", "/Music/5.flac", "/Music/6.m4a", "/Music/7.wav"}) { player::playFile(f); run(700); report(f + 7); }
    player::playFile("/Music/6.m4a"); run(400); player::seekBy(2500); run(300); report("seek+2.5s");
    player::pause(true); run(300); report("paused"); player::pause(false); run(300); report("resumed");
    player::playFile("/Music/missing.mp3"); run(200); report("missing");
    // A queue that reaches the end of the folder and wraps round.
    queue::play(Folder::read("/Music"), 4); run(2500); printf("queue at %d of %d\n", queue::index(), queue::folder()->count()); report("queue");
    // Impatient skipping
    for (int i = 0; i < 60; i++) { queue::next(); run(i % 7 * 9); }
    run(600); report("60 skips");
    queue::stop(); run(200); report("stopped"); run(3500); printf("amp off: %d\n", !M5.Speaker.on);
    player::playUrl("http://x/live"); run(5000); report("radio");
    player::playUrl("http://x/drop"); run(16000); printf("drops %d\n", drops); report("radio drop");
    player::playUrl("http://x/gone"); run(500); report("radio 404");
    for (int i = 0; i < 25; i++) { player::playUrl("http://x/live"); run(i % 5 * 60); if (i % 3 == 0) player::playFile("/Music/4.mp3"); run(i % 4 * 30); }
    player::stop(); run(800); report("25 switches");
    // Walk through every app while music plays.
    player::playFile("/Music/1 v2.aac");
    for (char c = '1'; c <= '6'; c++) { key(K::Char, c); run(150); key(K::Down); key(K::Char, 'h'); run(80); key(K::Esc); run(60); key(K::Esc); run(60); }
    report("apps"); player::stop(); run(500); report("end");
    TaskStatus_t t[24]; int n = uxTaskGetSystemState(t, 24, nullptr);
    for (int i = 0; i < n; i++) printf("  task %-10s stack left %u\n", t[i].pcTaskName, (unsigned)t[i].usStackHighWaterMark);
    printf("loop stack left %u\nDONE\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}
void loop() { delay(1000); }
