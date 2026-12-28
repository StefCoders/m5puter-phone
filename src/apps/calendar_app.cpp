#include "apps.h"
#include "../core/settings.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../services/calendar.h"

class CalendarApp : public App {
    enum View { Agenda, Month, Detail } _view = Agenda, _from = Agenda;
    List _list;
    std::vector<int> _rows;            // agenda: event index, or -1 - day number for a heading
    int64_t _day = 0;                  // selected local day in the month view
    Event _shown;
    int _ver = -1;

    static int64_t today() { int64_t t = hal::epoch(); return t ? dayOf(t) : 0; }
    static int64_t dayOf(int64_t utc) { Civil c = tz::toLocal(utc); return tz::daysFromCivil(c.year, c.month, c.day); }
    static bool on(const Event& e, int64_t day) {
        int64_t a = dayOf(e.start), b = e.end > e.start ? dayOf(e.end - 1) : a;
        return day >= a && day <= b;
    }
    static std::string dayName(int64_t d) {
        int64_t t = today();
        if (d == t) return "Today";
        if (d == t + 1) return "Tomorrow";
        Civil c = tz::civilFromDays(d);
        return util::format("%s %d %s", tz::kDays[c.weekday], c.day, tz::kMonths[c.month - 1]);
    }
    static std::string hm(int64_t utc) { Civil c = tz::toLocal(utc); return util::format("%02d:%02d", c.hour, c.min); }
    void rebuild() {
        _rows.clear();
        auto& ev = calendar::events();
        int64_t t = today(), last = INT64_MIN;
        for (size_t i = 0; i < ev.size(); i++) {
            int64_t endDay = dayOf(ev[i].end > ev[i].start ? ev[i].end - 1 : ev[i].start);
            if (endDay < t) continue;
            int64_t d = std::max(dayOf(ev[i].start), t);
            if (d != last) { _rows.push_back(-1 - (int)d); last = d; }
            _rows.push_back(i);
        }
        _list.setCount(_rows.size());
        if (_list.count && _rows[_list.sel] < 0) _list.select(_list.sel + 1);
    }
    void link() {
        shell::Prompt p;
        p.title = "Calendar link (ICS)"; p.value = settings::get("ics1"); p.hint = "https://\xE2\x80\xA6"; p.maxLen = 500;
        shell::prompt(p, [](const std::string& v) {
            settings::set("ics1", util::trim(v));
            settings::flush();
            if (!v.empty()) withWifi([] { calendar::refresh(false); });
        });
    }
    void drawMonth(Gfx& g) {
        Civil c = tz::civilFromDays(_day);
        int64_t first = tz::daysFromCivil(c.year, c.month, 1);
        int lead = (tz::civilFromDays(first).weekday + 6) % 7, n = tz::daysInMonth(c.year, c.month);
        static const char* wd[7] = {"M", "T", "W", "T", "F", "S", "S"};
        for (int i = 0; i < 7; i++) g.text(15 + i * 19, 20, wd[i], Font::Small, TH.faint, Align::Center);
        uint32_t busy = 0;
        for (auto& e : calendar::events()) {
            int64_t a = std::max(dayOf(e.start), first), b = std::min(e.end > e.start ? dayOf(e.end - 1) : dayOf(e.start), first + n - 1);
            for (int64_t d = a; d <= b; d++) busy |= 1u << (d - first);
        }
        int rows = (lead + n + 6) / 7, rh = rows > 5 ? 16 : 19;
        for (int d = 0; d < n; d++) {
            int x = 15 + (lead + d) % 7 * 19, y = 35 + (lead + d) / 7 * rh;
            bool sel = first + d == _day, now = first + d == today();
            if (sel) g.rrect(x - 9, y - 1, 18, 17, 6, TH.accent);
            g.text(x, y, std::to_string(d + 1), Font::Small, sel ? TH.onAccent : now ? TH.accent : TH.text, Align::Center);
            if (busy >> d & 1) g.rect(x - 1, y + 13, 3, 2, sel ? TH.onAccent : TH.accent2);
        }
        g.rrect(144, 21, 92, 110, 9, TH.surface);
        g.text(152, 24, dayName(_day), Font::Bold, TH.text);
        int y = 44, more = 0;
        for (auto& e : calendar::events()) {
            if (!on(e, _day)) continue;
            if (y > 104) { more++; continue; }
            g.rrect(151, y + 2, 3, 25, 1, ui::dotColor(e.source));
            g.text(159, y, e.allDay ? "All day" : hm(e.start), Font::Small, TH.muted);
            g.textFit(159, y + 13, 73, e.title, Font::Small, TH.text);
            y += 30;
        }
        if (y == 44) g.text(152, 46, "Nothing on", Font::Small, TH.muted);
        if (more) g.text(230, 25, "+" + std::to_string(more), Font::Small, TH.accent, Align::Right);
    }
    void drawDetail(Gfx& g) {
        const Event& e = _shown;
        int y = 21, lines = 0;
        ui::wrap(g, e.title, Font::Bold, 212, [&](size_t a, size_t b) { if (lines++ < 2) { g.text(18, y, e.title.substr(a, b - a), Font::Bold, TH.text); y += 19; } });
        g.rrect(9, 23, 3, y - 25, 1, ui::dotColor(e.source));
        y += 6;
        g.icon(10, y + 1, Icon::Clock, TH.muted);
        int64_t d1 = dayOf(e.start), d2 = e.end > e.start ? dayOf(e.end - 1) : d1;
        std::string when = dayName(d1);
        if (e.allDay) when += d2 > d1 ? " \xE2\x80\x93 " + dayName(d2) : ", all day";
        else when += ", " + hm(e.start) + (e.end > e.start ? " \xE2\x80\x93 " + (d2 > d1 ? dayName(d2) + " " : std::string()) + hm(e.end) : "");
        g.textFit(30, y - 1, 204, when, Font::Body, TH.text);
        if (e.place.empty()) return;
        y += 21;
        g.icon(10, y + 1, Icon::MapPin, TH.muted);
        lines = 0;
        ui::wrap(g, e.place, Font::Body, 200, [&](size_t a, size_t b) { if (lines++ < 2) { g.text(30, y - 1, e.place.substr(a, b - a), Font::Body, TH.muted); y += 18; } });
    }
public:
    const char* title() const override { return "Calendar"; }
    Icon icon() const override { return Icon::CalendarDays; }
    std::string subtitle() const override {
        if (calendar::refreshing()) return "Updating\xE2\x80\xA6";
        if (_view == Month) { Civil c = tz::civilFromDays(_day); return util::format("%s %d", tz::kMonths[c.month - 1], c.year); }
        return "";
    }
    const char* help() const override { return "Enter\tDetails\nM or Tab\tMonth / list\nT\tToday\nU\tUpdate now\nL\tCalendar link\n"; }
    void open() override { _view = Agenda; _day = today(); rebuild(); _list.top = 0; calendar::maybeRefresh(); }
    void tick() override {
        if (_ver != calendar::version()) {
            _ver = calendar::version();
            if (!_day) _day = today();
            rebuild();
            if (!calendar::lastError().empty() && !calendar::events().empty()) shell::toast(calendar::lastError(), Icon::TriangleAlert);
            shell::dirty();
        }
    }
    bool key(const Key& k) override {
        if (_view == Detail) { if (k.code == K::Back || k.code == K::Enter) { _view = _from; return true; } return false; }
        if (k.is('u')) { withWifi([] { calendar::refresh(false); }); return true; }
        if (k.is('l')) { link(); return true; }
        if ((k.is('m') || k.code == K::Tab) && today()) { _view = _view == Month ? Agenda : Month; return true; }
        if (_view == Month) {
            if (k.code == K::Left) { _day--; return true; }
            if (k.code == K::Right) { _day++; return true; }
            if (k.code == K::Up) { _day -= 7; return true; }
            if (k.code == K::Down) { _day += 7; return true; }
            if (k.is('t')) { _day = today(); return true; }
            if (k.code == K::Enter) { for (auto& e : calendar::events()) if (on(e, _day)) { _shown = e; _from = Month; _view = Detail; break; } return true; }
            if (k.code == K::Back) { _view = Agenda; return true; }
            return false;
        }
        if (k.is('t')) { _list.select(0); if (_list.count) _list.select(1); _list.top = 0; return true; }
        if (_list.key(k, _list.rowsIn(112))) {
            // Day headings cannot be selected.
            if (_rows[_list.sel] < 0) {
                if ((k.code == K::Up || k.code == K::Left) && _list.sel > 0) _list.sel--; else _list.sel++;
                if (_list.sel <= 1) _list.top = 0;
            }
            return true;
        }
        if (k.code == K::Enter) {
            if (!_list.count) link();
            else { _shown = calendar::events()[_rows[_list.sel]]; _from = Agenda; _view = Detail; }
            return true;
        }
        return false;
    }
    void draw(Gfx& g) override {
        if (_view == Detail) { drawDetail(g); return; }
        if (_view == Month) { drawMonth(g); return; }
        if (!_list.count) {
            if (!calendar::lastError().empty()) ui::empty(g, Icon::TriangleAlert, "Calendar not updated", calendar::lastError() + ". Press U to try again.");
            else if (!calendar::configured()) ui::empty(g, Icon::CalendarDays, "Add your calendar", "Press Enter to type an ICS link, or put ics1=your link in phone/settings.txt on the card.");
            else ui::empty(g, Icon::CalendarDays, calendar::refreshing() ? "Updating\xE2\x80\xA6" : "Nothing coming up", "Press U to update.");
            return;
        }
        auto& ev = calendar::events();
        int y = 21, v = 5;
        // List::draw keeps the selection visible; headings are drawn in its style.
        _list.draw(g, y, v * 22, [&](int i) {
            Row r;
            if (_rows[i] < 0) return r;
            const Event& e = ev[_rows[i]];
            r.dot = e.source;
            r.title = e.title;
            r.right = e.allDay ? "All day" : hm(e.start);
            return r;
        });
        for (int i = 0; i < v && _list.top + i < _list.count; i++) if (_rows[_list.top + i] < 0) g.text(11, y + i * 22 + 5, dayName(-1 - _rows[_list.top + i]), Font::Bold, TH.accent);
    }
};
App* calendarApp() { static CalendarApp a; return &a; }
