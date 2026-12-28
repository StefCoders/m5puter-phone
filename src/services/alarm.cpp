#include "alarm.h"
#include "../core/storage.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../hal/hal.h"

namespace alarmclock {

static std::vector<Alarm> gAlarms;
static bool loaded = false;

static uint32_t timerEnd = 0, timerDur = 0;
static bool timerOn = false;

static Fire fire;
static int64_t lastMinute = -1;        // epoch/60 we last evaluated alarms for

static std::string path() { return "/phone/alarms.txt"; }

void reload() {
    gAlarms.clear();
    std::string txt;
    storage::readAll(path(), txt, 4096);
    size_t i = 0;
    while (i < txt.size()) {
        size_t nl = txt.find('\n', i);
        std::string line = util::trim(txt.substr(i, nl == std::string::npos ? std::string::npos : nl - i));
        i = nl == std::string::npos ? txt.size() : nl + 1;
        if (line.empty() || line[0] == '#') continue;
        int h = 0, m = 0, on = 1;
        char label[64] = {0};
        // "HH:MM|on|label"
        if (sscanf(line.c_str(), "%d:%d|%d|%63[^\n]", &h, &m, &on, label) >= 2 ||
            sscanf(line.c_str(), "%d:%d", &h, &m) == 2) {
            if (h >= 0 && h < 24 && m >= 0 && m < 60) gAlarms.push_back({h * 60 + m, on != 0, label});
        }
    }
    loaded = true;
}
const std::vector<Alarm>& alarms() { if (!loaded) reload(); return gAlarms; }

static void save() {
    std::string txt;
    for (auto& a : gAlarms) txt += util::format("%02d:%02d|%d|%s\n", a.hm / 60, a.hm % 60, a.on ? 1 : 0, a.label.c_str());
    storage::makeDirs("/phone");
    storage::writeAll(path(), txt);
}
void add(int hm, const std::string& label) {
    alarms();
    gAlarms.push_back({hm, true, label});
    // keep sorted by time
    for (size_t i = gAlarms.size() - 1; i > 0 && gAlarms[i - 1].hm > gAlarms[i].hm; i--) std::swap(gAlarms[i - 1], gAlarms[i]);
    save();
}
void removeAt(int i) { alarms(); if (i >= 0 && i < (int)gAlarms.size()) { gAlarms.erase(gAlarms.begin() + i); save(); } }
void toggle(int i) { alarms(); if (i >= 0 && i < (int)gAlarms.size()) { gAlarms[i].on = !gAlarms[i].on; save(); } }

void startTimer(uint32_t seconds) { timerDur = seconds * 1000u; timerEnd = hal::ms() + timerDur; timerOn = true; }
void cancelTimer() { timerOn = false; }
bool timerRunning() { return timerOn; }
uint32_t timerLeftMs() { if (!timerOn) return 0; uint32_t now = hal::ms(); return now >= timerEnd ? 0 : timerEnd - now; }
uint32_t timerTotalMs() { return timerDur; }

Fire poll() {
    if (fire.active) return fire;      // already ringing; wait for dismiss

    if (timerOn && (int32_t)(hal::ms() - timerEnd) >= 0) {
        timerOn = false;
        fire = {true, "Timer", util::clock(timerDur / 1000 * 1000)};
        fire.sub = "finished";
        return fire;
    }
    int64_t ep = hal::epoch();
    if (ep) {
        int64_t minute = ep / 60;
        if (minute != lastMinute) {
            // fire any enabled alarm matching the current local time, once per minute
            if (lastMinute >= 0) {       // skip the very first evaluation so boot doesn't ring
                Civil c = tz::toLocal(ep);
                int hm = c.hour * 60 + c.min;
                for (auto& a : gAlarms)
                    if (a.on && a.hm == hm) {
                        fire = {true, a.label.empty() ? "Alarm" : a.label, util::format("%02d:%02d", c.hour, c.min)};
                        break;
                    }
            }
            lastMinute = minute;
        }
    }
    return fire;
}
bool ringing() { return fire.active; }
void dismiss() { fire = Fire(); }
void snooze(int minutes) { fire = Fire(); startTimer(minutes * 60); }
}
