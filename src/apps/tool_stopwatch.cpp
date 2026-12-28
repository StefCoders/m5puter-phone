#include "tools.h"
#include "../core/util.h"

// A plain stopwatch. It runs while this screen is open.
class StopwatchTool : public Tool {
    bool _run = false;
    uint32_t _base = 0, _acc = 0;
    uint32_t elapsed() const { return _acc + (_run ? hal::ms() - _base : 0); }
public:
    const char* name() const override { return "Stopwatch"; }
    Icon icon() const override { return Icon::Clock; }
    const char* blurb() const override { return "Time something"; }
    const char* help() const override { return "Enter\tStart / stop\nR\tReset\nDel\tBack\n"; }
    bool animating() const override { return _run; }
    std::string status() const override { return _run ? "running" : elapsed() ? "stopped" : ""; }
    void open() override {}
    bool key(const Key& k) override {
        if (k.code == K::Enter || k.is(' ')) {
            if (_run) { _acc += hal::ms() - _base; _run = false; }
            else { _base = hal::ms(); _run = true; }
            return true;
        }
        if (k.is('r')) { _run = false; _acc = 0; return true; }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        uint32_t e = elapsed();
        int m = e / 60000, s = e / 1000 % 60, t = e / 100 % 10;
        std::string big = util::format("%d:%02d", m, s);
        int w = g.width(big, Font::Huge), tw = g.width("." + std::to_string(t), Font::Bold);
        int x = 120 - (w + tw) / 2;
        g.text(x, 40, big, Font::Huge, _run ? TH.text : TH.muted);
        g.text(x + w + 2, 68, "." + std::to_string(t), Font::Bold, _run ? TH.accent : TH.faint);
        g.text(120, 104, _run ? "Enter to stop" : e ? "Enter to resume  \xC2\xB7  R to reset" : "Enter to start", Font::Small, TH.faint, Align::Center);
    }
};
Tool* stopwatchTool() { static StopwatchTool t; return &t; }
