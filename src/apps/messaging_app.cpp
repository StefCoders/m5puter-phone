#include "apps.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../net/jobs.h"
#include "../services/messaging.h"
#include <memory>

using messaging::Account;
using messaging::Kind;

class MessagingApp : public App {
    List _list;
    bool _conv = false;
    int _acc = -1;
    TextField _field;
    std::vector<messaging::Msg> _msgs;
    int _scroll = 0, _max = 0;
    bool _busyPoll = false, _sending = false;
    uint32_t _polledAt = 0;
    std::string _err;

    static Icon kindIcon(Kind k) {
        switch (k) {
            case Kind::Telegram: return Icon::MessageCircle;
            case Kind::Ntfy:     return Icon::RadioTower;
            default:             return Icon::Hash;
        }
    }
    void refresh() { _list.setCount(messaging::accounts().size() + 1); shell::dirty(); }

    void addFlow() {
        std::vector<std::string> kinds;
        for (int i = 0; i < messaging::kindCount(); i++) kinds.push_back(messaging::kindName(messaging::kindAt(i)));
        shell::choose("Add account", kinds, 0, [this](int ki) {
            if (ki < 0) return;
            Kind kind = messaging::kindAt(ki);
            auto acc = std::make_shared<Account>();
            acc->kind = kind;
            shell::Prompt pn; pn.title = std::string(messaging::kindName(kind)) + " name"; pn.hint = "A short label"; pn.maxLen = 40;
            shell::prompt(pn, [this, acc, kind](const std::string& name) {
                if (util::trim(name).empty()) return;
                acc->name = util::trim(name);
                shell::Prompt pa; pa.title = messaging::primaryLabel(kind); pa.maxLen = 220; pa.secret = true;
                shell::prompt(pa, [this, acc, kind](const std::string& a) {
                    if (util::trim(a).empty()) return;
                    acc->a = util::trim(a);
                    if (!messaging::needsTarget(kind)) { messaging::append(*acc); refresh(); shell::toast(acc->name + " added", Icon::Check); return; }
                    shell::Prompt pb; pb.title = messaging::targetLabel(kind); pb.maxLen = 80;
                    shell::prompt(pb, [this, acc](const std::string& b) {
                        if (util::trim(b).empty()) return;
                        acc->b = util::trim(b);
                        messaging::append(*acc); refresh(); shell::toast(acc->name + " added", Icon::Check);
                    });
                });
            });
        });
    }

    void openConv(int idx) { _conv = true; _acc = idx; _scroll = 0; _field.set(""); _msgs.clear(); _err.clear(); _polledAt = hal::ms();
        if (messaging::canReceive(messaging::accounts()[idx].kind)) pollNow(); }
    void leaveConv() { _conv = false; _acc = -1; _msgs.clear(); }

    void doSend() {
        if (_sending || _acc < 0) return;
        std::string t = util::trim(_field.value);
        if (t.empty()) return;
        Account a = messaging::accounts()[_acc];
        _field.set(""); _scroll = 0; _sending = true;
        messaging::Msg echo; echo.author = "me"; echo.text = t; _msgs.push_back(echo);
        auto err = std::make_shared<std::string>();
        jobs::run([a, t, err] { messaging::send(a, t, *err); },
                  [this, err] { _sending = false; if (!err->empty()) shell::toast(*err, Icon::TriangleAlert); shell::dirty(); });
    }
    void pollNow() {
        if (_busyPoll || _acc < 0) return;
        int idx = _acc;
        _busyPoll = true;
        auto got = std::make_shared<std::vector<messaging::Msg>>();
        auto err = std::make_shared<std::string>();
        jobs::run([idx, got, err] { messaging::poll(idx, *got, *err); },
                  [this, got, err] {
                      _busyPoll = false;
                      for (auto& m : *got) _msgs.push_back(m);
                      if (_msgs.size() > 60) _msgs.erase(_msgs.begin(), _msgs.end() - 60);
                      if (!err->empty() && _msgs.empty()) _err = *err;
                      if (!got->empty()) { _scroll = 0; shell::dirty(); }
                  });
    }

