#include "apps.h"
#include "../core/settings.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../net/http.h"
#include "../net/wifi.h"
#include "../net/jobs.h"
#include <ArduinoJson.h>
#include <vector>
#include <memory>
#include <math.h>
#include <ctype.h>

// Weather from Open-Meteo (no API key), across three pages: Now, a 7-day
// Forecast, and today's Details. The place is geocoded once and its coords
// cached, so a refresh is a single request. Left/Right flip pages.
namespace {
struct Day { int code = 0; float hi = 0, lo = 0, uv = 0, windMax = 0, rain = 0; int pop = 0; std::string sr, ss; };
struct Result {
    bool ok = false, geocoded = false;
    std::string err, lat, lon, name;
    float temp = 0, feels = 0, wind = 0, gust = 0, press = 0, precip = 0;
    int code = 0, humid = 0, windDir = 0, isDay = 1;
    std::vector<Day> days;
};
const char* condText(int c) {
    switch (c) {
        case 0: return "Clear sky";
        case 1: return "Mainly clear";
        case 2: return "Partly cloudy";
        case 3: return "Overcast";
        case 45: case 48: return "Fog";
        case 51: case 53: case 55: return "Drizzle";
        case 56: case 57: return "Freezing drizzle";
        case 61: case 63: case 65: return "Rain";
        case 66: case 67: return "Freezing rain";
        case 71: case 73: case 75: return "Snow";
        case 77: return "Snow grains";
        case 80: case 81: case 82: return "Rain showers";
        case 85: case 86: return "Snow showers";
        case 95: return "Thunderstorm";
        case 96: case 99: return "Thunder + hail";
        default: return "\xE2\x80\x94";
    }
}
int cat(int c) {
    if (c <= 1) return 0;
    if (c == 2 || c == 3) return 1;
    if (c >= 45 && c <= 48) return 5;
    if (c == 95 || c == 96 || c == 99) return 4;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 3;
    if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return 2;
    return 1;
}
std::string enc(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}
const char* wday(int i) { static const char* d[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" }; return d[((i % 7) + 7) % 7]; }
const char* compass(int deg) { static const char* d[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" }; return d[(((deg + 22) % 360) / 45) % 8]; }
std::string hhmm(const char* iso) { std::string s = iso ? iso : ""; return s.size() >= 16 ? s.substr(11, 5) : ""; }
}

class Weather : public App {
    enum St { Loading, Ready, Error } _st = Loading;
    std::string _place = "London", _err;
    float _temp = 0, _feels = 0, _wind = 0, _gust = 0, _press = 0, _precip = 0;
    int _code = 0, _humid = 0, _windDir = 0; bool _isDay = true;
    std::vector<Day> _days;
    int _page = 0;
    uint32_t _ver = 0, _at = 0;

    void fetch() {
        _st = Loading; _ver++; shell::dirty();
        uint32_t my = _ver;
        std::string place = _place;
        std::string lat = settings::get("weather_lat"), lon = settings::get("weather_lon"), cached = settings::get("weather_geocoded");
        auto r = std::make_shared<Result>();
        jobs::run([=] {
            if (!wifi::ensure()) { r->err = "Could not connect to Wi-Fi"; return; }
            Http h;
            std::string la = lat, lo = lon, body;
            if (la.empty() || lo.empty() || cached != place) {
                std::string gu = "https://geocoding-api.open-meteo.com/v1/search?count=1&language=en&name=" + enc(place);
                if (!h.get(gu) || !h.readAll(body, 16384)) { r->err = "Location lookup failed"; return; }
                JsonDocument d;
                if (deserializeJson(d, body) || !d["results"].is<JsonArray>() || d["results"].size() == 0) { r->err = "Place not found"; return; }
                auto g0 = d["results"][0];
                la = util::format("%.4f", (double)(g0["latitude"] | 0.0));
                lo = util::format("%.4f", (double)(g0["longitude"] | 0.0));
                r->name = (const char*)(g0["name"] | place.c_str());
                r->lat = la; r->lon = lo; r->geocoded = true;
                h.close();
            }
            std::string fu = "https://api.open-meteo.com/v1/forecast?latitude=" + la + "&longitude=" + lo +
                "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m,wind_gusts_10m,wind_direction_10m,relative_humidity_2m,pressure_msl,precipitation,is_day"
                "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum,uv_index_max,wind_speed_10m_max,sunrise,sunset"
                "&timezone=auto&forecast_days=7";
            if (!h.get(fu) || !h.readAll(body, 49152)) { r->err = "Weather fetch failed"; return; }
            JsonDocument d;
            if (deserializeJson(d, body)) { r->err = "Could not read the forecast"; return; }
            auto cur = d["current"];
            r->temp = cur["temperature_2m"] | 0.0f;
            r->feels = cur["apparent_temperature"] | r->temp;
            r->code = cur["weather_code"] | 0;
            r->wind = cur["wind_speed_10m"] | 0.0f;
            r->gust = cur["wind_gusts_10m"] | 0.0f;
            r->windDir = cur["wind_direction_10m"] | 0;
            r->humid = cur["relative_humidity_2m"] | 0;
            r->press = cur["pressure_msl"] | 0.0f;
            r->precip = cur["precipitation"] | 0.0f;
            r->isDay = cur["is_day"] | 1;
            auto D = d["daily"];
            auto code = D["weather_code"].as<JsonArray>();
            auto hi = D["temperature_2m_max"].as<JsonArray>();
            auto lo2 = D["temperature_2m_min"].as<JsonArray>();
            auto pop = D["precipitation_probability_max"].as<JsonArray>();
            auto rain = D["precipitation_sum"].as<JsonArray>();
            auto uv = D["uv_index_max"].as<JsonArray>();
            auto wm = D["wind_speed_10m_max"].as<JsonArray>();
            auto sr = D["sunrise"].as<JsonArray>();
            auto ss = D["sunset"].as<JsonArray>();
            for (size_t i = 0; i < code.size() && i < 7; i++) {
                Day dd;
                dd.code = code[i] | 0; dd.hi = hi[i] | 0.0f; dd.lo = lo2[i] | 0.0f;
                dd.pop = pop[i] | 0; dd.rain = rain[i] | 0.0f; dd.uv = uv[i] | 0.0f; dd.windMax = wm[i] | 0.0f;
                dd.sr = hhmm(sr[i] | ""); dd.ss = hhmm(ss[i] | "");
                r->days.push_back(dd);
            }
            r->ok = true;
        }, [=] {
            if (my != _ver) return;
            if (r->geocoded) {
                settings::set("weather_lat", r->lat); settings::set("weather_lon", r->lon); settings::set("weather_geocoded", place);
                if (!r->name.empty()) { _place = r->name; settings::set("weather_place", _place); }
            }
            if (!r->ok) { _st = Error; _err = r->err; }
            else {
                _temp = r->temp; _feels = r->feels; _code = r->code; _wind = r->wind; _gust = r->gust;
                _windDir = r->windDir; _humid = r->humid; _press = r->press; _precip = r->precip; _isDay = r->isDay;
                _days = r->days; _st = Ready; _at = hal::ms();
            }
            shell::dirty();
        });
    }

    void glyph(Gfx& g, int cx, int cy, int c) {
        uint32_t sun = 0xFFC740, cloud = TH.muted, rain = 0x60A5FA, snow = TH.text, bolt = 0xFACC15;
        int k = cat(c);
        if (k == 0) {
            g.circle(cx, cy, 13, sun);
            for (int a = 0; a < 8; a++) { float t = a * 0.785f; g.line(cx + (int)(18 * cosf(t)), cy + (int)(18 * sinf(t)), cx + (int)(23 * cosf(t)), cy + (int)(23 * sinf(t)), 2, sun); }
            return;
        }
        if (k == 5) { for (int i = 0; i < 4; i++) g.rrect(cx - 20, cy - 8 + i * 7, 40, 3, 1, i & 1 ? TH.faint : cloud); return; }
        if (k == 4) g.circle(cx, cy, 11, sun);
        g.circle(cx - 10, cy, 9, cloud); g.circle(cx + 8, cy - 2, 11, cloud); g.circle(cx + 2, cy + 3, 10, cloud);
        g.rrect(cx - 18, cy + 2, 38, 9, 4, cloud);
        if (k == 2) for (int i = -1; i <= 1; i++) g.line(cx + i * 10, cy + 14, cx + i * 10 - 3, cy + 22, 2, rain);
        if (k == 3) for (int i = -1; i <= 1; i++) g.circle(cx + i * 10, cy + 17, 2, snow);
        if (k == 4) { g.line(cx - 2, cy + 12, cx - 7, cy + 20, 2, bolt); g.line(cx - 7, cy + 20, cx, cy + 20, 2, bolt); g.line(cx, cy + 20, cx - 4, cy + 28, 2, bolt); }
    }
    void glyphMini(Gfx& g, int cx, int cy, int c) {
        int k = cat(c);
        uint32_t col = k == 0 ? 0xFFC740 : k == 2 ? 0x60A5FA : k == 4 ? 0xFACC15 : TH.muted;
        if (k == 0) g.circle(cx, cy, 4, col);
        else { g.circle(cx - 3, cy, 3, TH.muted); g.circle(cx + 2, cy - 1, 4, TH.muted); if (k == 2 || k == 3 || k == 4) g.rect(cx - 1, cy + 4, 2, 3, col); }
    }
    int weekday() const { return (int)((hal::epoch() / 86400 + 4) % 7); }

    void drawNow(Gfx& g) {
        glyph(g, 40, 48, _code);
        std::string t = util::format("%.0f", _temp);
        g.text(78, 24, t, Font::Huge, TH.text);
        g.text(80 + g.width(t, Font::Huge), 34, "\xC2\xB0""C", Font::Body, TH.faint);
        g.text(78, 64, condText(_code), Font::Body, TH.muted);
        g.text(78, 83, util::format("Feels %.0f\xC2\xB0  \xC2\xB7  %d%% humidity", _feels, _humid), Font::Small, TH.faint);
        g.text(78, 97, util::format("Wind %.0f %s \xC2\xB7 gust %.0f", _wind, compass(_windDir), _gust), Font::Small, TH.faint);
        if (!_days.empty()) g.text(10, 92, util::format("%.0f\xC2\xB0 / %.0f\xC2\xB0", _days[0].hi, _days[0].lo), Font::Small, TH.faint);
    }
    void drawForecast(Gfx& g) {
        g.text(12, shell::TOP + 2, "7-day forecast", Font::Small, TH.faint);
        int wd = weekday(), y = shell::TOP + 16, n = (int)_days.size();
        int rh = (Gfx::H - y - 10) / (n ? n : 1); if (rh > 15) rh = 15;
        for (int i = 0; i < n; i++) {
            int cy = y + i * rh + rh / 2;
            g.text(12, cy - 5, i == 0 ? "Today" : wday(wd + i), Font::Small, i == 0 ? TH.text : TH.muted);
            glyphMini(g, 78, cy, _days[i].code);
            if (_days[i].pop > 0) g.text(96, cy - 5, util::format("%d%%", _days[i].pop), Font::Small, 0x60A5FA);
            g.text(Gfx::W - 12, cy - 5, util::format("%.0f\xC2\xB0 / %.0f\xC2\xB0", _days[i].hi, _days[i].lo), Font::Small, TH.text, Align::Right);
        }
    }
    void drawDetails(Gfx& g) {
        g.text(12, shell::TOP + 2, "Today in detail", Font::Small, TH.faint);
        const Day* d = _days.empty() ? nullptr : &_days[0];
        struct KV { const char* k; std::string v; };
        std::vector<KV> rows = {
            { "Sunrise", d ? d->sr : "\xE2\x80\x94" },
            { "Sunset", d ? d->ss : "\xE2\x80\x94" },
            { "UV index", d ? util::format("%.0f", d->uv) : "\xE2\x80\x94" },
            { "Wind max", d ? util::format("%.0f km/h", d->windMax) : "\xE2\x80\x94" },
            { "Pressure", util::format("%.0f hPa", _press) },
            { "Precip", d ? util::format("%.1f mm  \xC2\xB7  %d%%", d->rain, d->pop) : "\xE2\x80\x94" },
            { "Feels like", util::format("%.0f\xC2\xB0""C", _feels) },
        };
        int y = shell::TOP + 16;
        for (auto& r : rows) { g.text(14, y, r.k, Font::Small, TH.faint); g.text(104, y, r.v, Font::Small, TH.text); y += 14; }
    }
    void dots(Gfx& g) {
        int n = 3, cx = Gfx::W / 2 - (n - 1) * 5;
        for (int i = 0; i < n; i++) g.circle(cx + i * 10, Gfx::H - 5, 2, i == _page ? TH.accent : TH.faint);
    }
public:
    const char* title() const override { return "Weather"; }
    Icon icon() const override { return Icon::Sun; }
    std::string subtitle() const override { return _st == Ready ? _place : ""; }
    const char* help() const override { return "\xE2\x86\x90 \xE2\x86\x92\tPages\nU\tRefresh\nE\tChange place\nDel\tBack\n"; }
    void open() override {
        _place = settings::get("weather_place", "London");
        if (_st != Ready || hal::ms() - _at > 1800000u) fetch();
    }
    bool key(const Key& k) override {
        if (k.code == K::Right || k.code == K::Down) { if (_st == Ready) _page = (_page + 1) % 3; return true; }
        if (k.code == K::Left || k.code == K::Up) { if (_st == Ready) _page = (_page + 2) % 3; return true; }
        if (k.is('u')) { fetch(); return true; }
        if (k.is('e')) {
            shell::Prompt p; p.title = "Place"; p.hint = "Town or city"; p.value = _place; p.maxLen = 60;
            shell::prompt(p, [this](const std::string& v) { if (!util::trim(v).empty()) { _place = util::trim(v); settings::set("weather_place", _place); _page = 0; fetch(); } });
            return true;
        }
        if (k.code == K::Back || k.code == K::Esc) return false;
        return true;
    }
    void draw(Gfx& g) override {
        if (_st == Loading) { ui::empty(g, Icon::Sun, "Loading\xE2\x80\xA6", _place); return; }
        if (_st == Error) { ui::empty(g, Icon::TriangleAlert, "Weather", _err + "  \xC2\xB7  U to retry"); return; }
        if (_page == 0) drawNow(g);
        else if (_page == 1) drawForecast(g);
        else drawDetails(g);
        dots(g);
    }
};
Weather gWeather;
App* weatherApp() { return &gWeather; }
