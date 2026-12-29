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

// Current conditions and a 4-day forecast from Open-Meteo (no API key). The
// place is geocoded once and its coordinates cached, so a refresh is a single
// request. Opened when radio is usually stopped, so the one TLS session fits.
namespace {
struct Day { int code = 0; float hi = 0, lo = 0; };
struct Result {
    bool ok = false, geocoded = false;
    std::string err, lat, lon, name;
    float temp = 0, wind = 0; int code = 0, humid = 0;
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
// 0 sun, 1 cloud, 2 rain, 3 snow, 4 storm, 5 fog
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
const char* wday(int i) { static const char* d[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}; return d[i & 7 ? i % 7 : 0]; }
}

class Weather : public App {
    enum St { Loading, Ready, Error } _st = Loading;
    std::string _place = "London", _err;
    float _temp = 0, _wind = 0; int _code = 0, _humid = 0;
    std::vector<Day> _days;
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
            if (la.empty() || lo.empty() || cached != place) {        // geocode the place once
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
                "&current=temperature_2m,weather_code,wind_speed_10m,relative_humidity_2m"
                "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4";
            if (!h.get(fu) || !h.readAll(body, 32768)) { r->err = "Weather fetch failed"; return; }
            JsonDocument d;
            if (deserializeJson(d, body)) { r->err = "Could not read the forecast"; return; }
            r->temp = d["current"]["temperature_2m"] | 0.0f;
            r->code = d["current"]["weather_code"] | 0;
            r->wind = d["current"]["wind_speed_10m"] | 0.0f;
            r->humid = d["current"]["relative_humidity_2m"] | 0;
            auto dc = d["daily"]["weather_code"].as<JsonArray>();
            auto hi = d["daily"]["temperature_2m_max"].as<JsonArray>();
            auto lo2 = d["daily"]["temperature_2m_min"].as<JsonArray>();
            for (size_t i = 0; i < dc.size() && i < 4; i++) { Day dd; dd.code = dc[i] | 0; dd.hi = hi[i] | 0.0f; dd.lo = lo2[i] | 0.0f; r->days.push_back(dd); }
            r->ok = true;
        }, [=] {
            if (my != _ver) return;
            if (r->geocoded) {
                settings::set("weather_lat", r->lat); settings::set("weather_lon", r->lon); settings::set("weather_geocoded", place);
                if (!r->name.empty()) { _place = r->name; settings::set("weather_place", _place); }
            }
            if (!r->ok) { _st = Error; _err = r->err; }
            else { _temp = r->temp; _code = r->code; _wind = r->wind; _humid = r->humid; _days = r->days; _st = Ready; _at = hal::ms(); }
            shell::dirty();
        });
    }

    // Little weather glyph drawn from primitives (no bespoke icons needed).
    void glyph(Gfx& g, int cx, int cy, int c) {
        uint32_t sun = 0xFFC740, cloud = TH.muted, rain = 0x60A5FA, snow = TH.text, bolt = 0xFACC15;
        int k = cat(c);
        if (k == 0) {                                   // sun
            g.circle(cx, cy, 13, sun);
            for (int a = 0; a < 8; a++) { float t = a * 0.785f; g.line(cx + (int)(18 * cosf(t)), cy + (int)(18 * sinf(t)), cx + (int)(23 * cosf(t)), cy + (int)(23 * sinf(t)), 2, sun); }
            return;
        }
        if (k == 5) { for (int i = 0; i < 4; i++) g.rrect(cx - 20, cy - 8 + i * 7, 40, 3, 1, i & 1 ? TH.faint : cloud); return; }
        if (k == 0) return;
        if (k == 4) { g.circle(cx, cy, 11, sun); }      // storm: a hint of sun behind
        // cloud body
        g.circle(cx - 10, cy, 9, cloud); g.circle(cx + 8, cy - 2, 11, cloud); g.circle(cx + 2, cy + 3, 10, cloud);
        g.rrect(cx - 18, cy + 2, 38, 9, 4, cloud);
        if (k == 2) for (int i = -1; i <= 1; i++) g.line(cx + i * 10, cy + 14, cx + i * 10 - 3, cy + 22, 2, rain);
        if (k == 3) for (int i = -1; i <= 1; i++) g.circle(cx + i * 10, cy + 17, 2, snow);
        if (k == 4) { int p[] = {cx - 2, cy + 12, cx - 7, cy + 20, cx, cy + 20, cx - 4, cy + 28}; g.line(p[0], p[1], p[2], p[3], 2, bolt); g.line(p[2], p[3], p[4], p[5], 2, bolt); g.line(p[4], p[5], p[6], p[7], 2, bolt); }
    }
