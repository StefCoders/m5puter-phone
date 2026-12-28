#include "apps.h"
#include "../audio/player.h"
#include "../core/settings.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../services/calendar.h"
#include "../services/queue.h"
#include <math.h>

// A carousel of focused pages, paged with the left/right arrows, with a sliding
// transition and a live clock face.
class Home : public App {
    enum Page { Clock, Playing, Agenda, Apps, PAGES };
    int _page = Clock, _prev = Clock, _dir = 1;
    bool _sliding = false;
    uint32_t _slideAt = 0;
    List _apps;
    uint32_t _sec = ~0u, _secMs = 0;
    int _lastSec = -1;
    std::string _line;

    std::string nowPlaying() const {
        auto s = player::status();
        if (s.state != player::Playing && s.state != player::Paused && s.state != player::Connecting) return "";
        if (!s.title.empty()) return s.artist.empty() ? s.title : s.title + " \xC2\xB7 " + s.artist;
        auto f = queue::folder();
        return s.stream ? "Radio" : f && queue::index() >= 0 ? queue::displayName(f->fullPath(queue::index())) : "Playing";
    }
    static std::string hm(int64_t utc) { Civil c = tz::toLocal(utc); return util::format("%02d:%02d", c.hour, c.min); }

    void dots(Gfx& g) {
        int x = 120 - (PAGES * 6 - 3);
        for (int i = 0; i < PAGES; i++) {
            if (i == _page) g.rrect(x, 129, 9, 3, 1, TH.accent);
            else g.rrect(x + 3, 130, 3, 2, 1, TH.faint);
            x += 12;
        }
    }
    void top(Gfx& g, const char* title) {
        int w = g.text(8, 2, shell::clockText(), Font::Small, TH.muted);
        g.textFit(8 + w + 10, 0, 120, title, Font::Bold, TH.text);
        shell::statusIcons(g);
    }
    void drawClock(Gfx& g) {
        uint32_t now = hal::ms();
        int64_t t = hal::epoch();
        Civil c = tz::toLocal(t);
        shell::statusIcons(g);
        if (t) g.text(120, 12, util::format("%s %d %s", tz::kDaysLong[c.weekday], c.day, tz::kMonthsLong[c.month - 1]), Font::Body, TH.muted, Align::Center);

        // Big time. Centre on a fixed template so the digits never shift.
        std::string time = shell::clockText();
        std::string tmpl = time; for (auto& ch : tmpl) if (ch >= '0' && ch <= '9') ch = '0';
        int tw = g.width(tmpl, Font::Huge);
        g.text(120 - tw / 2, 30, time, Font::Huge, t ? TH.text : TH.faint);

        // A seconds sweep that fills smoothly across each minute.
        if (t) {
            if (c.sec != _lastSec) { _lastSec = c.sec; _secMs = now; }
            float frac = (now - _secMs) / 1000.0f; if (frac > 1) frac = 1;
            float sweep = (c.sec + frac) / 60.0f;
            int bx = 50, bw = 140, by = 84;
            g.rrect(bx, by, bw, 4, 2, TH.surface);
            int fw = (int)(bw * sweep + 0.5f);
            if (fw > 0) g.gradient(bx, by, fw, 4, 2, TH.accent, TH.accent2);
        }

        // One live line: what's playing, else the next event, else a hint.
        Icon ic = Icon::None;
        std::string lead, line;
        const Event* e = t ? calendar::nextEvent(t) : nullptr;
        std::string np = nowPlaying();
        if (!np.empty()) { ic = Icon::Music; line = np; }
        else if (e) { ic = Icon::CalendarDays; lead = e->start <= t ? "Now" : hm(e->start); line = e->title; }
        else if (!t) { ic = Icon::Wifi; line = "Connect Wi-Fi to set the clock"; }
        if (ic != Icon::None) {
            int lw = g.width(line, Font::Body) + (lead.empty() ? 0 : g.width(lead, Font::Bold) + 6) + 24;
            int x = 120 - lw / 2;
            if (x < 8) x = 8;
            g.icon(x, 104, ic, TH.accent);
            x += 21;
            if (!lead.empty()) x += g.text(x, 103, lead, Font::Bold, TH.accent) + 6;
            g.textFit(x, 103, 232 - x, line, Font::Body, TH.text);
        }
    }
    void drawPlaying(Gfx& g) {
        top(g, "Now playing");
        auto s = player::status();
        bool live = s.state == player::Playing || s.state == player::Paused || s.state == player::Connecting;
        if (!live) {
            ui::empty(g, Icon::Music, "Nothing playing", "Open Music or Radio to start something.");
            return;
        }
        std::string name = !s.title.empty() ? s.title : s.stream ? "Radio" : queue::folder() ? queue::displayName(queue::folder()->fullPath(queue::index())) : "";
        uint32_t h = util::hash(name);
        g.gradient(10, 26, 46, 46, 11, theme::mix(TH.accent, TH.accent2, h % 60), theme::mix(TH.accent2, TH.raised, 20 + h / 64 % 40));
        g.icon(23, 39, s.stream ? Icon::Radio : Icon::Music, TH.onAccent, 22);
        g.textFit(66, 26, 166, name, Font::Bold, TH.text);
        g.textFit(66, 44, 166, s.artist.empty() ? (s.stream ? "Live" : "") : s.artist, Font::Body, TH.muted);
        if (!s.codec.empty()) g.text(66, 62, s.codec, Font::Small, TH.faint);
        if (s.durationMs) {
            ui::progress(g, 10, 84, 220, 5, (int)((uint64_t)s.positionMs * 1000 / s.durationMs));
            g.text(10, 91, util::clock(s.positionMs), Font::Small, TH.muted);
            g.text(230, 91, util::clock(s.durationMs), Font::Small, TH.muted, Align::Right);
        } else {
            g.text(120, 86, s.state == player::Connecting ? "Buffering\xE2\x80\xA6" : util::clock(s.positionMs), Font::Small, TH.muted, Align::Center);
        }
        ui::volume(g, 10, 112, 220);
        g.text(120, 119, s.state == player::Paused ? "Enter to play" : "Enter pause  \xC2\xB7  ; / volume", Font::Small, TH.faint, Align::Center);
    }
    void drawAgenda(Gfx& g) {
        top(g, "Up next");
        int64_t t = hal::epoch();
        auto& ev = calendar::events();
        int y = 24, shown = 0;
        for (auto& e : ev) {
            int64_t end = e.end > e.start ? e.end : e.start + 1;
            if (end <= t) continue;
            if (shown >= 3) break;
            Civil c = tz::toLocal(e.start);
            int64_t day = tz::daysFromCivil(c.year, c.month, c.day), today = t ? [&]{ Civil n = tz::toLocal(t); return tz::daysFromCivil(n.year, n.month, n.day); }() : day;
            std::string when = e.allDay ? "All day" : hm(e.start);
            std::string day2 = day == today ? "Today" : day == today + 1 ? "Tomorrow" : util::format("%s %d", tz::kDays[c.weekday], c.day);
            g.rrect(8, y, 224, 30, 8, TH.surface);
            g.rrect(12, y + 5, 3, 20, 1, ui::dotColor(e.source));
            g.textFit(22, y + 3, 150, e.title, Font::Bold, TH.text);
            g.text(228, y + 3, when, Font::Small, TH.accent, Align::Right);
            g.text(22, y + 16, day2 + (e.place.empty() ? "" : "  \xC2\xB7  " + e.place), Font::Small, TH.muted);
            y += 34;
            shown++;
        }
        if (!shown) ui::empty(g, Icon::CalendarDays, t ? "Nothing coming up" : "Clock not set", calendar::configured() ? "Open Calendar to refresh." : "Add a calendar in the Calendar app.");
    }
    void drawApps(Gfx& g) {
        top(g, "Apps");
        auto& a = shell::apps();
        _apps.rowH = 22;
        _apps.draw(g, 20, 96, [&](int i) { Row r; r.icon = a[i]->icon(); r.title = a[i]->title(); return r; });
    }
    void drawPage(Gfx& g, int page) {
        switch (page) {
            case Clock: drawClock(g); break;
            case Playing: drawPlaying(g); break;
            case Agenda: drawAgenda(g); break;
            case Apps: drawApps(g); break;
        }
    }
    void go(int dir) {
        _prev = _page;
        _page = (_page + PAGES + dir) % PAGES;
        _dir = dir;
        _sliding = true;
        _slideAt = hal::ms();
    }

public:
    const char* title() const override { return "Home"; }
    Icon icon() const override { return Icon::None; }
    bool ownStatusBar() const override { return true; }
    bool animating() const override { return _sliding || _page == Clock; }
    const char* help() const override { return ", /\tFlip pages\nEnter\tUse the page\n1-9\tOpen an app\nSpace\tPlay / pause\n"; }
    void open() override { _page = Clock; _sliding = false; _apps.setCount(shell::apps().size()); }
    bool key(const Key& k) override {
        auto& a = shell::apps();
        int n = a.size();
        if (k.code == K::Char && k.ch >= '1' && k.ch < '1' + n) { shell::open(a[k.ch - '1']); return true; }
        if (k.is(' ')) { queue::toggle(); return true; }
        if (k.code == K::Left) { go(-1); return true; }
        if (k.code == K::Right) { go(1); return true; }
        if (_page == Apps) {
            if (_apps.key(k, _apps.rowsIn(96))) return true;
            if (k.code == K::Enter) { shell::open(a[_apps.sel]); return true; }
        } else if (_page == Playing) {
            if (k.code == K::Enter) { queue::toggle(); return true; }
        } else if (_page == Agenda) {
            if (k.code == K::Enter) { shell::open(calendarApp()); return true; }
        } else if (_page == Clock) {
            if (k.code == K::Enter) { go(1); return true; }
        }
        return false;
    }
    void tick() override {
        bool change = _sliding || _page == Clock;
        std::string l = nowPlaying();
        if (l != _line) { _line = l; change = true; }
        if (_page == Playing) { uint32_t s = player::status().positionMs / 1000; if (s != _sec) { _sec = s; change = true; } }
        if (change) shell::dirty();
    }
    void draw(Gfx& g) override {
        int slide = 0;
        if (_sliding) {
            float p = (hal::ms() - _slideAt) / 200.0f;
            if (p >= 1) { _sliding = false; _prev = _page; }
            else { float e = 1 - powf(1 - p, 3); slide = (int)(_dir * Gfx::W * (1 - e)); }
        }
        if (slide != 0) {
            g.translate(slide); drawPage(g, _page);
            g.translate(slide - _dir * Gfx::W); drawPage(g, _prev);
            g.translate(0);
        } else {
            drawPage(g, _page);
        }
        dots(g);
    }
};
App* homeScreen() { static Home a; return &a; }
