#include "tz.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace tz {
const char* const kDays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const kDaysLong[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
const char* const kMonthsLong[12] = {"January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December"};

int64_t daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = y - era * 400;
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}
Civil civilFromDays(int64_t z) {
    Civil c;
    c.weekday = (int)(((z % 7) + 11) % 7);
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = z - era * 146097;
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    c.day = doy - (153 * mp + 2) / 5 + 1;
    c.month = mp < 10 ? mp + 3 : mp - 9;
    c.year = (int)(yoe + era * 400) + (c.month <= 2);
    return c;
}
int64_t secondsOf(const Civil& c) { return daysFromCivil(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.min * 60 + c.sec; }
Civil civilOf(int64_t s) {
    int64_t d = s >= 0 ? s / 86400 : (s - 86399) / 86400;
    int r = (int)(s - d * 86400);
    Civil c = civilFromDays(d);
    c.hour = r / 3600; c.min = r / 60 % 60; c.sec = r % 60;
    return c;
}
int daysInMonth(int y, int m) {
    static const uint8_t n[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}

#define UKT "GMT0BST,M3.5.0/1,M10.5.0"
#define CET "CET-1CEST,M3.5.0,M10.5.0/3"
#define EET "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define ET  "EST5EDT,M3.2.0,M11.1.0"
#define CT  "CST6CDT,M3.2.0,M11.1.0"
#define MT  "MST7MDT,M3.2.0,M11.1.0"
#define PT  "PST8PDT,M3.2.0,M11.1.0"

static const ZoneInfo kZones[] = {
    {"Europe/London", UKT}, {"Europe/Bucharest", EET}, {"Europe/Dublin", UKT}, {"Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0"},
    {"Europe/Paris", CET}, {"Europe/Berlin", CET}, {"Europe/Madrid", CET}, {"Europe/Rome", CET},
    {"Europe/Amsterdam", CET}, {"Europe/Athens", EET}, {"Europe/Kyiv", EET}, {"Europe/Istanbul", "<+03>-3"},
    {"America/New_York", ET}, {"America/Chicago", CT}, {"America/Denver", MT}, {"America/Phoenix", "MST7"},
    {"America/Los_Angeles", PT}, {"America/Sao_Paulo", "<-03>3"}, {"Asia/Dubai", "<+04>-4"},
    {"Asia/Kolkata", "IST-5:30"}, {"Asia/Shanghai", "CST-8"}, {"Asia/Singapore", "<+08>-8"}, {"Asia/Tokyo", "JST-9"},
    {"Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"}, {"Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"}, {"UTC", "UTC0"},
};
// Extra names that turn up as TZID in calendar files (mostly from Outlook).
static const ZoneInfo kAliases[] = {
    {"GMT Standard Time", UKT}, {"Greenwich Standard Time", "GMT0"}, {"GTB Standard Time", EET}, {"E. Europe Standard Time", EET},
    {"FLE Standard Time", EET}, {"W. Europe Standard Time", CET}, {"Romance Standard Time", CET}, {"Central European Standard Time", CET},
    {"Central Europe Standard Time", CET}, {"Eastern Standard Time", ET}, {"Central Standard Time", CT}, {"Mountain Standard Time", MT},
    {"Pacific Standard Time", PT}, {"India Standard Time", "IST-5:30"}, {"China Standard Time", "CST-8"}, {"Tokyo Standard Time", "JST-9"},
    {"AUS Eastern Standard Time", "AEST-10AEDT,M10.1.0,M4.1.0/3"}, {"Etc/UTC", "UTC0"}, {"GMT", "GMT0"}, {"Etc/GMT", "GMT0"}, {"Europe/Belfast", UKT},
    {"Europe/Brussels", CET}, {"Europe/Vienna", CET}, {"Europe/Zurich", CET}, {"Europe/Warsaw", CET}, {"Europe/Prague", CET},
    {"Europe/Budapest", CET}, {"Europe/Stockholm", CET}, {"Europe/Oslo", CET}, {"Europe/Copenhagen", CET}, {"Europe/Belgrade", CET},
    {"Europe/Chisinau", "EET-2EEST,M3.5.0,M10.5.0/3"}, {"Europe/Sofia", EET}, {"Europe/Helsinki", EET}, {"Europe/Kiev", EET},
    {"Europe/Vilnius", EET}, {"Europe/Riga", EET}, {"Europe/Tallinn", EET}, {"Europe/Moscow", "MSK-3"}, {"America/Toronto", ET}, {"Asia/Hong_Kong", "HKT-8"},
    {"Asia/Calcutta", "IST-5:30"}, {"Australia/Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
};

const ZoneInfo* zones(int& n) { n = sizeof kZones / sizeof *kZones; return kZones; }
const char* posixFor(const std::string& name) {
    for (auto& z : kZones) if (name == z.name) return z.posix;
    for (auto& z : kAliases) if (name == z.name) return z.posix;
    return nullptr;
}

// ---- POSIX TZ strings ------------------------------------------------------
struct Rule { int m = 0, w = 0, d = 0, time = 7200; };
struct Posix { int std = 0, dst = 0; bool hasDst = false; Rule start, end; };

static const char* skipName(const char* p) {
    if (*p == '<') { while (*p && *p != '>') p++; return *p ? p + 1 : p; }
    while (isalpha((uint8_t)*p)) p++;
    return p;
}
static const char* readTime(const char* p, int& out) {
    int sign = 1, v[3] = {0, 0, 0};
    if (*p == '-') { sign = -1; p++; } else if (*p == '+') p++;
    for (int i = 0; i < 3; i++) {
        while (isdigit((uint8_t)*p)) v[i] = v[i] * 10 + *p++ - '0';
        if (*p != ':') break;
        p++;
    }
    out = sign * (v[0] * 3600 + v[1] * 60 + v[2]);
    return p;
}
static const char* readRule(const char* p, Rule& r) {
    if (*p == ',') p++;
    if (*p == 'M') p++;
    r.m = strtol(p, (char**)&p, 10); if (*p == '.') p++;
    r.w = strtol(p, (char**)&p, 10); if (*p == '.') p++;
    r.d = strtol(p, (char**)&p, 10);
    if (*p == '/') p = readTime(p + 1, r.time);
    return p;
}
static Posix parse(const char* p) {
    Posix z;
    int t = 0;
    p = readTime(skipName(p), t);
    z.std = -t;
    if (*p && *p != ',') {
        p = skipName(p);
        z.dst = z.std + 3600;
        if (*p && *p != ',') { p = readTime(p, t); z.dst = -t; }
        if (*p == ',') { z.hasDst = true; p = readRule(p, z.start); readRule(p, z.end); }
    }
    return z;
}
static int64_t ruleSeconds(const Rule& r, int year) {   // in local wall time
    int64_t first = daysFromCivil(year, r.m, 1);
    int day = 1 + (r.d - civilFromDays(first).weekday + 7) % 7 + (r.w - 1) * 7;
    while (day > daysInMonth(year, r.m)) day -= 7;
    return (first + day - 1) * 86400 + r.time;
}
static int offset(const Posix& z, int64_t utc) {
    if (!z.hasDst) return z.std;
    int year = civilOf(utc + z.std).year;
    int64_t a = ruleSeconds(z.start, year) - z.std, b = ruleSeconds(z.end, year) - z.dst;
    bool dst = a < b ? (utc >= a && utc < b) : !(utc >= b && utc < a);
    return dst ? z.dst : z.std;
}
int offsetAt(const char* posix, int64_t utc) { return offset(parse(posix), utc); }
int64_t toUtc(const char* posix, const Civil& c) {
    Posix z = parse(posix);
    int64_t s = secondsOf(c);
    int64_t u = s - offset(z, s - z.std);
    return s - offset(z, u);
}

static const char* localPosix = UKT;
void setLocal(const std::string& name) { if (const char* p = posixFor(name)) localPosix = p; }
const char* local() { return localPosix; }
Civil toLocal(int64_t utc) { return civilOf(utc + offsetAt(localPosix, utc)); }
}
