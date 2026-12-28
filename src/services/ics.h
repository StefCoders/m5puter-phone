// Streaming iCalendar reader. It never holds the file in memory, so calendars
// of any size work; only events inside the requested window are kept.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "../core/tz.h"

struct Event {
    int64_t start = 0, end = 0;       // UTC; for all-day events, midnight local time
    bool allDay = false;
    uint8_t source = 0;
    std::string title, place;
};

class IcsReader {
public:
    IcsReader(int64_t from, int64_t to, uint8_t source, size_t maxEvents = 150);
    void feed(const char* data, size_t n);
    std::vector<Event> finish();       // sorted by start
    bool sawCalendar() const { return _cal; }

private:
    struct When { Civil c; int64_t utc = 0; bool date = false; bool ok = false; };
    void line();
    void property(const std::string& name, const std::string& params, const std::string& value);
    When parseWhen(const std::string& params, const std::string& v) const;
    void endEvent();
    void add(int64_t start, uint32_t uid);

    struct Item { Event e; uint32_t uid; bool overridden; };
    int64_t _from, _to;
    uint8_t _src;
    size_t _max;
    bool _cal = false, _in = false;
    int _skip = 0;                     // nested VALARM and friends
    std::string _line, _calZone;
    bool _eol = false;
    // event being read
    When _start, _end;
    int64_t _dur = -1;
    bool _cancelled = false;
    std::string _title, _place, _rrule, _uid;
    const char* _zone = nullptr;
    int64_t _recId = 0;
    bool _hasRec = false;
    std::vector<int64_t> _ex, _rdates;
    std::vector<Item> _items;
    std::vector<std::pair<uint32_t, int64_t>> _overrides;
};
