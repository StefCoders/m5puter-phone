// Files live on the microSD card, or in the chip's own flash when there is no
// card. Plain stdio is used everywhere; these helpers only add the mount point.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace storage {
bool begin();
bool onCard();
bool available();
void setBusy(bool b);   // true hands the card to USB mass storage; firmware access is blocked
bool busy();
void setRoot(const std::string& r, bool card);
void setStatus(const std::string& s);
std::string status();            // human-readable storage state, for the About screen
std::string path(const std::string& p);               // "/Notes" -> "/sd/Notes"

bool exists(const std::string& p);
void makeDirs(const std::string& p);
bool readAll(const std::string& p, std::string& out, size_t maxBytes);
bool writeAll(const std::string& p, const std::string& data);   // via a temporary file
void eachLine(const std::string& p, const std::function<void(const std::string&)>& fn);
bool remove(const std::string& p);
bool rename(const std::string& from, const std::string& to);
int64_t size(const std::string& p);                    // bytes, or -1 if missing
struct Entry { std::string name; bool dir; };
std::vector<Entry> list(const std::string& p, size_t maxEntries);
}
