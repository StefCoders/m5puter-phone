#include "tools.h"
#include "../core/util.h"
#include "../services/alarm.h"

// A list of daily alarms. The shell rings them from any screen.
class AlarmTool : public Tool {
    List _list;
    void addAlarm() {
        shell::Prompt p; p.title = "Alarm time (HH:MM)"; p.hint = "24-hour, e.g. 07:30"; p.maxLen = 5;
        shell::prompt(p, [this](const std::string& v) {
            int h = -1, m = -1;
            if (sscanf(v.c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) {
                alarmclock::add(h * 60 + m);
                _list.setCount(alarmclock::alarms().size());
            } else shell::toast("Use HH:MM, like 07:30", Icon::TriangleAlert);
        });
    }
public:
    const char* name() const override { return "Alarm"; }
    Icon icon() const override { return Icon::Clock; }
    const char* blurb() const override { return "Daily wake-up alarms"; }
    const char* help() const override { return "Enter\tOn / off\nA\tAdd\nX\tDelete\nDel\tBack\n"; }
    void open() override { alarmclock::reload(); _list.setCount(alarmclock::alarms().size()); }
    bool key(const Key& k) override {
        auto& a = alarmclock::alarms();
        if (_list.key(k, _list.rowsIn(110))) return true;
        if (k.is('a')) { addAlarm(); return true; }
        if (k.is('x') && _list.count) { alarmclock::removeAt(_list.sel); _list.setCount(a.size()); return true; }
        if (k.code == K::Enter) { if (!_list.count) addAlarm(); else { alarmclock::toggle(_list.sel); } return true; }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        auto& a = alarmclock::alarms();
        if (a.empty()) { ui::empty(g, Icon::Clock, "No alarms", "Press A to add a daily alarm. It rings from any screen."); return; }
        _list.rowH = 30;
        _list.draw(g, 20, 110, [&](int i) {
            Row r;
            r.icon = a[i].on ? Icon::Check : Icon::Clock;
            r.iconColor = a[i].on ? TH.good : TH.faint;
            r.title = util::format("%02d:%02d", a[i].hm / 60, a[i].hm % 60);
            r.sub = a[i].on ? "daily" : "off";
            return r;
        });
    }
};
Tool* alarmTool() { static AlarmTool t; return &t; }
