#include "calendar.h"
#include "../core/settings.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../net/http.h"
#include "../net/jobs.h"
#include "../net/wifi.h"
#include <algorithm>
#include <memory>
#include <stdlib.h>

namespace calendar {
static const char* kCache = "/phone/calendar.tsv";
static constexpr size_t kMax = 100;
static std::vector<Event> list;
static bool working = false;
static int ver = 0;
static std::string error;
static int64_t updated = 0;
static uint32_t triedAt = 0;

const std::vector<Event>& events() { return list; }
bool refreshing() { return working; }
int version() { return ver; }
std::string lastError() { return error; }
int64_t updatedAt() { return updated; }

static std::vector<std::string> links() {
    std::vector<std::string> v;
    for (auto k : {"ics1", "ics2", "ics3"}) v.push_back(settings::get(k));
    return v;
}
static std::vector<std::string> localFiles() {
    std::vector<std::string> v;
    for (auto& e : storage::list("/calendar", 50)) if (!e.dir && util::endsWithNoCase(e.name, ".ics")) v.push_back("/calendar/" + e.name);
    return v;
}
bool configured() { for (auto& l : links()) if (!l.empty()) return true; return !localFiles().empty(); }

static void save() {
    std::string o = "#" + std::to_string((long long)updated) + "\n";
    for (auto& e : list) {
        auto clean = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n') c = ' '; return s; };
        o += std::to_string((long long)e.start) + "\t" + std::to_string((long long)e.end) + "\t" + (e.allDay ? "1" : "0") + "\t" +
             std::to_string(e.source) + "\t" + clean(e.title) + "\t" + clean(e.place) + "\n";
    }
    storage::writeAll(kCache, o);
}
void begin() {
    list.clear();
    storage::eachLine(kCache, [](const std::string& l) {
        if (l.empty()) return;
        if (l[0] == '#') { updated = atoll(l.c_str() + 1); return; }
        std::string f[6];
        int n = 0;
        for (char c : l) { if (c == '\t' && n < 5) n++; else f[n] += c; }
        if (n < 5) return;
        Event e;
        e.start = atoll(f[0].c_str()); e.end = atoll(f[1].c_str()); e.allDay = f[2] == "1"; e.source = atoi(f[3].c_str()); e.title = f[4]; e.place = f[5];
        list.push_back(e);
    });
}
void refresh(bool quiet) {
    if (working) return;
    struct Result { std::vector<Event> events; std::string error; int64_t at = 0; };
    auto r = std::make_shared<Result>();
    auto urls = links();
    bool net = false;
    for (auto& u : urls) net |= !u.empty();
    if (!configured()) return;
    if (net && !wifi::hasSaved()) { if (!quiet) error = "Connect to Wi-Fi first"; ver++; return; }
    working = true; error.clear(); ver++; triedAt = hal::ms() | 1;
    jobs::run([=] {
        if (net && !wifi::ensure()) { r->error = "Could not connect to Wi-Fi"; return; }
        int64_t now = hal::epoch();
        if (!now) { r->error = "The clock is not set yet. Connect to Wi-Fi once."; return; }
        int64_t from = now - 31 * 86400, to = now + 92 * 86400;
        auto take = [&](IcsReader& rd) {
            for (auto& e : rd.finish()) r->events.push_back(std::move(e));
        };
        for (size_t i = 0; i < urls.size(); i++) {
            std::string u = util::trim(urls[i]);
            if (u.empty()) continue;
            if (util::startsWith(u, "webcal://")) u = "https://" + u.substr(9);
            Http h;
            IcsReader rd(from, to, i, kMax);
            if (!h.get(u)) { r->error = "Calendar " + std::to_string(i + 1) + ": " + h.error(); return; }
            char buf[1024];
            int n;
            while ((n = h.read(buf, sizeof buf)) > 0) rd.feed(buf, n);
            if (n < 0) { r->error = "Calendar " + std::to_string(i + 1) + ": download was cut short"; return; }
            if (!rd.sawCalendar()) { r->error = "Calendar " + std::to_string(i + 1) + ": that link is not an ICS file"; return; }
            take(rd);
        }
        for (auto& p : localFiles()) {
            FILE* f = fopen(storage::path(p).c_str(), "rb");
            if (!f) continue;
            IcsReader rd(from, to, 3, kMax);
            char buf[1024];
            size_t n;
            while ((n = fread(buf, 1, sizeof buf, f)) > 0) rd.feed(buf, n);
            fclose(f);
            take(rd);
        }
        std::sort(r->events.begin(), r->events.end(), [](const Event& a, const Event& b) { return a.start != b.start ? a.start < b.start : a.allDay > b.allDay; });
        // Keep what is coming up; the oldest past events make room first.
        while (r->events.size() > kMax && r->events.front().end < now) r->events.erase(r->events.begin());
        if (r->events.size() > kMax) r->events.resize(kMax);
        r->events.shrink_to_fit();
        r->at = now;
    }, [=] {
        working = false; ver++;
        error = r->error;
        if (!r->error.empty()) return;     // keep showing what we had
        list = std::move(r->events);
        updated = r->at;
        save();
    });
}
void maybeRefresh() {
    int64_t now = hal::epoch();
    if (triedAt && hal::ms() - triedAt < 15 * 60000u) return;
    if (!now || now - updated > 3 * 3600) refresh(true);
}
const Event* nextEvent(int64_t now) {
    for (auto& e : list) if (!e.allDay && e.end > now && e.start < now + 86400) return &e;
    return nullptr;
}
}
