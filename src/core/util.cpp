#include "util.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace util {
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((uint8_t)s[a])) a++;
    while (b > a && isspace((uint8_t)s[b - 1])) b--;
    return s.substr(a, b - a);
}
std::string lower(std::string s) { for (auto& c : s) c = tolower((uint8_t)c); return s; }
bool startsWith(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }
bool endsWithNoCase(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, suf) == 0;
}
int naturalCompare(const char* a, const char* b) {
    while (*a && *b) {
        if (isdigit((uint8_t)*a) && isdigit((uint8_t)*b)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            const char *x = a, *y = b;
            while (isdigit((uint8_t)*a)) a++;
            while (isdigit((uint8_t)*b)) b++;
            if (a - x != b - y) return (a - x) < (b - y) ? -1 : 1;
            int c = strncmp(x, y, a - x);
            if (c) return c;
        } else {
            int c = tolower((uint8_t)*a) - tolower((uint8_t)*b);
            if (c) return c;
            a++; b++;
        }
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}
std::string format(const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return buf;
}
std::string clock(uint32_t ms) {
    uint32_t s = ms / 1000;
    if (s >= 3600) return format("%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    return format("%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}
size_t utf8Next(const std::string& s, size_t i) {
    if (i >= s.size()) return s.size();
    i++;
    while (i < s.size() && ((uint8_t)s[i] & 0xC0) == 0x80) i++;
    return i;
}
size_t utf8Prev(const std::string& s, size_t i) {
    if (i == 0) return 0;
    i--;
    while (i > 0 && ((uint8_t)s[i] & 0xC0) == 0x80) i--;
    return i;
}
uint32_t utf8At(const std::string& s, size_t i) {
    if (i >= s.size()) return 0;
    uint8_t c = s[i];
    int n = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = n == 0 ? c : c & (0x3F >> n);
    while (n-- && ++i < s.size()) cp = cp << 6 | ((uint8_t)s[i] & 0x3F);
    return cp;
}
void utf8Append(std::string& s, uint32_t cp) {
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | cp >> 6); s += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { s += (char)(0xE0 | cp >> 12); s += (char)(0x80 | (cp >> 6 & 63)); s += (char)(0x80 | (cp & 63)); }
    else { s += (char)(0xF0 | cp >> 18); s += (char)(0x80 | (cp >> 12 & 63)); s += (char)(0x80 | (cp >> 6 & 63)); s += (char)(0x80 | (cp & 63)); }
}
void utf8Truncate(std::string& s, size_t max) {
    if (s.size() <= max) return;
    while (max > 0 && ((uint8_t)s[max] & 0xC0) == 0x80) max--;
    s.resize(max);
}
std::string latin1ToUtf8(const std::string& s) {
    std::string o;
    for (uint8_t c : s) utf8Append(o, c);
    return o;
}
bool validUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        uint8_t c = s[i];
        int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || i + n >= s.size() + (n == 0)) return false;
        for (int k = 1; k <= n; k++) if (((uint8_t)s[i + k] & 0xC0) != 0x80) return false;
        i += n + 1;
    }
    return true;
}
uint32_t hash(const std::string& s) {
    uint32_t h = 2166136261u;
    for (uint8_t c : s) h = (h ^ c) * 16777619u;
    return h;
}
}
