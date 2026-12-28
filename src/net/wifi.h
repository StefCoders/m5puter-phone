// Wi-Fi is off unless something is using it, and turns itself off again.
#pragma once
#include <stdint.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace wifi {
enum State { Off, Connecting, On, Failed };
struct Network { std::string ssid; int rssi; bool locked; int channel = 0; uint8_t auth = 0; };
const char* authName(uint8_t auth);

void begin();                              // loads saved networks
void tick();
State state();
bool active();                             // radio powered
bool scanning();                           // a network scan is in progress
std::string ssid();
bool hasSaved();
std::vector<std::string> saved();

// Blocking; call from a job, never from the UI.
bool ensure();
std::vector<Network> scan();

void hold(int who, bool on);               // keeps the radio on: 1 radio, 2 chat
void touch();                              // restarts the idle timer
void save(const std::string& ssid, const std::string& password);
void forget(const std::string& ssid);
}
