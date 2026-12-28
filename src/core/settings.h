// Key=value settings in /phone/settings.txt. The file can be edited on a
// computer, which is the easy way to paste long links and tokens.
#pragma once
#include <string>

namespace settings {
void load();
void tick();                    // writes changes a few seconds after the last one
void flush();
std::string get(const char* key, const char* fallback = "");
int getInt(const char* key, int fallback);
void set(const char* key, const std::string& value);
void setInt(const char* key, int value);
}
