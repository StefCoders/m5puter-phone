#include "stations.h"
#include "../core/storage.h"
#include "../core/util.h"

namespace stations {
static const char* kFile = "/Music/_radio/webradio.cfg";
static std::vector<Station> list;
std::vector<Station>& all() { return list; }
void load() {
    list.clear();
    storage::eachLine(kFile, [](const std::string& raw) {
        std::string l = util::trim(raw);
        if (l.empty() || list.size() >= 60) return;
        size_t bar = l.find('|');
        if (bar == std::string::npos) list.push_back({nameFromUrl(l), l});
        else list.push_back({l.substr(0, bar), util::trim(l.substr(bar + 1))});
    });
    if (list.empty() && !storage::exists(kFile))
        list = {{"Groove Salad 64k", "http://ice1.somafm.com/groovesalad-64-aac"},
                {"Groove Salad 128k", "http://ice1.somafm.com/groovesalad-128-aac"},
                {"cliqhop idm", "http://ice1.somafm.com/cliqhop-128-aac"},
                {"SF 10-33 (MP3)", "http://ice1.somafm.com/sf1033-128-mp3"}};
}
void save() {
    std::string o;
    for (auto& s : list) o += s.name + "|" + s.url + "\n";
    storage::writeAll(kFile, o);
}
std::string nameFromUrl(const std::string& u) {
    size_t a = u.find("://");
    a = a == std::string::npos ? 0 : a + 3;
    std::string h = u.substr(a, u.find_first_of(":/", a) - a);
    if (util::startsWith(h, "www.")) h = h.substr(4);
    return h.empty() ? "Radio" : h;
}
}
