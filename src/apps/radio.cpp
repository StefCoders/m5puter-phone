#include "apps.h"
#include "../audio/player.h"
#include "../core/util.h"
#include "../services/queue.h"
#include "../services/ble.h"
#include "../services/stations.h"

// Row 0 is always "Add station"; the saved stations follow. Tab opens a
// full-screen now-playing view, like the Music app.
class Radio : public App {
    enum View { Browse, Now } _view = Browse;
    List _list;
    std::string _playing;      // URL
    std::string _seen;

    bool on() const { auto s = player::status(); return s.stream && s.state != player::Stopped; }
    int station(int row) const { return row - 1; }      // list row -> station index
    int playingIndex() const {
        auto& all = stations::all();
        for (size_t i = 0; i < all.size(); i++) if (all[i].url == _playing) return (int)i;
        return -1;
    }
    std::string playingName() const {
        int i = playingIndex();
        return i >= 0 ? stations::all()[i].name : stations::nameFromUrl(_playing);
    }
    void play(const std::string& url) { _playing = url; queue::release(); ble::release(); withWifi([url] { player::playUrl(url); }); }
    void playStation(int i) { auto& all = stations::all(); if (i >= 0 && i < (int)all.size()) play(all[i].url); }
    void hop(int d) {
        auto& all = stations::all();
        if (all.empty()) return;
        int i = playingIndex();
        i = i < 0 ? 0 : (i + d + all.size()) % all.size();
        playStation(i);
    }
    void add() {
        shell::Prompt p;
        p.title = "Stream address"; p.value = "http://"; p.hint = "http://\xE2\x80\xA6"; p.maxLen = 300;
        shell::prompt(p, [this](const std::string& raw) {
            std::string url = util::trim(raw);
            if (url.size() < 11) return;
            shell::Prompt n;
            n.title = "Station name"; n.value = stations::nameFromUrl(url); n.maxLen = 40;
            shell::prompt(n, [this, url](const std::string& name) {
                stations::all().push_back({name.empty() ? stations::nameFromUrl(url) : name, url});
                stations::save();
                _list.setCount(stations::all().size() + 1);
                _list.select(_list.count - 1);
            });
        });
    }
    void drawNow(Gfx& g) {
        // Deliberately bare: no album-art placeholder, no icons, no progress, no
        // clock - just the station, its metadata and the volume. Less to draw and
        // one less thing competing for memory while streaming.
        auto s = player::status();
        std::string name = playingName();
        bool bad = s.state == player::Failed;
        g.textFit(120, 30, 224, name, Font::Bold, bad ? TH.bad : TH.text, Align::Center);
        std::string meta = bad ? s.error : !s.title.empty() ? s.title : s.state == player::Connecting ? "Connecting\xE2\x80\xA6" : "Live";
        int my = 58;
        ui::wrap(g, meta, Font::Body, 224, [&](size_t a, size_t b) { g.text(120, my, meta.substr(a, b - a), Font::Body, TH.muted, Align::Center); my += 18; });
        if (!s.artist.empty() && !bad) { g.text(120, my + 1, s.artist, Font::Small, TH.faint, Align::Center); my += 16; }
        if (!s.codec.empty() && !bad) g.text(120, 110, s.codec, Font::Small, TH.faint, Align::Center);
        if (int sl = player::sleepLeft()) { g.icon(14, 109, Icon::Moon, TH.accent); g.text(30, 110, util::format("%dm", (sl + 59) / 60), Font::Small, TH.accent); }
        ui::volume(g, 20, 128, 200);
    }
    public:
    const char* title() const override { return "Radio"; }
    Icon icon() const override { return Icon::Radio; }
    std::string subtitle() const override { return _view == Now ? "Now playing" : ""; }
    bool ownStatusBar() const override { return _view == Now; }
    const char* help() const override { return "Enter\tPlay / add\nTab\tNow playing\nSpace\tPlay / stop\nZ\tSleep timer\nX\tRemove\nE\tRename\n"; }
    void open() override { stations::load(); _list.setCount(stations::all().size() + 1); if (on()) _view = Now; }
    // Leaving the page stops the stream and frees its RAM (decoder + Wi-Fi/TLS
    // buffers), so messaging and everything else get the whole budget. The
    // station stays selected, so returning and pressing play resumes it.
    void close() override { if (player::status().stream) player::stop(); }
    bool key(const Key& k) override {
        auto& all = stations::all();
        if (k.is('z')) { int m = player::cycleSleep(); shell::toast(m ? util::format("Sleep timer: %d min", m) : "Sleep timer off", Icon::Moon); return true; }
        if (k.code == K::Tab) { _view = _view == Now ? Browse : on() ? Now : Browse; return true; }
        if (_view == Now) {
            if (k.is(' ') || k.code == K::Enter) { if (on() && player::status().state != player::Failed) player::stop(); else if (!_playing.empty()) play(_playing); else hop(1); return true; }
            if (k.code == K::Left) { hop(-1); return true; }
            if (k.code == K::Right) { hop(1); return true; }
            if (k.code == K::Back) { _view = Browse; return true; }
            return false;
        }
        if (_list.key(k, _list.rowsIn(on() ? 64 : 112))) return true;
        if (k.is('a')) { add(); return true; }
        if (_list.sel == 0) { if (k.code == K::Enter) add(); return k.code == K::Enter; }
        int i = station(_list.sel);
        auto& s = all[i];
        if (k.code == K::Enter || k.is(' ')) {
            if (on() && _playing == s.url && player::status().state != player::Failed) player::stop();
            else { play(s.url); _view = Now; }
            return true;
        }
        if (k.is('x')) {
            shell::confirm("Remove station?", s.name, "Remove", [this, i] {
                stations::all().erase(stations::all().begin() + i);
                stations::save();
                _list.setCount(stations::all().size() + 1);
            });
            return true;
        }
        if (k.is('e')) {
            shell::Prompt p;
            p.title = "Station name"; p.value = s.name; p.maxLen = 40;
            shell::prompt(p, [this, i](const std::string& v) { if (!v.empty()) { stations::all()[i].name = v; stations::save(); } });
            return true;
        }
        return false;
    }
    void tick() override {
        auto s = player::status();
        std::string now = s.title + s.artist + s.codec + s.error;
        if (now != _seen) { _seen = now; shell::dirty(); }
    }
    void draw(Gfx& g) override {
        if (_view == Now) { drawNow(g); return; }
        auto& all = stations::all();
        bool live = on();
        auto s = player::status();
        _list.draw(g, 21, live ? 64 : 112, [&](int i) {
            Row r;
            if (i == 0) { r.icon = Icon::Plus; r.iconColor = TH.accent; r.title = "Add station"; r.right = "paste a URL"; return r; }
            auto& st = all[station(i)];
            r.strong = live && st.url == _playing;
            r.icon = r.strong ? Icon::Volume2 : Icon::Radio;
            r.title = st.name;
            return r;
        });
        if (!live) return;
        std::string name;
        for (auto& st : all) if (st.url == _playing) name = st.name;
        bool bad = s.state == player::Failed;
        g.rrect(4, 87, 232, 44, 10, TH.surface);
        g.gradient(9, 92, 30, 30, 8, TH.accent, TH.accent2);
        g.icon(17, 100, bad ? Icon::TriangleAlert : Icon::Radio, TH.onAccent);
        std::string line1 = bad ? "Can't play" : !s.title.empty() ? s.title : name;
        std::string line2 = bad ? s.error : s.state == player::Connecting ? "Buffering\xE2\x80\xA6" : !s.artist.empty() ? s.artist : s.title.empty() ? "Live" : name;
        g.textFit(47, 90, 182, line1, Font::Bold, bad ? TH.bad : TH.text);
        int right = 230;
        if (!s.codec.empty() && !bad) { g.text(right, 108, s.codec, Font::Small, TH.faint, Align::Right); right -= g.width(s.codec, Font::Small) + 8; }
        g.textFit(47, 108, right - 47, line2, Font::Small, TH.muted);
        ui::volume(g, 47, 125, 183);
    }
};
App* radioApp() { static Radio a; return &a; }
