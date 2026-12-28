// Everything that touches the hardware sits behind this header, so the rest of
// the firmware also builds on a PC (see sim/).
#pragma once
#include <stdint.h>
#include <M5GFX.h>

enum class K : uint8_t { None, Char, Up, Down, Left, Right, Enter, Back, Esc, Tab, Side };

struct Key {
    K code = K::None;
    char ch = 0;          // set for K::Char
    bool fn = false, ctrl = false, shift = false, repeat = false;
    bool is(char c) const { return code == K::Char && ch == c; }
};

namespace hal {
void begin();
uint32_t ms();
int64_t epoch();                  // UTC seconds, 0 while the clock is not set
void setEpoch(int64_t t);         // seed the system clock (soft RTC restore)
bool accel(float& x, float& y, float& z);   // IMU acceleration in g, false if no IMU
LovyanGFX& screen();
void brightness(uint8_t level);   // 0-255
void screenSleep(bool sleep);

// Waits for a key press for up to `timeoutMs`, then returns.
void waitInput(uint32_t timeoutMs);
// textMode: ; , . / type themselves and need Fn to act as arrows.
bool nextKey(Key& out, bool textMode);
bool keyHeld();

int batteryPercent();             // -1 if unknown
bool usbHost();                   // connected to a computer
uint32_t freeHeap();
uint32_t largestBlock();

void cpuMhz(int mhz);
int freeSpiBus();                 // Arduino bus number (FSPI/HSPI) that the display does not use
void lightSleep(uint32_t maxMs);  // wakes on any key
void deepSleep();                 // any key restarts the device

void lockI2c();
void unlockI2c();
struct I2cGuard { I2cGuard() { lockI2c(); } ~I2cGuard() { unlockI2c(); } };
}
