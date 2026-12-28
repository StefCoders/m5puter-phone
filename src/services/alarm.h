// Alarms (daily wall-clock) and a one-shot countdown timer. The shell polls this
// each loop and shows a full-screen ring when something fires.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace alarmclock {
struct Alarm { int hm; bool on; std::string label; };   // hm = hour*60 + minute; repeats daily while on

const std::vector<Alarm>& alarms();
void reload();
void add(int hm, const std::string& label = "");
void removeAt(int i);
void toggle(int i);

void startTimer(uint32_t seconds);
void cancelTimer();
bool timerRunning();
uint32_t timerLeftMs();
uint32_t timerTotalMs();

struct Fire { bool active = false; std::string title, sub; };
Fire poll();              // shell calls every loop; active turns on when something fires
void dismiss();
void snooze(int minutes);
}
