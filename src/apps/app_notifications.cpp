#include "apps.h"
#include "../services/ancs.h"
#include "../core/util.h"

// Shows iPhone notifications and calls delivered over ANCS. The link runs in
// the background (the shell pumps it), so alerts arrive whatever app is open;
// this screen is where you read and manage them.
namespace {
Icon catIcon(uint8_t c) {
    switch (c) {
        case ancs::IncomingCall: case ancs::MissedCall: case ancs::Voicemail: return Icon::Signal;
        case ancs::Social: return Icon::MessageCircle;
        case ancs::Email: return Icon::MessageCircle;
        case ancs::Schedule: return Icon::CalendarDays;
        case ancs::News: return Icon::Info;
        default: return Icon::Info;
    }
}
}

class Notifications : public App {
    List _list;
    int _seen = -1;
public:
    const char* title() const override { return "Notifications"; }
    Icon icon() const override { return Icon::MessageCircle; }
    const char* help() const override {
        return "Enter\tTurn on / off\nX\tClear all\nP\tForget iPhone pairing\nC\tDismiss call\nEsc\tBack\n";
    }
    bool animating() const override { return ancs::enabled() && ancs::state() < 3; }
    std::string subtitle() const override { return ancs::enabled() ? ancs::status() : ""; }
    void open() override { _seen = -1; }
    void tick() override { if (ancs::version() != _seen) shell::dirty(); }

    bool key(const Key& k) override {
        if (k.is('c') && ancs::callRinging()) { ancs::dismissCall(); return true; }
        if (k.code == K::Enter) {
            bool on = !ancs::enabled();
            ancs::enable(on);
            shell::toast(on ? "Connecting to iPhone\xE2\x80\xA6" : "Notifications off", Icon::Bluetooth);
            return true;
        }
        if (k.is('x')) { ancs::clear(); return true; }
        if (k.is('p')) {
            ancs::forgetPairings();
            shell::toast("Pairing cleared \xE2\x80\x94 pair again on iPhone", Icon::Bluetooth);
            return true;
        }
        auto n = ancs::list();
        if (!n.empty()) return _list.key(k, _list.rowsIn(112));
        return false;
    }

    void drawDiag(Gfx& g, int y) {
        // ancs::debug() is "con.. / svc.. / ns.." - one line per segment so it fits.
        std::string s = ancs::debug();
        size_t a = 0;
        while (a < s.size()) {
            size_t b = s.find(" / ", a);
            std::string seg = s.substr(a, b == std::string::npos ? std::string::npos : b - a);
            g.text(120, y, seg, Font::Small, TH.muted, Align::Center);
            y += 13;
            if (b == std::string::npos) break;
            a = b + 3;
        }
    }
    void draw(Gfx& g) override {
        _seen = ancs::version();
        if (uint8_t st = ancs::crashStage()) {
            ui::empty(g, Icon::TriangleAlert, "Notifications",
                      ("Last crash at BLE step " + std::to_string(st) + " \xC2\xB7 Enter to retry").c_str());
            return;
        }
        if (!ancs::enabled()) {
            ui::empty(g, Icon::MessageCircle, "iPhone notifications",
                      "Enter to turn on, then pair \"m5puter\" in iPhone Bluetooth and allow notifications");
            return;
        }
        auto n = ancs::list();
        if (n.empty()) {
            const char* s = ancs::status();
            g.icon(110, shell::TOP + 6, Icon::Bluetooth, TH.accent, 20);
            g.text(120, shell::TOP + 32, s ? s : "Waiting", Font::Bold, TH.text, Align::Center);
            g.text(120, shell::TOP + 48,
                   ancs::state() >= 3 ? "Connected \xE2\x80\x94 no notifications yet"
                                      : "Pair \"m5puter\" in iPhone Bluetooth",
                   Font::Small, TH.faint, Align::Center);
            drawDiag(g, shell::TOP + 72);
            return;
        }
        _list.setCount(n.size());
        _list.rowH = 32;
        _list.draw(g, 21, 112, [&](int i) {
            Row r;
            const ancs::Note& m = n[i];
            r.icon = catIcon(m.category);
            r.title = !m.title.empty() ? m.title : (!m.app.empty() ? m.app : "Notification");
            if (!m.message.empty()) r.sub = m.message;
            else if (!m.app.empty()) r.sub = m.app;
            if (m.category == ancs::IncomingCall || m.category == ancs::MissedCall) r.strong = true;
            return r;
        });
    }
};
App* notificationsApp() { static Notifications a; return &a; }
