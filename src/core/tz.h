// Calendar maths and time zones, independent of the C library's global TZ.
#pragma once
#include <stdint.h>
#include <string>

struct Civil {
    int year = 1970, month = 1, day = 1, hour = 0, min = 0, sec = 0;
    int weekday = 4;       // 0 = Sunday
};

namespace tz {
int64_t daysFromCivil(int y, int m, int d);          // days since 1970-01-01
Civil civilFromDays(int64_t days);
int64_t secondsOf(const Civil& c);                   // as if UTC
Civil civilOf(int64_t seconds);
int daysInMonth(int y, int m);

struct ZoneInfo { const char* name; const char* posix; };
const ZoneInfo* zones(int& count);                   // zones offered in Settings
const char* posixFor(const std::string& name);       // IANA or Windows name, nullptr if unknown

int offsetAt(const char* posix, int64_t utc);        // seconds east of UTC
int64_t toUtc(const char* posix, const Civil& local);

void setLocal(const std::string& zoneName);
const char* local();
Civil toLocal(int64_t utc);

extern const char* const kDays[7];
extern const char* const kDaysLong[7];
extern const char* const kMonths[12];
extern const char* const kMonthsLong[12];
}
