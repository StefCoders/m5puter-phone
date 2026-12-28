// A soft real-time clock. The Cardputer has no battery-backed RTC, so the time
// is saved to storage periodically and restored on a cold boot; NTP corrects it
// once Wi-Fi connects. Deep sleep keeps time on its own via the ESP32 RTC.
#pragma once
namespace softrtc {
void restore();   // seed the clock from the last saved value, if it is not already set
void tick();      // persist the clock periodically
void save();      // persist now
}
