#include "apps.h"
#include "../audio/player.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../services/queue.h"

class Music : public App {
    enum View { Browse, Now } _view = Browse;
    std::shared_ptr<Folder> _dir;
    bool _recent = false;
    List _list;
    struct Pos { std::string path; int sel; };
    std::vector<Pos> _back;
    uint32_t _second = ~0u;
    std::string _path = "/Music";      // where to return to: the listing is freed while closed
    int _at = 0;

    bool atRoot() const { return !_recent && _dir && _dir->path == "/Music"; }
    bool hasRecent() const { return atRoot() && !queue::recent().empty(); }
    void load(const std::string& path, int sel) {
        _recent = false;
        _dir = Folder::read(path);
        _list.setCount(_dir->count() + hasRecent());
        _list.select(sel);
        if (_dir->truncated) shell::toast("Folder too big: showing part of it", Icon::TriangleAlert);
    }
    bool isCurrent(int i) const {
        auto q = queue::folder();
        return q && queue::active() && q->fullPath(queue::index()) == _dir->fullPath(i);
    }
    static std::string trackName(const player::Status& s) {
        if (!s.title.empty()) return s.title;
        auto f = queue::folder();
        return f && queue::index() >= 0 ? queue::displayName(f->fullPath(queue::index())) : "";
    }
    void cycleSleep() { int m = player::cycleSleep(); shell::toast(m ? util::format("Sleep timer: %d min", m) : "Sleep timer off", Icon::Moon); }
    void drawNow(Gfx& g) {
        auto s = player::status();
        std::string name = trackName(s);
        // Real embedded cover if the file has one, otherwise a gradient stand-in.
        const uint8_t* ad; size_t an; bool apng; bool drew = false;
        if (player::lockArt(ad, an, apng)) { drew = g.imageBox(10, 25, 54, 54, ad, an, apng); player::unlockArt(); }
        if (!drew) {
            uint32_t h = util::hash(name);
            uint32_t c1 = theme::mix(TH.accent, TH.accent2, h % 60), c2 = theme::mix(TH.accent2, TH.raised, 20 + h / 64 % 40);
            g.gradient(10, 25, 54, 54, 12, c1, c2);
            g.icon(26, 41, Icon::Music, TH.onAccent, 22);
        }
        g.textFit(74, 24, 158, name, Font::Bold, TH.text);
        auto f = queue::folder();
        std::string sub = !s.artist.empty() ? s.artist : f ? queue::displayName(f->path + ".") : "";
        g.textFit(74, 42, 158, sub, Font::Body, TH.muted);
        if (s.state == player::Failed) g.textFit(74, 63, 158, s.error, Font::Small, TH.bad);
        else if (!s.codec.empty()) g.text(74, 63, s.codec, Font::Small, TH.faint);
        if (int sl = player::sleepLeft()) { g.icon(214, 62, Icon::Moon, TH.accent); g.text(212, 63, util::format("%dm", (sl + 59) / 60), Font::Small, TH.accent, Align::Right); }
        ui::progress(g, 10, 84, 220, 5, s.durationMs ? (int)((uint64_t)s.positionMs * 1000 / s.durationMs) : 0);
        g.text(10, 91, util::clock(s.positionMs), Font::Small, TH.muted);
        if (s.durationMs) g.text(230, 91, util::clock(s.durationMs), Font::Small, TH.muted, Align::Right);
        bool play = s.state == player::Playing || s.state == player::Connecting;
        g.icon(38, 108, Icon::Shuffle, queue::shuffle() ? TH.accent : TH.faint);
        g.icon(78, 108, Icon::SkipBack, TH.text);
        g.circle(120, 114, 13, TH.accent);
        g.icon(play ? 113 : 114, 107, play ? Icon::Pause : Icon::Play, TH.onAccent);
        g.icon(148, 108, Icon::SkipForward, TH.text);
        g.icon(188, 108, queue::repeat() == queue::One ? Icon::Repeat1 : Icon::Repeat, queue::repeat() ? TH.accent : TH.faint);
        ui::volume(g, 10, 130, 220);
    }
public:
    const char* title() const override { return "Music"; }
    Icon icon() const override { return Icon::Music; }
    std::string subtitle() const override {
        if (_view == Now) return "Now playing";
        if (_recent) return "Recent";
        return atRoot() || !_dir ? "" : queue::displayName(_dir->path + ".");
    }
    const char* help() const override {
        return "Enter\tPlay / open\nDel\tBack\nSpace\tPlay / pause\nN P\tNext / previous\n[ ]\tSkip 10 s\nTab\tNow playing\nS\tShuffle\nR\tRepeat\nZ\tSleep timer\n";
    }
    void open() override {
        if (!_dir) { if (_recent) load("/Music", 0); else load(_path, _at); }
        _view = queue::active() ? Now : Browse;
    }
    void close() override { if (_dir) { _path = _dir->path; _at = _list.sel; } if (_recent) _back.clear(); _dir.reset(); }
    bool key(const Key& k) override {
        if (k.is(' ')) { queue::toggle(); return true; }
        if (k.is('n')) { queue::next(); return true; }
        if (k.is('p')) { queue::prev(); return true; }
        if (k.is('[')) { player::seekBy(-10000); return true; }
        if (k.is(']')) { player::seekBy(10000); return true; }
        if (k.is('s')) { queue::toggleShuffle(); shell::toast(queue::shuffle() ? "Shuffle on" : "Shuffle off", Icon::Shuffle); return true; }
        if (k.is('r')) { queue::cycleRepeat(); const char* t[] = {"Repeat off", "Repeat one", "Repeat all"}; shell::toast(t[queue::repeat()], Icon::Repeat); return true; }
        if (k.is('z')) { cycleSleep(); return true; }
        if (k.code == K::Tab) { _view = _view == Now ? Browse : queue::folder() ? Now : Browse; return true; }
        if (_view == Now) {
            if (k.code == K::Right) { queue::next(); return true; }
            if (k.code == K::Left) { queue::prev(); return true; }
            if (k.code == K::Enter) { queue::toggle(); return true; }
            if (k.code == K::Back) { _view = Browse; return true; }
            return false;
        }
        if (_list.key(k, _list.rowsIn(112))) return true;
        if (k.code == K::Enter && _list.count) {
            int i = _list.sel - hasRecent();
            if (i < 0) {
                _back.push_back({_dir->path, _list.sel});
                _recent = true;
                _dir = Folder::of(queue::recent());
                _list.setCount(_dir->count()); _list.select(0);
            } else if (_dir->isDir(i)) {
                _back.push_back({_dir->path, _list.sel});
                load(_dir->fullPath(i), 0);
            } else if (isCurrent(i)) _view = Now;
            else { queue::play(_dir, i); _view = Now; }
            return true;
        }
        if (k.code == K::Back && !_back.empty()) { Pos p = _back.back(); _back.pop_back(); load(p.path, p.sel); return true; }
        return false;
    }
    void tick() override {
        uint32_t s = player::status().positionMs / 1000;
        if (_view == Now && s != _second) { _second = s; shell::dirty(); }
    }
    void draw(Gfx& g) override {
        if (_view == Now) { drawNow(g); return; }
        if (!_list.count) {
            ui::empty(g, Icon::Music, "No music here yet", storage::onCard()
                ? "Put MP3, M4A, AAC, FLAC or WAV files in a folder called Music on the card." : "Insert a microSD card with a folder called Music, then restart.");
            return;
        }
        _list.draw(g, 21, 112, [&](int i) {
            Row r;
            i -= hasRecent();
            if (i < 0) { r.icon = Icon::History; r.title = "Recent"; return r; }
            if (_dir->isDir(i)) { r.icon = Icon::Folder; r.title = _dir->name(i); return r; }
            r.strong = isCurrent(i);
            r.icon = r.strong ? Icon::Volume2 : Icon::Music;
            r.title = queue::displayName(_dir->fullPath(i));
            return r;
        });
    }
};
App* musicApp() { static Music a; return &a; }
