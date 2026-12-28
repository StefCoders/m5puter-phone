#pragma once
#include <string>
#include "../src/hal/hal.h"
namespace sim {
void press(const Key& k);
void advance(uint32_t ms);
void setEpoch(int64_t utc);
void savePng(const std::string& path);
bool pending();
extern bool wifiSaved;
extern int wifiState;
}