    void drawConv(Gfx& g) {
        const Account& a = messaging::accounts()[_acc];
        bool rx = messaging::canReceive(a.kind);
        const int top = 20, bottom = 107;
        g.clip(0, top, 240, bottom - top);
        int y = bottom + _scroll;
        for (size_t i = _msgs.size(); i-- > 0;) {
            bool mine = _msgs[i].author == "me";
            int lines = 0;
            ui::wrap(g, _msgs[i].text, Font::Body, 218, [&](size_t, size_t) { lines++; });
            bool head = i == 0 || _msgs[i - 1].author != _msgs[i].author;
            int h = lines * 17 + (head ? 17 : 0) + 1;
            y -= h;
            if (y > bottom || y + h < top) continue;
            int ty = y;
            if (head) { g.text(10, ty + 1, mine ? "me" : _msgs[i].author, Font::Bold, mine ? TH.accent2 : TH.accent); ty += 17; }
            ui::wrap(g, _msgs[i].text, Font::Body, 218, [&](size_t s, size_t e) { g.text(10, ty, _msgs[i].text.substr(s, e - s), Font::Body, TH.text); ty += 17; });
        }
        _max = std::max(0, (bottom + _scroll - y) - (bottom - top));
        g.unclip();
        if (_msgs.empty()) {
            std::string s = !_err.empty() ? _err : rx ? "No messages yet. Type below to send." : "Send-only. Type a message and press Enter.";
            int ty = 52;
            ui::wrap(g, s, Font::Body, 210, [&](size_t p, size_t q) { g.text(120, ty, s.substr(p, q - p), Font::Body, TH.muted, Align::Center); ty += 18; });
        }
        _field.draw(g, 5, 109, 230, (rx ? "Message " : "Send to ") + a.name);
    }

public:
    MessagingApp() { _field.maxLen = 1500; }
    const char* title() const override { return "Messaging"; }
    Icon icon() const override { return Icon::Signal; }
    bool wantsText() const override { return _conv; }
    std::string subtitle() const override { return _conv && _acc >= 0 ? messaging::accounts()[_acc].name : ""; }
    const char* help() const override { return "Enter\tOpen / send\nA\tAdd account\nX\tDelete\nFn ; .\tScroll\n"; }
    void open() override { messaging::reload(); refresh(); }
    void close() override { leaveConv(); }
    void tick() override {
        if (_conv && _acc >= 0 && messaging::canReceive(messaging::accounts()[_acc].kind)) {
            uint32_t now = hal::ms();
            if (now - _polledAt > 4000) { _polledAt = now; pollNow(); }
        }
    }
    bool key(const Key& k) override {
        if (_conv) {
            if (k.code == K::Esc) { leaveConv(); return true; }
            if (k.code == K::Back && _field.value.empty() && !k.repeat) { leaveConv(); return true; }
            if (k.code == K::Up) { _scroll = std::min(_max, _scroll + 34); return true; }
            if (k.code == K::Down) { _scroll = std::max(0, _scroll - 34); return true; }
            if (k.code == K::Enter) { doSend(); return true; }
            return _field.key(k);
        }
        if (_list.key(k, _list.rowsIn(108))) return true;
        if (k.is('a')) { addFlow(); return true; }
        if (k.is('x') && _list.sel >= 1) {
            int i = _list.sel - 1;
            std::string nm = messaging::accounts()[i].name;
            shell::confirm("Remove account?", nm, "Remove", [this, i] { messaging::removeAt(i); refresh(); });
            return true;
        }
        if (k.code == K::Enter) {
            if (_list.sel == 0) { shell::open(discordApp()); return true; }
            openConv(_list.sel - 1);
            return true;
        }
        return false;
    }
    void draw(Gfx& g) override {
        if (_conv) { drawConv(g); return; }
        auto& acc = messaging::accounts();
        _list.rowH = 34;
        _list.draw(g, 21, 108, [&](int i) {
            Row r;
            if (i == 0) { r.icon = Icon::MessageCircle; r.iconColor = TH.accent; r.title = "Discord"; r.sub = "server channels (bot)"; return r; }
            auto& a = acc[i - 1];
            r.icon = kindIcon(a.kind);
            r.title = a.name;
            r.sub = messaging::kindTag(a.kind);
            return r;
        });
        if (acc.empty()) g.text(120, 120, "A: add a webhook, Telegram or ntfy", Font::Small, TH.faint, Align::Center);
    }
};
App* messagingApp() { static MessagingApp a; return &a; }
