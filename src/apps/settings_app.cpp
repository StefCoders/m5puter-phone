#include "apps.h"
#include "../net/tlsgate.h"
#include "../core/settings.h"
#include "../core/storage.h"
#include "../services/queue.h"
#include "../audio/eq.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../core/version.h"
#include "../net/wifi.h"

class SettingsApp : public App {
    enum Id { Wifi, ThemeId, Bright, ScreenOff, PowerOff, Zone, Clock, FaceId, Eq, HiFi, About, COUNT };
    bool _eq = false;
    int _band = 0;
    List _list;

    template <int N> static void pick(const char* title, const char* key, const char* const (&names)[N], const int (&vals)[N], int def) {
        int cur = settings::getInt(key, def), at = 0;
        std::vector<std::string> v;
        for (int i = 0; i < N; i++) { v.push_back(names[i]); if (vals[i] == cur) at = i; }
        std::string k = key;
        std::vector<int> values(vals, vals + N);
        shell::choose(title, v, at, [k, values](int i) { settings::setInt(k.c_str(), values[i]); shell::applyPowerSettings(); });
    }
    static std::string secs(int s) { return !s ? "Never" : s < 60 ? std::to_string(s) + " s" : std::to_string(s / 60) + " min"; }
    void activate(int id) {
        switch (id) {
            case Wifi:
                if (!wifi::hasSaved()) { pickWifi(nullptr); break; }
                shell::choose("Wi-Fi", {"Add a network", "Forget a network"}, 0, [](int i) {
                    if (i == 0) { pickWifi(nullptr); return; }
                    auto s = wifi::saved();
                    shell::choose("Forget which network?", s, 0, [s](int k) { wifi::forget(s[k]); shell::toast("Forgot " + s[k], Icon::WifiOff); });
                });
                break;
            case ThemeId: {
                std::vector<std::string> v;
                for (int i = 0; i < theme::kCount; i++) v.push_back(theme::kThemes[i].name);
                shell::choose("Theme", v, theme::index(), [](int i) { theme::set(i); settings::setInt("theme", i); });
                break;
            }
            case Bright: settings::setInt("brightness", (settings::getInt("brightness", 3) + 1) % 6); shell::applyPowerSettings(); break;
            case ScreenOff: pick("Turn the screen off after", "screen_off", {"15 seconds", "30 seconds", "45 seconds", "2 minutes", "5 minutes", "Never"}, {15, 30, 45, 120, 300, 0}, 45); break;
            case PowerOff: pick("Switch off when unused for", "power_off", {"15 minutes", "1 hour", "4 hours", "Never"}, {15, 60, 240, 0}, 60); break;
            case Zone: {
                int n, at = 0;
                auto* z = tz::zones(n);
                std::vector<std::string> v;
                for (int i = 0; i < n; i++) { v.push_back(z[i].name); if (settings::get("timezone", "Europe/London") == z[i].name) at = i; }
                shell::choose("Time zone", v, at, [z](int i) { settings::set("timezone", z[i].name); tz::setLocal(z[i].name); });
                break;
            }
            case Clock: settings::setInt("clock24", !settings::getInt("clock24", 1)); break;
            case FaceId: pick("Clock face", "clock_face", {"Minimal", "Big", "Rings", "Analog", "Image (SD)"}, {0, 1, 2, 3, 4}, 0); break;
            case Eq: _eq = true; _band = 0; break;
            case HiFi: settings::setInt("hifi_audio", !settings::getInt("hifi_audio", 0)); break;
            case About: {
                int songs = 0, folders = 0;
                for (auto& e : storage::list("/Music", 300)) { if (e.dir) folders++; else if (Folder::isAudio(e.name)) songs++; }
                std::string body = storage::status().empty() ? "Storage unknown" : storage::status();
                if (storage::available()) body += storage::exists("/Music") ? util::format("\nMusic: %d songs, %d folders", songs, folders) : "\nNo Music folder found.";
                body += util::format("\nRAM: %u KB free \xC2\xB7 %u KB largest", (unsigned)(hal::freeHeap() / 1024), (unsigned)(hal::largestBlock() / 1024));
                if (int rsv = net::tlsReservedKB()) body += util::format(" \xC2\xB7 %d reserved", rsv);
                body += util::format("\nHi-fi AAC: %s  \xC2\xB7  on Broken Signal by MarcoRR", settings::getInt("hifi_audio", 0) ? "on" : "off (AAC-LC)");
                shell::confirm("m5puter " M5PUTER_VERSION, body, "OK", [] {});
                break;
            }
        }
    }
public:
    const char* title() const override { return "Settings"; }
    Icon icon() const override { return Icon::Settings; }
    std::string subtitle() const override { return _eq ? "Equalizer" : ""; }
    const char* help() const override { return _eq ? ", /\tBand\n; .\tLevel\nF\tFlat\n" : "Enter\tChange\n"; }
    void open() override { _list.setCount(COUNT); }
    static void applyEq() { settings::setInt("eq_bass", eq::gain(0)); settings::setInt("eq_mid", eq::gain(1)); settings::setInt("eq_treble", eq::gain(2)); }
    void setBand(int b, int v) {
        int g[3] = {eq::gain(0), eq::gain(1), eq::gain(2)};
        g[b] = v < -8 ? -8 : v > 8 ? 8 : v;
        eq::setGains(g[0], g[1], g[2]);
        applyEq();
    }
    bool key(const Key& k) override {
        if (_eq) {
            if (k.code == K::Left) _band = (_band + 2) % 3;
            else if (k.code == K::Right) _band = (_band + 1) % 3;
            else if (k.code == K::Up) setBand(_band, eq::gain(_band) + 1);
            else if (k.code == K::Down) setBand(_band, eq::gain(_band) - 1);
            else if (k.is('f')) { eq::setGains(0, 0, 0); applyEq(); }
            else if (k.code == K::Back || k.code == K::Esc) { _eq = false; settings::flush(); }
            return true;
        }
        if (_list.key(k, _list.rowsIn(112))) return true;
        if (k.code == K::Enter) { activate(_list.sel); return true; }
        return false;
    }
    void drawEq(Gfx& g) {
        const char* const* nm = eq::bandName;
        for (int b = 0; b < 3; b++) {
            int cx = 50 + b * 70, top = 28, h = 86, mid = top + h / 2;
            bool on = b == _band;
            g.rrect(cx - 16, top, 32, h, 8, TH.surface);
            g.rect(cx - 16, mid, 32, 1, TH.faint);          // 0 dB line
            int v = eq::gain(b), fh = v * (h / 2 - 4) / 8;
            uint32_t c = on ? TH.accent : TH.muted;
            if (fh >= 0) g.rrect(cx - 10, mid - fh, 20, fh + 2, 3, c);
            else g.rrect(cx - 10, mid, 20, -fh + 2, 3, c);
            g.circle(cx, mid - fh + 1, 5, on ? TH.accent2 : TH.text);
            g.text(cx, top + h + 4, nm[b], Font::Small, on ? TH.accent : TH.muted, Align::Center);
            g.text(cx, top - 14, util::format("%+d", v), Font::Bold, on ? TH.text : TH.faint, Align::Center);
        }
        g.text(234, 30, "dB", Font::Small, TH.faint, Align::Right);
    }
    void draw(Gfx& g) override {
        if (_eq) { drawEq(g); return; }
        _list.draw(g, 21, 112, [](int i) {
            Row r;
            switch (i) {
                case Wifi: { r.icon = Icon::Wifi; r.title = "Wi-Fi"; auto s = wifi::ssid(); auto v = wifi::saved(); r.right = !s.empty() ? s : v.empty() ? "Not set up" : v[0]; util::utf8Truncate(r.right, 18); break; }
                case ThemeId: r.icon = Icon::Palette; r.title = "Theme"; r.right = TH.name; break;
                case Bright: r.icon = Icon::Sun; r.title = "Brightness"; r.right = std::to_string(settings::getInt("brightness", 3) + 1) + " of 6"; break;
                case ScreenOff: r.icon = Icon::Moon; r.title = "Screen off"; r.right = secs(settings::getInt("screen_off", 45)); break;
                case PowerOff: r.icon = Icon::Battery; r.title = "Power off"; r.right = secs(settings::getInt("power_off", 60) * 60); break;
                case Zone: r.icon = Icon::MapPin; r.title = "Time zone"; r.right = settings::get("timezone", "Europe/London"); break;
                case Clock: r.icon = Icon::Clock; r.title = "Clock"; r.right = settings::getInt("clock24", 1) ? "24 hour" : "12 hour"; break;
                case FaceId: { static const char* n[] = {"Minimal", "Big", "Rings", "Analog", "Image"}; int f = settings::getInt("clock_face", 0); r.icon = Icon::Sun; r.title = "Clock face"; r.right = n[f < 0 || f > 4 ? 0 : f]; break; }
                case Eq: r.icon = Icon::Signal; r.title = "Equalizer"; r.right = eq::active() ? util::format("%+d %+d %+d", eq::gain(0), eq::gain(1), eq::gain(2)) : "Flat"; break;
                case HiFi: r.icon = Icon::Volume2; r.title = "Hi-fi audio"; r.right = settings::getInt("hifi_audio", 0) ? "HE-AAC (needs RAM)" : "AAC-LC (low memory)"; break;
                case About: r.icon = Icon::Info; r.title = "About"; r.right = M5PUTER_VERSION; break;
            }
            return r;
        });
    }
};
App* settingsApp() { static SettingsApp a; return &a; }
