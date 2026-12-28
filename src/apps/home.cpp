#include "apps.h"
#include "../audio/player.h"
#include "../core/settings.h"
#include "../core/storage.h"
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
    enum Face { FMin, FBig, FRings, FAnalog, FImage, FACES };
    std::string _img;                 // SD wallpaper bytes for the image face
    int _imgState = -1;
    bool _imgPng = false;
    int face() const { int f = settings::getInt("clock_face", 0); return f < 0 || f >= FACES ? 0 : f; }
    bool faceAnim() const { int f = face(); return f == FRings || f == FAnalog; }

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
    float secSweep(const Civil& c) {        // 0..60, interpolated for a smooth hand/ring
        if (c.sec != _lastSec) { _lastSec = c.sec; _secMs = hal::ms(); }
        float frac = (hal::ms() - _secMs) / 1000.0f; if (frac > 1) frac = 1;
        return c.sec + frac;
    }
    void drawLiveLine(Gfx& g, int64_t t) {
        Icon ic = Icon::None;
        std::string lead, line;
        const Event* e = t ? calendar::nextEvent(t) : nullptr;
        std::string np = nowPlaying();
        if (!np.empty()) { ic = Icon::Music; line = np; }
        else if (e) { ic = Icon::CalendarDays; lead = e->start <= t ? "Now" : hm(e->start); line = e->title; }
        else if (!t) { ic = Icon::Wifi; line = "Connect Wi-Fi to set the clock"; }
        if (ic == Icon::None) return;
        int lw = g.width(line, Font::Body) + (lead.empty() ? 0 : g.width(lead, Font::Bold) + 6) + 24;
        int x = 120 - lw / 2;
        if (x < 8) x = 8;
        g.icon(x, 104, ic, TH.accent);
        x += 21;
        if (!lead.empty()) x += g.text(x, 103, lead, Font::Bold, TH.accent) + 6;
        g.textFit(x, 103, 232 - x, line, Font::Body, TH.text);
    }
    void faceMinimal(Gfx& g, int64_t t, const Civil& c) {
        shell::statusIcons(g);
        if (t) g.text(120, 16, util::format("%s %d %s", tz::kDaysLong[c.weekday], c.day, tz::kMonthsLong[c.month - 1]), Font::Body, TH.muted, Align::Center);
        g.text(120, 44, shell::clockText(), Font::Huge, t ? TH.text : TH.faint, Align::Center);
        drawLiveLine(g, t);
    }
    void faceRings(Gfx& g, int64_t t, const Civil& c) {
        shell::statusIcons(g);
        int cx = 120, cy = 64, r = 48;
        if (t) {
            float sweep = secSweep(c);
            for (int i = 0; i < 60; i++) {
                float a = i / 60.0f * 6.28319f - 1.5708f;
                int x = cx + (int)(cosf(a) * r), y = cy + (int)(sinf(a) * r);
                bool on = i <= sweep;
                g.circle(x, y, i % 5 == 0 ? 2 : 1, on ? TH.accent : TH.faint);
            }
        }
        g.text(cx, cy - 23, shell::clockText(), Font::Huge, t ? TH.text : TH.faint, Align::Center);
    }
    static void hand(Gfx& g, int cx, int cy, float turns, int len, float th, uint32_t col) {
        float a = turns * 6.28319f;
        g.line(cx, cy, cx + (int)(sinf(a) * len), cy - (int)(cosf(a) * len), col, th);
    }
    void faceAnalog(Gfx& g, int64_t t, const Civil& c) {
        shell::statusIcons(g);
        int cx = 120, cy = 66, r = 48;
        g.circle(cx, cy, r + 2, TH.surface);
        for (int i = 0; i < 12; i++) {
            float a = i / 12.0f * 6.28319f;
            g.circle(cx + (int)(sinf(a) * (r - 4)), cy - (int)(cosf(a) * (r - 4)), i % 3 == 0 ? 2 : 1, TH.muted);
        }
        if (t) {
            float s = secSweep(c);
            hand(g, cx, cy, (c.hour % 12 + c.min / 60.0f) / 12.0f, 24, 4, TH.text);
            hand(g, cx, cy, (c.min + s / 60.0f) / 60.0f, 38, 3, TH.text);
            hand(g, cx, cy, s / 60.0f, 42, 1.5f, TH.accent);
            g.circle(cx, cy, 3, TH.accent);
        }
    }
    static void seg(Gfx& g, int x, int y, int w, int h, int d, uint32_t on, uint32_t off, int th) {
        static const uint8_t m[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
        int b = d < 0 || d > 9 ? 0 : m[d];
        auto bar = [&](int bit, int bx, int by, int bw, int bh) { g.rrect(bx, by, bw, bh, th / 2, (b >> bit & 1) ? on : off); };
        int mid = y + h / 2 - th / 2;
        bar(0, x + th, y, w - 2 * th, th);                 // a top
        bar(5, x, y + th, th, h / 2 - th);                 // f upper-left
        bar(1, x + w - th, y + th, th, h / 2 - th);        // b upper-right
        bar(6, x + th, mid, w - 2 * th, th);               // g middle
        bar(4, x, mid, th, h / 2 - th);                    // e lower-left
        bar(2, x + w - th, mid, th, h / 2 - th);           // c lower-right
        bar(3, x + th, y + h - th, w - 2 * th, th);        // d bottom
    }
    void faceBig(Gfx& g, int64_t t, const Civil& c) {
        shell::statusIcons(g);
        int hh = settings::getInt("clock24", 1) ? c.hour : (c.hour % 12 ? c.hour % 12 : 12);
        int digs[4] = {t ? hh / 10 : -1, t ? hh % 10 : -1, t ? c.min / 10 : -1, t ? c.min % 10 : -1};
        int dw = 36, dh = 66, gap = 7, th = 9, colonW = 14;
        int total = 4 * dw + 2 * gap + colonW, x = (240 - total) / 2, y = (135 - dh) / 2 + 2;
        seg(g, x, y, dw, dh, digs[0], TH.text, TH.surface, th); x += dw + gap;
        seg(g, x, y, dw, dh, digs[1], TH.text, TH.surface, th); x += dw;
        g.circle(x + colonW / 2, y + dh / 3, 3, t ? TH.accent : TH.surface);
        g.circle(x + colonW / 2, y + dh * 2 / 3, 3, t ? TH.accent : TH.surface); x += colonW;
        seg(g, x, y, dw, dh, digs[2], TH.text, TH.surface, th); x += dw + gap;
        seg(g, x, y, dw, dh, digs[3], TH.text, TH.surface, th);
    }
    void faceImage(Gfx& g, int64_t t, const Civil& c) {
        g.imageMem((const uint8_t*)_img.data(), _img.size(), _imgPng);
        auto shadow = [&](int x, int y, const std::string& s, Font f) {
            g.text(x + 1, y + 1, s, f, 0x000000, Align::Center);
            g.text(x, y, s, f, 0xFFFFFF, Align::Center);
        };
        if (t) shadow(120, 14, util::format("%s %d %s", tz::kDaysLong[c.weekday], c.day, tz::kMonthsLong[c.month - 1]), Font::Body);
        shadow(120, 44, shell::clockText(), Font::Huge);
        shell::statusIcons(g);
    }
    void drawClock(Gfx& g) {
        int64_t t = hal::epoch();
        Civil c = tz::toLocal(t);
        switch (face()) {
            case FBig: faceBig(g, t, c); return;
            case FRings: faceRings(g, t, c); return;
            case FAnalog: faceAnalog(g, t, c); return;
            case FImage: if (!_img.empty()) { faceImage(g, t, c); return; } break;
            default: break;
        }
        faceMinimal(g, t, c);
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
    bool animating() const override { return _sliding || (_page == Clock && faceAnim()); }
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
    void loadWallpaper() {
        _imgState = 1; _img.clear();
        std::string path = settings::get("clock_image", "/clock.jpg");
        _imgPng = path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0;
        storage::readAll(path, _img, 220000);
    }
    void tick() override {
        if (_page == Clock && face() == FImage && _imgState != 1) loadWallpaper();
        bool change = _sliding || (_page == Clock && faceAnim());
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
