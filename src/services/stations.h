// Saved radio stations, one "name|url" per line in /Music/_radio/webradio.cfg
// (the same file that Broken Signal used).
#pragma once
#include <string>
#include <vector>

struct Station { std::string name, url; };

namespace stations {
void load();
std::vector<Station>& all();
void save();
std::string nameFromUrl(const std::string& url);
}
