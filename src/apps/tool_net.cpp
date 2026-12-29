#include "tools.h"
#ifdef ESP_PLATFORM
#include "../core/util.h"
#include "../net/http.h"
#include "../net/wifi.h"
#include "../net/jobs.h"
#include <WiFi.h>
#include <vector>
#include <memory>
#include <functional>
#include <atomic>
#include <mutex>
#include "ping/ping_sock.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// One ICMP echo, true if a reply came back within the timeout.
static bool pingOnce(IPAddress ad, int timeoutMs) {
    ip_addr_t target = {};
    target.type = IPADDR_TYPE_V4;
    target.u_addr.ip4.addr = (uint32_t)ad;
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.target_addr = target; cfg.count = 1; cfg.timeout_ms = timeoutMs; cfg.interval_ms = 10;
    struct A { SemaphoreHandle_t done; bool ok; } a{ xSemaphoreCreateBinary(), false };
    if (!a.done) return false;
    esp_ping_callbacks_t cb = {};
    cb.cb_args = &a;
    cb.on_ping_success = [](esp_ping_handle_t, void* p) { ((A*)p)->ok = true; };
    cb.on_ping_end = [](esp_ping_handle_t, void* p) { xSemaphoreGive(((A*)p)->done); };
    esp_ping_handle_t hdl = nullptr;
    if (esp_ping_new_session(&cfg, &cb, &hdl) != ESP_OK || !hdl) { vSemaphoreDelete(a.done); return false; }
    esp_ping_start(hdl);
    xSemaphoreTake(a.done, pdMS_TO_TICKS(timeoutMs + 300));
    esp_ping_delete_session(hdl);
    vSemaphoreDelete(a.done);
    return a.ok;
}

// Network utilities: Wi-Fi/IP info, DNS lookup, HTTP status, ICMP ping and a
// MAC-vendor lookup. Each networked action runs in a background job.
class NetTool : public Tool {
    enum View { Menu, Info, Result, Running, Scanning } _view = Menu;
    List _menu;
    std::string _title, _out;
    uint32_t _ver = 0;
    static const int kItems = 6;

    struct Scan {
        std::mutex mx;
        std::vector<std::string> hosts;
        std::atomic<int> progress{ 0 };
        std::atomic<bool> running{ false }, cancel{ false };
    };
    std::shared_ptr<Scan> _scan;

    static std::string ip(const IPAddress& a) { return std::string(a.toString().c_str()); }

    void scanLan() {
        auto sc = std::make_shared<Scan>();
        sc->running = true;
        _scan = sc;
        _view = Scanning;
        jobs::run([sc] {
            if (!wifi::ensure() || WiFi.status() != WL_CONNECTED) { sc->running = false; return; }
            IPAddress me = WiFi.localIP();
            for (int host = 1; host <= 254 && !sc->cancel; host++) {
                IPAddress tgt(me[0], me[1], me[2], host);
                if (pingOnce(tgt, 120)) {
                    std::lock_guard<std::mutex> l(sc->mx);
                    sc->hosts.push_back(std::string(tgt.toString().c_str()) + (tgt == me ? "  (this device)" : ""));
                }
                sc->progress = host;
            }
            sc->running = false;
        }, [] {});
    }

