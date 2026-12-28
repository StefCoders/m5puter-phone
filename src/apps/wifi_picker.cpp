#include "apps.h"
#include <memory>
#include "../net/jobs.h"
#include "../net/wifi.h"

static void join(const std::string& ssid, const std::string& pass, std::function<void()> then) {
    shell::busy("Joining " + ssid + "\xE2\x80\xA6");
    wifi::save(ssid, pass);
    auto ok = std::make_shared<bool>(false);
    jobs::run([ok] { *ok = wifi::ensure(); }, [=] {
        shell::closeDialog();
        if (*ok && wifi::ssid() == ssid) { shell::toast("Connected to " + ssid, Icon::Wifi); if (then) then(); }
        else { wifi::forget(ssid); shell::toast("Could not join. Check the password.", Icon::WifiOff); }
    });
}
void pickWifi(std::function<void()> then) {
    shell::busy("Looking for networks\xE2\x80\xA6");
    auto found = std::make_shared<std::vector<wifi::Network>>();
    jobs::run([found] { *found = wifi::scan(); }, [=] {
        shell::closeDialog();
        std::vector<std::string> names;
        for (auto& n : *found) names.push_back(n.ssid);
        names.push_back("Other network\xE2\x80\xA6");
        shell::choose("Choose a Wi-Fi network", names, 0, [=](int i) {
            auto ask = [=](const std::string& ssid) {
                shell::Prompt p;
                p.title = "Password for " + ssid; p.hint = "Password"; p.secret = true; p.maxLen = 63;
                shell::prompt(p, [=](const std::string& pw) { join(ssid, pw, then); });
            };
            if (i < (int)found->size()) {
                if ((*found)[i].locked) ask((*found)[i].ssid);
                else join((*found)[i].ssid, "", then);
                return;
            }
            shell::Prompt p;
            p.title = "Network name"; p.hint = "Name (SSID)"; p.maxLen = 32;
            shell::prompt(p, [=](const std::string& s) { if (!s.empty()) ask(s); });
        });
    });
}
void withWifi(std::function<void()> then) { if (wifi::hasSaved()) then(); else pickWifi(then); }
