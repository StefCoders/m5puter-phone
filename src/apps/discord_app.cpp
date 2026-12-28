#include "apps.h"
#include "../core/settings.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../services/discord.h"
#include <algorithm>

class DiscordApp : public App {
    List _list;
    bool _chat = false;
    TextField _field;
    int _scroll = 0, _max = 0, _ver = -1;     // pixels above the newest message

    void enterToken() {
        shell::Prompt p;
        p.title = "Discord bot token"; p.hint = "Paste-length: easier via the card"; p.maxLen = 120; p.secret = true;
        shell::prompt(p, [](const std::string& t) {
            if (util::trim(t).empty()) return;
            settings::set("discord_token", util::trim(t));
            settings::flush();
            withWifi([] { discord::loadChannels(); });
        });
    }
    void leaveChat() { _chat = false; discord::closeChannel(); }
    void drawChat(Gfx& g) {
        auto& m = discord::messages();
        const int top = 20, bottom = 107;
        g.clip(0, top, 240, bottom - top);
        int y = bottom + _scroll;
        for (size_t i = m.size(); i-- > 0;) {
            int lines = 0;
            ui::wrap(g, m[i].text, Font::Body, 218, [&](size_t, size_t) { lines++; });
            // Consecutive messages from one person share a heading.
            bool head = i == 0 || m[i - 1].author != m[i].author || m[i].time - m[i - 1].time > 600;
            int h = lines * 17 + (head ? 17 : 0) + 1;
            y -= h;
            if (y > bottom || y + h < top) continue;
            int ty = y;
            if (head) {
                int w = g.textFit(10, ty + 1, 160, m[i].author, Font::Bold, m[i].mine ? TH.accent2 : TH.accent);
                Civil c = tz::toLocal(m[i].time);
                g.text(10 + std::min(w, 160) + 7, ty + 3, util::format("%02d:%02d", c.hour, c.min), Font::Small, TH.faint);
                ty += 17;
            }
            ui::wrap(g, m[i].text, Font::Body, 218, [&](size_t a, size_t b) { g.text(10, ty, m[i].text.substr(a, b - a), Font::Body, TH.text); ty += 17; });
        }
        _max = std::max(0, (bottom + _scroll - y) - (bottom - top));
        g.unclip();
        if (m.empty()) {
            std::string s = !discord::error().empty() ? discord::error() : discord::loading() ? "Loading messages\xE2\x80\xA6" : "No messages yet";
            int ty = 46;
            ui::wrap(g, s, Font::Body, 210, [&](size_t a, size_t b) { g.text(120, ty, s.substr(a, b - a), Font::Body, TH.muted, Align::Center); ty += 18; });
        }
        _field.draw(g, 5, 109, 230, "Message #" + (discord::current() >= 0 ? discord::channels()[discord::current()].name : ""));
    }
public:
    DiscordApp() { _field.maxLen = 1500; }
    const char* title() const override { return "Discord"; }
    Icon icon() const override { return Icon::MessageCircle; }
    bool wantsText() const override { return _chat; }
    std::string subtitle() const override {
        int c = discord::current();
        return _chat && c >= 0 ? "#" + discord::channels()[c].name : "";
    }
    const char* help() const override { return "Enter\tOpen channel\nU\tReload\nK\tBot token\nFn ; .\tScroll chat\n"; }
    void open() override { if (discord::configured() && discord::channels().empty()) withWifi([] { discord::loadChannels(); }); }
    void close() override { _chat = false; discord::disconnect(); }
    void tick() override {
        if (_chat) discord::poll();
        if (_ver != discord::version()) {
            _ver = discord::version();
            _list.setCount(discord::channels().size());
            if (_chat && !discord::error().empty() && !discord::messages().empty()) shell::toast(discord::error(), Icon::TriangleAlert);
            shell::dirty();
        }
    }
    bool key(const Key& k) override {
        if (_chat) {
            if (k.code == K::Esc) { leaveChat(); return true; }
            if (k.code == K::Back && _field.value.empty() && !k.repeat) { leaveChat(); return true; }
            if (k.code == K::Up) { _scroll = std::min(_max, _scroll + 34); return true; }
            if (k.code == K::Down) { _scroll = std::max(0, _scroll - 34); return true; }
            if (k.code == K::Enter) {
                std::string t = util::trim(_field.value);
                if (!t.empty()) { discord::send(t); _field.set(""); _scroll = 0; }
                return true;
            }
            return _field.key(k);
        }
        if (_list.key(k, _list.rowsIn(108))) return true;
        if (k.is('k') || (k.code == K::Enter && !discord::configured())) { enterToken(); return true; }
        if (k.is('u') || (k.code == K::Enter && !_list.count)) { withWifi([] { discord::loadChannels(); }); return true; }
        if (k.code == K::Enter) { _chat = true; _scroll = 0; _field.set(""); discord::openChannel(_list.sel); return true; }
        return false;
    }
    void draw(Gfx& g) override {
        if (_chat) { drawChat(g); return; }
        auto& c = discord::channels();
        if (!discord::configured()) {
            ui::empty(g, Icon::MessageCircle, "Connect a Discord bot", "Put discord_token=\xE2\x80\xA6 in phone/settings.txt on the card, or press Enter to type it.");
            return;
        }
        if (c.empty()) {
            if (discord::loading()) ui::empty(g, Icon::MessageCircle, "Connecting\xE2\x80\xA6", "Fetching your servers and channels.");
            else ui::empty(g, Icon::MessageCircle, discord::error().empty() ? "No channels" : "Could not connect", (discord::error().empty() ? std::string("The bot cannot see any text channels") : discord::error()) + ". Press U to try again.");
            return;
        }
        _list.rowH = 36;
        _list.draw(g, 21, 108, [&](int i) { Row r; r.icon = Icon::Hash; r.title = c[i].name; r.sub = c[i].server; return r; });
    }
};
App* discordApp() { static DiscordApp a; return &a; }
