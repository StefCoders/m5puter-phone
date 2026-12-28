#include "softrtc.h"
#include "../core/storage.h"
#include "../hal/hal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace softrtc {
static const char* kPath = "/phone/clock.txt";
static uint32_t lastSave = 0;

void save() {
    int64_t t = hal::epoch();
    if (!t) return;
    char buf[32];
    snprintf(buf, sizeof buf, "%lld\n", (long long)t);
    storage::makeDirs("/phone");
    storage::writeAll(kPath, buf);
    lastSave = hal::ms() | 1;
}
void restore() {
    if (hal::epoch()) return;                 // real time already (e.g. survived deep sleep)
    std::string s;
    if (!storage::readAll(kPath, s, 64)) return;
    long long t = atoll(s.c_str());
    if (t > 1735689600) hal::setEpoch(t);     // approximate; NTP will correct when online
}
void tick() {
    if (!hal::epoch()) return;
    if (!lastSave || hal::ms() - lastSave > 300000u) save();   // every 5 minutes
}
}
