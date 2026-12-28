// Passive BLE scan: lists nearby advertising devices. Bluetooth is only powered
// on while a scan runs, then released so it costs no memory or battery.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace ble {
struct Device {
    std::string name;
    std::string address;
    int rssi = -127;
    uint8_t kind = 0;          // 0 unknown, 1 phone/computer, 2 audio, 3 wearable, 4 beacon, 5 tag
    std::string vendor;        // "Apple", "Microsoft"... from the advertisement, when known
};

void scan(int seconds);        // starts a background scan; results arrive over time
void stop();
void release();   // free the BLE stack if it is up (reclaim RAM before audio)
bool scanning();
const std::vector<Device>& devices();   // sorted strongest first
int version();                 // bumps when the list changes
bool supported();
std::string error();
}
