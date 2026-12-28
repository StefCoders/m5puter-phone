#include "apps.h"
#include "../core/settings.h"
#include "../core/storage.h"
#include "../services/queue.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../core/version.h"
#include "../net/wifi.h"

class SettingsApp : public App {
    enum Id { Wifi, ThemeId, Bright, ScreenOff, PowerOff, Zone, Clock, About, COUNT };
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
            case About: {
                int songs = 0, folders = 0;
                for (auto& e : storage::list("/Music", 300)) { if (e.dir) folders++; else if (Folder::isAudio(e.name)) songs++; }
                std::string body = storage::status().empty() ? "Storage unknown" : storage::status();
                if (storage::available()) body += storage::exists("/Music") ? util::format("\nMusic: %d songs, %d folders", songs, folders) : "\nNo Music folder found.";
                body += util::format("\n%u KB free  \xC2\xB7  on Broken Signal by MarcoRR", (unsigned)(hal::freeHeap() / 1024));
                shell::confirm("m5puter " M5PUTER_VERSION, body, "OK", [] {});
                break;
            }
        }
    }
public:
    const char* title() const override { return "Settings"; }
    Icon icon() const override { return Icon::Settings; }
    const char* help() const override { return "Enter\tChange\n"; }
    void open() override { _list.setCount(COUNT); }
    bool key(const Key& k) override {
        if (_list.key(k, _list.rowsIn(112))) return true;
        if (k.code == K::Enter) { activate(_list.sel); return true; }
        return false;
    }
    void draw(Gfx& g) override {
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
                case About: r.icon = Icon::Info; r.title = "About"; r.right = M5PUTER_VERSION; break;
            }
            return r;
        });
    }
};
App* settingsApp() { static SettingsApp a; return &a; }
