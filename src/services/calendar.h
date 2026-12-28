// Upcoming events from calendar links and from .ics files in /calendar.
#pragma once
#include <string>
#include <vector>
#include "ics.h"

namespace calendar {
void begin();                              // loads the events saved last time
void refresh(bool quiet);
bool refreshing();
void maybeRefresh();                       // when older than three hours
const std::vector<Event>& events();
const Event* nextEvent(int64_t now);       // the next timed event within a day
int version();
bool configured();
std::string lastError();
int64_t updatedAt();
}
