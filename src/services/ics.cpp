#include "ics.h"
#include "../core/util.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>

IcsReader::IcsReader(int64_t from, int64_t to, uint8_t src, size_t max) : _from(from), _to(to), _src(src), _max(max) {}

void IcsReader::feed(const char* d, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char c = d[i];
        if (c == '\r') continue;
        if (_eol) {                    // a line starting with a space continues the previous one
            _eol = false;
            if (c == ' ' || c == '\t') continue;
            line();
            _line.clear();
        }
        if (c == '\n') _eol = true;
        else if (_line.size() < 600) _line += c;
    }
}
static std::string unescape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) { char c = s[++i]; o += (c == 'n' || c == 'N') ? ' ' : c; }
        else o += s[i];
    }
    return util::trim(o);
}
void IcsReader::line() {
    // name;params:value, where params may hold quoted colons
    size_t i = 0;
    bool q = false;
    for (; i < _line.size(); i++) { if (_line[i] == '"') q = !q; else if (_line[i] == ':' && !q) break; }
    if (i >= _line.size()) return;
    std::string head = _line.substr(0, i), value = _line.substr(i + 1);
    size_t semi = head.find(';');
    std::string name = head.substr(0, semi), params = semi == std::string::npos ? "" : head.substr(semi + 1);
    for (auto& c : name) c = toupper((uint8_t)c);
    property(name, params, value);
}
static int num(const std::string& s, size_t at, int n) {
    int v = 0;
    for (int i = 0; i < n; i++) { char c = at + i < s.size() ? s[at + i] : '0'; v = v * 10 + (c >= '0' && c <= '9' ? c - '0' : 0); }
    return v;
}
static const char* zoneOf(const std::string& params) {
    size_t p = params.find("TZID=");
    if (p == std::string::npos) return nullptr;
    std::string z = params.substr(p + 5);
    if (!z.empty() && z[0] == '"') z = z.substr(1, z.find('"', 1) - 1);
    else z = z.substr(0, z.find(';'));
    if (const char* t = tz::posixFor(z)) return t;
    // Some producers prefix the name: /freeassociation.sourceforge.net/Europe/London
    for (size_t s = z.find('/'); s != std::string::npos; s = z.find('/', s + 1)) if (const char* t = tz::posixFor(z.substr(s + 1))) return t;
    return nullptr;
}
IcsReader::When IcsReader::parseWhen(const std::string& params, const std::string& v) const {
    When w;
    if (v.size() < 8) return w;
    w.c.year = num(v, 0, 4); w.c.month = num(v, 4, 2); w.c.day = num(v, 6, 2);
    if (w.c.month < 1 || w.c.month > 12 || w.c.day < 1 || w.c.day > 31) return w;
    w.ok = true;
    if (v.size() < 15) { w.date = true; w.utc = tz::toUtc(tz::local(), w.c); return w; }
    w.c.hour = num(v, 9, 2); w.c.min = num(v, 11, 2); w.c.sec = num(v, 13, 2);
    const char* z = zoneOf(params);
    if (v.back() == 'Z') w.utc = tz::secondsOf(w.c);
    else w.utc = tz::toUtc(z ? z : !_calZone.empty() && tz::posixFor(_calZone) ? tz::posixFor(_calZone) : tz::local(), w.c);
    return w;
}
static int64_t duration(const std::string& s) {
    int64_t t = 0;
    int n = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') { n = n * 10 + c - '0'; continue; }
        t += (int64_t)n * (c == 'W' ? 604800 : c == 'D' ? 86400 : c == 'H' ? 3600 : c == 'M' ? 60 : c == 'S' ? 1 : 0);
        n = 0;
    }
    return t;
}
void IcsReader::property(const std::string& n, const std::string& params, const std::string& v) {
    if (n == "BEGIN") {
        if (v == "VCALENDAR") _cal = true;
        else if (v == "VEVENT") {
            _in = true; _skip = 0;
            _start = When(); _end = When(); _dur = -1; _cancelled = _hasRec = false; _zone = nullptr;
            _title.clear(); _place.clear(); _rrule.clear(); _uid.clear(); _ex.clear(); _rdates.clear();
        } else if (_in) _skip++;
        return;
    }
    if (n == "END") {
        if (v == "VEVENT") { if (_in) endEvent(); _in = false; }
        else if (_in && _skip) _skip--;
        return;
    }
    if (n == "X-WR-TIMEZONE" && !_in) { _calZone = v; return; }
    if (!_in || _skip) return;
    if (n == "DTSTART") {
        _start = parseWhen(params, v);
        _zone = v.back() == 'Z' ? "UTC0" : zoneOf(params);
        if (!_zone) _zone = !_calZone.empty() && tz::posixFor(_calZone) ? tz::posixFor(_calZone) : tz::local();
    }
    else if (n == "DTEND") _end = parseWhen(params, v);
    else if (n == "DURATION") _dur = duration(v);
    else if (n == "SUMMARY") { _title = unescape(v); util::utf8Truncate(_title, 90); }
    else if (n == "LOCATION") { _place = unescape(v); util::utf8Truncate(_place, 90); }
    else if (n == "STATUS") _cancelled = v == "CANCELLED";
    else if (n == "RRULE") _rrule = v;
    else if (n == "UID") _uid = v;
    else if (n == "RECURRENCE-ID") { When w = parseWhen(params, v); _hasRec = w.ok; _recId = w.utc; }
    else if (n == "EXDATE" || n == "RDATE") {
        for (size_t a = 0; a < v.size();) {
            size_t b = v.find(',', a);
            if (b == std::string::npos) b = v.size();
            When w = parseWhen(params, v.substr(a, b - a));
            if (w.ok) (n == "EXDATE" ? _ex : _rdates).push_back(w.utc);
            a = b + 1;
        }
    }
}
void IcsReader::add(int64_t start, uint32_t uid) {
    if (start >= _to || start + std::max<int64_t>(_dur, 1) <= _from) return;
    for (int64_t x : _ex) if (x == start) return;
    Item it;
    it.uid = uid;
    it.overridden = _hasRec;
    it.e.start = start; it.e.end = start + _dur; it.e.allDay = _start.date; it.e.source = _src;
    it.e.title = _title.empty() ? "(No title)" : _title; it.e.place = _place;
    if (_items.size() >= _max) {       // keep the soonest events
        auto last = std::max_element(_items.begin(), _items.end(), [](const Item& a, const Item& b) { return a.e.start < b.e.start; });
        if (last->e.start <= start) return;
        *last = std::move(it);
        return;
    }
    _items.push_back(std::move(it));
}
static std::string part(const std::string& rule, const char* key) {
    std::string k = std::string(key) + "=";
    size_t p = 0;
    while (p < rule.size()) {
        size_t e = rule.find(';', p);
        if (e == std::string::npos) e = rule.size();
        if (rule.compare(p, k.size(), k) == 0) return rule.substr(p + k.size(), e - p - k.size());
        p = e + 1;
    }
    return "";
}
static std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> o;
    for (size_t a = 0; a < s.size();) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); o.push_back(s.substr(a, b - a)); a = b + 1; }
    return o;
}
void IcsReader::endEvent() {
    if (!_start.ok) return;
    uint32_t uid = util::hash(_uid);
    if (_hasRec) _overrides.push_back({uid, _recId});
    if (_cancelled) return;
    if (_dur < 0) _dur = _end.ok ? std::max<int64_t>(0, _end.utc - _start.utc) : _start.date ? 86400 : 0;
    if (_rrule.empty() || _hasRec) {
        add(_start.utc, uid);
        for (int64_t r : _rdates) add(r, uid);
        return;
    }

    const std::string freq = part(_rrule, "FREQ");
    const int interval = std::max(1, atoi(part(_rrule, "INTERVAL").c_str()));
    int left = atoi(part(_rrule, "COUNT").c_str());
    const bool counted = left > 0;
    int64_t until = INT64_MAX;
    std::string u = part(_rrule, "UNTIL");
    if (!u.empty()) { When w = parseWhen("", u); until = w.date ? w.utc + 86399 : w.utc; }
    std::vector<int> months, mdays;
    struct Wd { int n, d; };
    std::vector<Wd> wdays;
    for (auto& s : split(part(_rrule, "BYMONTH"))) months.push_back(atoi(s.c_str()));
    for (auto& s : split(part(_rrule, "BYMONTHDAY"))) mdays.push_back(atoi(s.c_str()));
    for (auto& s : split(part(_rrule, "BYDAY"))) {
        static const char* kD[7] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
        if (s.size() < 2) continue;
        for (int d = 0; d < 7; d++) if (s.compare(s.size() - 2, 2, kD[d]) == 0) wdays.push_back({atoi(s.c_str()), d});
    }
    std::vector<int> setpos;
    for (auto& s : split(part(_rrule, "BYSETPOS"))) setpos.push_back(atoi(s.c_str()));
    std::string ws = part(_rrule, "WKST");
    const int wkst = ws == "SU" ? 0 : 1;

    const Civil s0 = _start.c;
    const int64_t day0 = tz::daysFromCivil(s0.year, s0.month, s0.day);
    const char* zone = _start.date ? tz::local() : _zone;
    // Without COUNT, whole periods before the window can be skipped.
    const int64_t fromDay = (_from - _dur) / 86400 - 2;
    auto at = [&](int64_t day) { Civil c = tz::civilFromDays(day); c.hour = s0.hour; c.min = s0.min; c.sec = s0.sec; return tz::toUtc(zone, c); };
    bool done = false;
    auto emit = [&](std::vector<int64_t>& days) {
        std::sort(days.begin(), days.end());
        days.erase(std::unique(days.begin(), days.end()), days.end());
        if (!setpos.empty()) {
            std::vector<int64_t> pick;
            for (int p : setpos) { int i = p > 0 ? p - 1 : (int)days.size() + p; if (i >= 0 && i < (int)days.size()) pick.push_back(days[i]); }
            std::sort(pick.begin(), pick.end());
            days = pick;
        }
        for (int64_t d : days) {
            if (d < day0) continue;
            int64_t t = at(d);
            if (t > until || t >= _to || (counted && left-- <= 0)) { done = true; return; }
            add(t, uid);
        }
    };
    auto monthOk = [&](int m) { return months.empty() || std::find(months.begin(), months.end(), m) != months.end(); };
    auto monthDays = [&](int y, int m, std::vector<int64_t>& out) {
        int64_t first = tz::daysFromCivil(y, m, 1);
        int n = tz::daysInMonth(y, m), wd1 = tz::civilFromDays(first).weekday;
        if (!mdays.empty()) {
            for (int md : mdays) {
                int d = md > 0 ? md : n + 1 + md;
                if (d < 1 || d > n) continue;
                if (!wdays.empty()) {
                    int wd = (wd1 + d - 1) % 7; bool ok = false;
                    for (auto& w : wdays) ok |= w.d == wd;
                    if (!ok) continue;
                }
                out.push_back(first + d - 1);
            }
        } else if (!wdays.empty()) {
            for (auto& w : wdays) {
                int f = 1 + (w.d - wd1 + 7) % 7;
                if (w.n > 0) { int d = f + (w.n - 1) * 7; if (d <= n) out.push_back(first + d - 1); }
                else if (w.n < 0) { int l = f + (n - f) / 7 * 7 + (w.n + 1) * 7; if (l >= 1) out.push_back(first + l - 1); }
                else for (int d = f; d <= n; d += 7) out.push_back(first + d - 1);
            }
        } else if (s0.day <= n) out.push_back(first + s0.day - 1);
    };

    std::vector<int64_t> days;
    if (freq == "DAILY") {
        int64_t k = 0;
        if (!counted && fromDay > day0) k = (fromDay - day0) / interval;
        for (int guard = 0; !done && guard < 20000; k++, guard++) {
            int64_t d = day0 + k * interval;
            Civil c = tz::civilFromDays(d);
            days.clear();
            bool ok = monthOk(c.month);
            if (ok && !wdays.empty()) { ok = false; for (auto& w : wdays) ok |= w.d == c.weekday; }
            if (ok) days.push_back(d);
            else if (d * 86400 > _to) break;
            emit(days);
        }
    } else if (freq == "WEEKLY") {
        int wd = tz::civilFromDays(day0).weekday;
        int64_t week0 = day0 - (wd - wkst + 7) % 7, k = 0;
        if (wdays.empty()) wdays.push_back({0, wd});
        if (!counted && fromDay > week0) k = (fromDay - week0) / (7 * interval);
        for (int guard = 0; !done && guard < 5000; k++, guard++) {
            int64_t w0 = week0 + k * 7 * interval;
            if (w0 * 86400 > _to + 86400) break;
            days.clear();
            for (auto& w : wdays) { int64_t d = w0 + (w.d - wkst + 7) % 7; if (monthOk(tz::civilFromDays(d).month)) days.push_back(d); }
            emit(days);
        }
    } else if (freq == "MONTHLY") {
        for (int k = 0; !done && k < 3000; k++) {
            int m = s0.year * 12 + s0.month - 1 + k * interval;
            if (tz::daysFromCivil(m / 12, m % 12 + 1, 1) * 86400 > _to + 86400) break;
            if (!monthOk(m % 12 + 1)) continue;
            days.clear();
            monthDays(m / 12, m % 12 + 1, days);
            emit(days);
        }
    } else if (freq == "YEARLY") {
        for (int k = 0; !done && k < 400; k++) {
            int y = s0.year + k * interval;
            if (tz::daysFromCivil(y, 1, 1) * 86400 > _to + 86400) break;
            days.clear();
            if (months.empty()) monthDays(y, s0.month, days);
            else for (int m : months) if (m >= 1 && m <= 12) monthDays(y, m, days);
            emit(days);
        }
    } else add(_start.utc, uid);
    for (int64_t r : _rdates) add(r, uid);
}
std::vector<Event> IcsReader::finish() {
    if (!_line.empty()) { line(); _line.clear(); }
    std::vector<Event> out;
    for (auto& it : _items) {
        // An edited occurrence replaces the one its series would have produced.
        bool gone = false;
        if (!it.overridden) for (auto& o : _overrides) gone |= o.first == it.uid && o.second == it.e.start;
        if (!gone) out.push_back(std::move(it.e));
    }
    _items.clear();
    std::sort(out.begin(), out.end(), [](const Event& a, const Event& b) { return a.start != b.start ? a.start < b.start : a.allDay > b.allDay; });
    return out;
}