    void showInfo() {
        _view = Info;
        if (WiFi.status() != WL_CONNECTED) { _out = ""; return; }
    }
    void run(const std::string& title, std::function<std::string()> work) {
        _title = title; _view = Running; _out = ""; _ver++;
        uint32_t my = _ver;
        auto r = std::make_shared<std::string>();
        jobs::run([=] {
            if (!wifi::ensure()) { *r = "Could not connect to Wi-Fi"; return; }
            *r = work();
        }, [=] {
            if (my != _ver) return;
            _out = *r; _view = Result; shell::dirty();
        });
    }
    void dns() {
        shell::Prompt p; p.title = "DNS lookup"; p.hint = "Hostname"; p.maxLen = 80;
        shell::prompt(p, [this](const std::string& v) {
            std::string host = util::trim(v);
            if (host.empty()) return;
            run("DNS  " + host, [host] {
                IPAddress ad;
                if (!WiFi.hostByName(host.c_str(), ad)) return std::string("Not found");
                return host + "\nresolves to\n" + std::string(ad.toString().c_str());
            });
        });
    }
    void httpStatus() {
        shell::Prompt p; p.title = "HTTP status"; p.hint = "URL"; p.value = "https://"; p.maxLen = 120;
        shell::prompt(p, [this](const std::string& v) {
            std::string url = util::trim(v);
            if (url.size() < 8) return;
            run("HTTP  " + url, [url] {
                Http h;
                if (!h.get(url)) return std::string("Request failed: ") + h.error();
                int s = h.status();
                std::string ct = h.header("Content-Type");
                h.drain();
                return util::format("Status %d\n%s%s", s, ct.empty() ? "" : "Type: ", ct.c_str());
            });
        });
    }
    void macVendor() {
        shell::Prompt p; p.title = "MAC vendor"; p.hint = "AA:BB:CC:…"; p.maxLen = 24;
        shell::prompt(p, [this](const std::string& v) {
            std::string mac = util::trim(v);
            if (mac.size() < 6) return;
            run("MAC  " + mac, [mac] {
                Http h;
                std::string body;
                if (!h.get("https://api.macvendors.com/" + mac) || !h.readAll(body, 4096))
                    return std::string("Lookup failed");
                if (h.status() == 404) return std::string("Unknown / not registered");
                return mac + "\n" + body;
            });
        });
    }
    void ping() {
        shell::Prompt p; p.title = "Ping"; p.hint = "Host or IP"; p.maxLen = 80;
        shell::prompt(p, [this](const std::string& v) {
            std::string host = util::trim(v);
            if (host.empty()) return;
            run("Ping  " + host, [host] {
                IPAddress ad;
                if (!WiFi.hostByName(host.c_str(), ad)) return std::string("Could not resolve host");
                ip_addr_t target = {};
                target.type = IPADDR_TYPE_V4;
                target.u_addr.ip4.addr = (uint32_t)ad;
                esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
                cfg.target_addr = target;
                cfg.count = 4;
                cfg.timeout_ms = 1000;
                struct Agg { SemaphoreHandle_t done; } agg;
                agg.done = xSemaphoreCreateBinary();
                esp_ping_callbacks_t cbs = {};
                cbs.cb_args = &agg;
                cbs.on_ping_end = [](esp_ping_handle_t, void* a) { xSemaphoreGive(((Agg*)a)->done); };
                esp_ping_handle_t hdl = nullptr;
                if (esp_ping_new_session(&cfg, &cbs, &hdl) != ESP_OK || !hdl) { vSemaphoreDelete(agg.done); return std::string("Ping unavailable"); }
                esp_ping_start(hdl);
                xSemaphoreTake(agg.done, pdMS_TO_TICKS(8000));
                uint32_t tx = 0, rx = 0, total = 0;
                esp_ping_get_profile(hdl, ESP_PING_PROF_REQUEST, &tx, sizeof tx);
                esp_ping_get_profile(hdl, ESP_PING_PROF_REPLY, &rx, sizeof rx);
                esp_ping_get_profile(hdl, ESP_PING_PROF_DURATION, &total, sizeof total);
                esp_ping_delete_session(hdl);
                vSemaphoreDelete(agg.done);
                int loss = tx ? (int)((tx - rx) * 100 / tx) : 100;
                return util::format("%s\n%u/%u replies\n%d%% loss  \xC2\xB7  %u ms", ip(ad).c_str(), rx, tx, loss, total);
            });
        });
    }
public:
    const char* name() const override { return "Net tools"; }
    Icon icon() const override { return Icon::Antenna; }
    const char* blurb() const override { return "Info, ping, DNS, HTTP"; }
    const char* help() const override { return "Enter\tRun\nDel\tBack\n"; }
    bool animating() const override { return _view == Scanning || _view == Running; }
    void tick() override { if (_view == Scanning || _view == Running) shell::dirty(); }
    void open() override { _view = Menu; _menu.setCount(kItems); }
    bool key(const Key& k) override {
        if (_view == Scanning) {
            if (k.code == K::Back) { if (_scan) _scan->cancel = true; _view = Menu; }
            return true;
        }
        if (_view == Info || _view == Result || _view == Running) {
            if (k.code == K::Back) { _view = Menu; return true; }
            return true;
        }
        if (_menu.key(k, _menu.rowsIn(112))) return true;
        if (k.code == K::Enter) {
            switch (_menu.sel) {
                case 0: showInfo(); break;
                case 1: ping(); break;
                case 2: dns(); break;
                case 3: httpStatus(); break;
                case 4: macVendor(); break;
                case 5: scanLan(); break;
            }
            return true;
        }
        if (k.code == K::Back) return false;
        return true;
    }
    void drawInfo(Gfx& g) {
        if (WiFi.status() != WL_CONNECTED) { ui::empty(g, Icon::WifiOff, "Offline", "Join a Wi-Fi network first."); return; }
        struct KV { const char* k; std::string v; };
        std::vector<KV> rows = {
            { "SSID", std::string(WiFi.SSID().c_str()) },
            { "IP", ip(WiFi.localIP()) },
            { "Gateway", ip(WiFi.gatewayIP()) },
            { "Subnet", ip(WiFi.subnetMask()) },
            { "DNS", ip(WiFi.dnsIP()) },
            { "MAC", std::string(WiFi.macAddress().c_str()) },
            { "Signal", util::format("%d dBm  \xC2\xB7  ch %d", WiFi.RSSI(), WiFi.channel()) },
        };
        int y = shell::TOP + 6;
        for (auto& r : rows) {
            g.text(12, y, r.k, Font::Small, TH.faint);
            g.text(78, y, r.v, Font::Small, TH.text);
            y += 15;
        }
    }
    void draw(Gfx& g) override {
        if (_view == Info) { drawInfo(g); return; }
        if (_view == Running) { ui::empty(g, Icon::Antenna, "Working\xE2\x80\xA6", _title); return; }
        if (_view == Result) {
            g.text(12, shell::TOP + 4, _title, Font::Small, TH.faint);
            int y = shell::TOP + 24;
            size_t a = 0;
            while (a <= _out.size() && y < Gfx::H - 6) {
                size_t b = _out.find('\n', a);
                if (b == std::string::npos) b = _out.size();
                g.text(14, y, _out.substr(a, b - a), Font::Body, TH.text);
                y += 20; a = b + 1;
            }
            g.text(12, Gfx::H - 12, "Del back", Font::Small, TH.faint);
            return;
        }
        if (_view == Scanning) { drawScan(g); return; }
        const char* items[] = { "Network info", "Scan devices", "Ping", "DNS lookup", "HTTP status", "MAC vendor" };
        const Icon ic[] = { Icon::Wifi, Icon::Radar, Icon::RadioTower, Icon::Search, Icon::Antenna, Icon::Hash };
        _menu.rowH = 19;
        _menu.draw(g, shell::TOP + 2, 112, [&](int i) { Row r; r.title = items[i]; r.icon = ic[i]; return r; });
    }
    void drawScan(Gfx& g) {
        auto sc = _scan;
        if (!sc) { _view = Menu; return; }
        int prog = sc->progress.load();
        bool run = sc->running.load();
        g.text(12, shell::TOP + 2, "Devices on the network", Font::Small, TH.faint);
        g.text(Gfx::W - 12, shell::TOP + 2, run ? util::format("%d/254", prog) : "done", Font::Small, run ? TH.accent : TH.good, Align::Right);
        std::vector<std::string> hosts;
        { std::lock_guard<std::mutex> l(sc->mx); hosts = sc->hosts; }
        int y = shell::TOP + 18;
        for (auto& h : hosts) { if (y > Gfx::H - 14) break; g.text(14, y, h, Font::Small, TH.text); y += 13; }
        if (hosts.empty() && !run) g.text(14, y, "No devices answered.", Font::Small, TH.muted);
        g.text(12, Gfx::H - 11, run ? util::format("found %d  \xC2\xB7  Del to stop", (int)hosts.size()) : util::format("%d devices  \xC2\xB7  Del back", (int)hosts.size()), Font::Small, TH.faint);
    }
};
Tool* netTool() { static NetTool t; return &t; }

#else   // sim stub - these utilities need the device's Wi-Fi stack
class NetTool : public Tool {
public:
    const char* name() const override { return "Net tools"; }
    Icon icon() const override { return Icon::Antenna; }
    const char* blurb() const override { return "Info, ping, DNS, HTTP"; }
    bool key(const Key& k) override { return k.code != K::Back; }
    void draw(Gfx& g) override { ui::empty(g, Icon::Antenna, "Net tools", "Runs on the device."); }
};
Tool* netTool() { static NetTool t; return &t; }
#endif
