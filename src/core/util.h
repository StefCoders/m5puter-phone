#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace util {
std::string trim(const std::string& s);
std::string lower(std::string s);
bool startsWith(const std::string& s, const char* p);
bool endsWithNoCase(const std::string& s, const char* suffix);
int naturalCompare(const char* a, const char* b);   // case-insensitive, "2" before "10"
std::string format(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string clock(uint32_t ms);                     // 3:07 or 1:02:33

// UTF-8 helpers. Positions are byte offsets.
size_t utf8Next(const std::string& s, size_t i);
size_t utf8Prev(const std::string& s, size_t i);
uint32_t utf8At(const std::string& s, size_t i);
void utf8Append(std::string& s, uint32_t cp);
void utf8Truncate(std::string& s, size_t maxBytes); // never splits a character
std::string latin1ToUtf8(const std::string& s);
bool validUtf8(const std::string& s);
uint32_t hash(const std::string& s);
}
