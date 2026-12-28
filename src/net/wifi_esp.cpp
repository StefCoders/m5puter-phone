#ifdef ESP_PLATFORM
#include "esp_sntp.h"
#include "wifi.h"
#include <WiFi.h>
#include <atomic>
#include <mutex>
#include <time.h>
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"

namespace wifi {
static const char* kFile = "/Music/_radio/wifi.cfg";
struct Saved { std::string ssid, pass; };
static std::vector<Saved> nets;
static std::mutex busy, listLock;
static std::atomic<int> st{Off}, holds{0};
static std::atomic<uint32_t> usedAt{0};
static std::string name;

static void write() {
    std::string o;
    for (auto& n : nets) o += "ssid=" + n.ssid + "\npassword=" + n.pass + "\n";
    storage::writeAll(kFile, o);
}
void begin() {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    nets.clear();
    storage::eachLine(kFile, [](const std::string& l) {
        if (util::startsWith(l, "ssid=")) nets.push_back({l.substr(5), ""});
        else if (util::startsWith(l, "password=") && !nets.empty()) nets.back().pass = l.substr(9);
    });
}
State state() { return (State)st.load(); }
bool active() { return st == On || st == Connecting; }
std::string ssid() { std::lock_guard<std::mutex> l(listLock); return st == On ? name : ""; }
bool hasSaved() { std::lock_guard<std::mutex> l(listLock); return !nets.empty(); }
std::vector<std::string> saved() { std::lock_guard<std::mutex> l(listLock); std::vector<std::string> v; for (auto& n : nets) v.push_back(n.ssid); return v; }
const char* authName(uint8_t a) { switch (a) { case WIFI_AUTH_OPEN: return "Open"; case WIFI_AUTH_WEP: return "WEP"; case WIFI_AUTH_WPA_PSK: return "WPA"; case WIFI_AUTH_WPA2_PSK: return "WPA2"; case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/2"; case WIFI_AUTH_WPA3_PSK: return "WPA3"; case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/3"; default: return "Secured"; } }
void touch() { usedAt = hal::ms(); }
void hold(int who, bool on) { if (on) holds |= who; else holds &= ~who; touch(); }
void save(const std::string& s, const std::string& p) {
    std::lock_guard<std::mutex> l(listLock);
    for (size_t i = 0; i < nets.size(); i++) if (nets[i].ssid == s) { nets.erase(nets.begin() + i); break; }
    nets.insert(nets.begin(), {s, p});
    if (nets.size() > 8) nets.pop_back();
    write();
}
void forget(const std::string& s) {
    std::lock_guard<std::mutex> l(listLock);
    for (size_t i = 0; i < nets.size(); i++) if (nets[i].ssid == s) { nets.erase(nets.begin() + i); break; }
    write();
}
static void powerOff() { WiFi.disconnect(true, false); WiFi.mode(WIFI_OFF); }
static bool join(const Saved& n, uint32_t timeout) {
    WiFi.disconnect();
    WiFi.begin(n.ssid.c_str(), n.pass.empty() ? nullptr : n.pass.c_str());
    for (uint32_t t = hal::ms(); hal::ms() - t < timeout;) {
        if (WiFi.status() == WL_CONNECTED) return true;
        delay(50);
    }
    return false;
}
std::vector<Network> scan() {
    std::lock_guard<std::mutex> l(busy);
    touch();
    std::vector<Network> out;
    bool wasOn = st == On;
    if (!wasOn) { st = Connecting; WiFi.mode(WIFI_STA); }
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) {
        std::string s = WiFi.SSID(i).c_str();
        bool have = s.empty();
        for (auto& o : out) have |= o.ssid == s;            // strongest first, so later copies are weaker
        if (!have && out.size() < 24) out.push_back({s, (int)WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN, (int)WiFi.channel(i), (uint8_t)WiFi.encryptionType(i)});
    }
    WiFi.scanDelete();
    if (!wasOn) { powerOff(); st = Off; }
    touch();
    return out;
}
bool ensure() {
    std::lock_guard<std::mutex> l(busy);
    touch();
    if (WiFi.status() == WL_CONNECTED) { st = On; return true; }
    std::vector<Saved> list;
    { std::lock_guard<std::mutex> g(listLock); list = nets; }
    if (list.empty()) { st = Failed; return false; }
    st = Connecting;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(WIFI_PS_MIN_MODEM);                      // the radio naps between beacons
    bool ok = join(list[0], 9000);
    if (!ok) {                                             // look which other known network is here
        int n = WiFi.scanNetworks();
        for (int i = 0; i < n && !ok; i++)
            for (size_t k = 0; k < list.size(); k++)
                if (list[k].ssid == WiFi.SSID(i).c_str()) { ok = join(list[k], 9000); if (ok) list[0] = list[k]; break; }
        WiFi.scanDelete();
    }
    if (!ok) { powerOff(); st = Failed; return false; }
    { std::lock_guard<std::mutex> g(listLock); name = list[0].ssid; }
    st = On;
    // Always get a real NTP fix on first connect: the soft-RTC seeds an
    // approximate time at boot, which must not stop NTP from correcting it.
    static bool ntpDone = false;
    static uint32_t ntpAt = 0;
    if (!ntpDone || hal::ms() - ntpAt > 6 * 3600000u) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        for (int i = 0; i < 80 && sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED; i++) delay(100);
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) { ntpDone = true; ntpAt = hal::ms(); }
    }
    touch();
    return true;
}
void tick() {
    static uint32_t failedAt = 0;
    int s = st;
    if (s == Failed) { if (!failedAt) failedAt = hal::ms() | 1; else if (hal::ms() - failedAt > 8000) { st = Off; failedAt = 0; } return; }
    failedAt = 0;
    if (s != On || holds) return;
    if (hal::ms() - usedAt > 20000 && busy.try_lock()) { powerOff(); st = Off; busy.unlock(); }
}
}
#endif