public:
    const char* title() const override { return "Weather"; }
    Icon icon() const override { return Icon::Sun; }
    std::string subtitle() const override { return _st == Ready ? _place : ""; }
    const char* help() const override { return "U\tRefresh\nE\tChange place\nDel\tBack\n"; }
    void open() override {
        _place = settings::get("weather_place", "London");
        if (_st != Ready || hal::ms() - _at > 1800000u) fetch();      // refresh if older than 30 min
    }
    bool key(const Key& k) override {
        if (k.is('u')) { fetch(); return true; }
        if (k.is('e')) {
            shell::Prompt p; p.title = "Place"; p.hint = "Town or city"; p.value = _place; p.maxLen = 60;
            shell::prompt(p, [this](const std::string& v) { if (!util::trim(v).empty()) { _place = util::trim(v); settings::set("weather_place", _place); fetch(); } });
            return true;
        }
        if (k.code == K::Back || k.code == K::Esc) return false;
        return true;
    }
    void draw(Gfx& g) override {
        if (_st == Loading) { ui::empty(g, Icon::Sun, "Loading\xE2\x80\xA6", _place); return; }
        if (_st == Error) { ui::empty(g, Icon::TriangleAlert, "Weather", _err + "  \xC2\xB7  U to retry"); return; }
        // Current conditions. The Huge font is digits only, so the number is
        // Huge and the degree unit is drawn beside it in a normal font.
        glyph(g, 42, 52, _code);
        std::string t = util::format("%.0f", _temp);
        g.text(78, 30, t, Font::Huge, TH.text);
        g.text(80 + g.width(t, Font::Huge), 40, "\xC2\xB0""C", Font::Body, TH.faint);
        g.text(78, 72, condText(_code), Font::Body, TH.muted);
        g.text(78, 90, util::format("Wind %.0f km/h  \xC2\xB7  %d%%RH", _wind, _humid), Font::Small, TH.faint);
        // 4-day strip
        int wd = (int)((hal::epoch() / 86400 + 4) % 7);
        int n = (int)_days.size(), cw = 220 / (n ? n : 1), x = 10;
        for (int i = 0; i < n; i++) {
            int cx = x + cw / 2;
            g.text(cx, 108, i == 0 ? "Today" : wday(wd + i), Font::Small, TH.faint, Align::Center);
            glyphMini(g, cx, 120, _days[i].code);
            g.text(cx, 128, util::format("%.0f/%.0f", _days[i].hi, _days[i].lo), Font::Small, TH.muted, Align::Center);
            x += cw;
        }
    }
    // A tiny version of the glyph for the daily strip.
    void glyphMini(Gfx& g, int cx, int cy, int c) {
        int k = cat(c);
        uint32_t col = k == 0 ? 0xFFC740 : k == 2 ? 0x60A5FA : k == 4 ? 0xFACC15 : TH.muted;
        if (k == 0) g.circle(cx, cy, 4, col);
        else { g.circle(cx - 3, cy, 3, TH.muted); g.circle(cx + 2, cy - 1, 4, TH.muted); if (k == 2 || k == 3 || k == 4) g.rect(cx - 1, cy + 4, 2, 3, col); }
    }
};
Weather gWeather;
App* weatherApp() { return &gWeather; }
