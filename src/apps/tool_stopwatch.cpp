#include "tools.h"
#include "../core/util.h"
#include <vector>

// A stopwatch. Centring uses a fixed-width template so the digits don't dance as
// they count, and L records laps.
class StopwatchTool : public Tool {
    bool _run = false;
    uint32_t _base = 0, _acc = 0;
    std::vector<uint32_t> _laps;
    uint32_t elapsed() const { return _acc + (_run ? hal::ms() - _base : 0); }
    static std::string fmt(uint32_t e) { return util::format("%d:%02d.%u", e / 60000, e / 1000 % 60, e / 100 % 10); }
public:
    const char* name() const override { return "Stopwatch"; }
    Icon icon() const override { return Icon::Clock; }
    const char* blurb() const override { return "Time something, with laps"; }
    const char* help() const override { return "Enter\tStart / stop\nL\tLap\nR\tReset\nDel\tBack\n"; }
    bool animating() const override { return _run; }
    void tick() override { if (_run) shell::dirty(); }   // repaint every frame while timing
    std::string status() const override { return _run ? "running" : elapsed() ? "stopped" : ""; }
    bool key(const Key& k) override {
        if (k.code == K::Enter || k.is(' ')) {
            if (_run) { _acc += hal::ms() - _base; _run = false; }
            else { _base = hal::ms(); _run = true; }
            return true;
        }
        if (k.is('l') && _run) { _laps.push_back(elapsed()); if (_laps.size() > 20) _laps.erase(_laps.begin()); return true; }
        if (k.is('r')) { _run = false; _acc = 0; _laps.clear(); return true; }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        uint32_t e = elapsed();
        int m = e / 60000, s = e / 1000 % 60, t = e / 100 % 10;
        std::string big = util::format("%d:%02d", m, s), tenth = "." + std::to_string(t);
        // Centre on a template of the same shape so the block never shifts.
        std::string tmpl = big; for (auto& c : tmpl) if (c >= '0' && c <= '9') c = '0';
        int w = g.width(tmpl, Font::Huge), tw = g.width(".0", Font::Bold);
        int x = 120 - (w + tw) / 2;
        int y = _laps.empty() ? 44 : 30;
        g.text(x, y, big, Font::Huge, _run ? TH.text : TH.muted);
        g.text(x + w + 2, y + 28, tenth, Font::Bold, _run ? TH.accent : TH.faint);
        if (_laps.empty()) {
            g.text(120, 104, _run ? "Enter stop  \xC2\xB7  L lap" : e ? "Enter resume  \xC2\xB7  R reset" : "Enter to start", Font::Small, TH.faint, Align::Center);
            return;
        }
        // Recent laps, newest first, with the split from the previous lap.
        int ly = 74;
        for (size_t i = _laps.size(); i-- > 0 && ly < 128;) {
            uint32_t split = _laps[i] - (i ? _laps[i - 1] : 0);
            g.text(12, ly, util::format("Lap %d", (int)i + 1), Font::Small, TH.faint);
            g.text(118, ly, fmt(split), Font::Small, TH.text, Align::Right);
            g.text(230, ly, fmt(_laps[i]), Font::Small, TH.muted, Align::Right);
            ly += 15;
        }
    }
};
Tool* stopwatchTool() { static StopwatchTool t; return &t; }
