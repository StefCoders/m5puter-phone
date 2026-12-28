#include "settings.h"
#include "storage.h"
#include "util.h"
#include "../hal/hal.h"
#include <map>
#include <stdlib.h>

namespace settings {
static const char* kFile = "/phone/settings.txt";
static std::map<std::string, std::string> values;
static uint32_t dirtyAt = 0;

void load() {
    values.clear();
    storage::eachLine(kFile, [](const std::string& raw) {
        std::string l = util::trim(raw);
        size_t eq = l.find('=');
        if (l.empty() || l[0] == '#' || eq == std::string::npos) return;
        values[util::trim(l.substr(0, eq))] = util::trim(l.substr(eq + 1));
    });
}
void flush() {
    if (!dirtyAt) return;
    dirtyAt = 0;
    std::string out = "# m5puter settings. Safe to edit on a computer.\n"
                      "# Useful keys: ics1, ics2, ics3 (calendar links), discord_token, timezone\n";
    for (auto& kv : values) out += kv.first + "=" + kv.second + "\n";
    storage::writeAll(kFile, out);
}
void tick() { if (dirtyAt && hal::ms() - dirtyAt > 3000) flush(); }
std::string get(const char* k, const char* fb) { auto it = values.find(k); return it == values.end() ? fb : it->second; }
int getInt(const char* k, int fb) { auto it = values.find(k); return it == values.end() || it->second.empty() ? fb : atoi(it->second.c_str()); }
void set(const char* k, const std::string& v) {
    auto it = values.find(k);
    if (it != values.end() && it->second == v) return;
    values[k] = v;
    dirtyAt = hal::ms() | 1;
}
void setInt(const char* k, int v) { set(k, std::to_string(v)); }
}
