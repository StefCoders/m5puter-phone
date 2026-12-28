#include "apps.h"
#include "../audio/player.h"
#include "../core/settings.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../services/calendar.h"
#include "../services/queue.h"

class Home : public App {
    int _sel = 0;
    std::string _line;
    std::string nowPlaying() const {
        auto s = player::status();
        if (s.state != player::Playing && s.state != player::Paused) return "";
        if (!s.title.empty()) return s.artist.empty() ? s.title : s.title + " \xC2\xB7 " + s.artist;
        auto f = queue::folder();
        return s.stream ? "Radio" : f ? queue::displayName(f->fullPath(queue::index())) : "";
    }
public:
    const char* title() const override { return "Home"; }
    Icon icon() const override { return Icon::None; }
    bool ownStatusBar() const override { return true; }
    const char* help() const override { return ", /\tMove\nEnter\tOpen\n1-6\tOpen app\nSpace\tPlay / pause\n"; }
    bool key(const Key& k) override {
        int n = shell::apps().size();
        if (k.code == K::Left || k.code == K::Up) { _sel = (_sel + n - 1) % n; return true; }
        if (k.code == K::Right || k.code == K::Down) { _sel = (_sel + 1) % n; return true; }
        if (k.code == K::Enter) { shell::open(shell::apps()[_sel]); return true; }
        if (k.is(' ')) { queue::toggle(); return true; }
        if (k.code == K::Char && k.ch >= '1' && k.ch < '1' + n) { _sel = k.ch - '1'; shell::open(shell::apps()[_sel]); return true; }
        return false;
    }
    void tick() override { std::string l = nowPlaying(); if (l != _line) { _line = l; shell::dirty(); } }
    void draw(Gfx& g) override {
        int64_t t = hal::epoch();
        Civil c = tz::toLocal(t);
        if (t) g.text(8, 2, util::format("%s %d %s", tz::kDaysLong[c.weekday], c.day, tz::kMonthsLong[c.month - 1]), Font::Small, TH.muted);
        shell::statusIcons(g);

        std::string clock = shell::clockText();
        g.text(8, 24, clock, Font::Huge, t ? TH.text : TH.faint);

        // One line for whatever matters next.
        Icon ic = Icon::None;
        std::string line, lead;
        const Event* e = t ? calendar::nextEvent(t) : nullptr;
        if (!_line.empty()) { ic = Icon::Music; line = _line; }
        else if (e) {
            Civil s = tz::toLocal(e->start);
            ic = Icon::CalendarDays;
            lead = e->start <= t ? "Now" : util::format("%02d:%02d", s.hour, s.min);
            line = e->title;
        } else if (!t) { ic = Icon::Wifi; line = "Connect to Wi-Fi to set the clock"; }
        if (ic != Icon::None) {
            g.icon(9, 70, ic, TH.accent);
            int x = 28;
            if (!lead.empty()) x += g.text(x, 68, lead, Font::Bold, TH.accent) + 6;
            g.textFit(x, 68, 232 - x, line, Font::Body, TH.text);
        }
        auto& a = shell::apps();
        int n = a.size(), gap = 4, w = (Gfx::W - 12 - (n - 1) * gap) / n;
        if (w > 34) w = 34;
        int x0 = (Gfx::W - (n * w + (n - 1) * gap)) / 2;
        for (int i = 0; i < n; i++) {
            int x = x0 + i * (w + gap), y = 88;
            bool on = i == _sel;
            if (on) g.gradient(x, y, w, 30, 9, TH.accent, theme::mix(TH.accent, TH.accent2, 70));
            else g.rrect(x, y, w, 30, 9, TH.surface);
            g.icon(x + (w - 22) / 2, y + 4, a[i]->icon(), on ? TH.onAccent : TH.muted, 22);
            if (on) {
                int tw = g.width(a[i]->title(), Font::Small), cx = x + w / 2;
                if (cx - tw / 2 < 4) cx = 4 + tw / 2;
                if (cx + tw / 2 > 236) cx = 236 - tw / 2;
                g.text(cx, 120, a[i]->title(), Font::Small, TH.text, Align::Center);
            }
        }
    }
};
App* homeScreen() { static Home a; return &a; }
