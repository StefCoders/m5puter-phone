#include "tools.h"
#include "../core/util.h"
#include "../services/alarm.h"

// Countdown timer. Set it with the arrow keys, Enter starts. It rings from any
// screen when it reaches zero (handled by the shell).
class TimerTool : public Tool {
    int _set = 300;        // seconds staged while stopped
    void clamp() { if (_set < 0) _set = 0; if (_set > 100 * 3600) _set = 100 * 3600; }
public:
    const char* name() const override { return "Timer"; }
    Icon icon() const override { return Icon::History; }
    const char* blurb() const override { return "Countdown with an alarm"; }
    const char* help() const override { return "Up/Down\t+/- 1 min\nLeft/Right\t+/- 10 sec\nEnter\tStart / stop\nR\tReset\n"; }
    bool animating() const override { return alarmclock::timerRunning(); }
    std::string status() const override { return alarmclock::timerRunning() ? "running" : ""; }
    bool key(const Key& k) override {
        if (alarmclock::timerRunning()) {
            if (k.code == K::Enter || k.is(' ')) { alarmclock::cancelTimer(); return true; }
            if (k.code == K::Back) return false;
            return true;
        }
        if (k.code == K::Up) { _set += 60; clamp(); return true; }
        if (k.code == K::Down) { _set -= 60; clamp(); return true; }
        if (k.code == K::Right) { _set += 10; clamp(); return true; }
        if (k.code == K::Left) { _set -= 10; clamp(); return true; }
        if (k.is('r')) { _set = 300; return true; }
        if (k.code == K::Enter || k.is(' ')) { if (_set > 0) alarmclock::startTimer(_set); return true; }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        bool run = alarmclock::timerRunning();
        uint32_t left = run ? (alarmclock::timerLeftMs() + 999) / 1000 : (uint32_t)_set;
        int h = left / 3600, m = left / 60 % 60, s = left % 60;
        std::string big = h ? util::format("%d:%02d:%02d", h, m, s) : util::format("%d:%02d", m, s);
        std::string tmpl = big; for (auto& c : tmpl) if (c >= '0' && c <= '9') c = '0';
        int w = g.width(tmpl, Font::Huge);
        g.text(120 - w / 2, 46, big, Font::Huge, run ? TH.text : (_set ? TH.text : TH.faint));
        g.text(120, 104, run ? "Enter to stop" : "Arrows set  \xC2\xB7  Enter start", Font::Small, TH.faint, Align::Center);
    }
};
Tool* timerTool() { static TimerTool t; return &t; }
