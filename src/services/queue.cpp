#include "queue.h"
#include "../audio/player.h"
#include "../core/settings.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

bool Folder::isAudio(const std::string& n) {
    for (auto e : {".mp3", ".m4a", ".aac", ".flac", ".wav", ".m4b"}) if (util::endsWithNoCase(n, e)) return true;
    return false;
}
std::shared_ptr<Folder> Folder::read(const std::string& p) {
    auto f = std::make_shared<Folder>();
    f->path = p;
    std::vector<uint32_t> dirs, files;
    DIR* d = storage::available() ? opendir(storage::path(p).c_str()) : nullptr;
    if (!d) return f;
    f->_names.reserve(2048);
    while (dirent* e = readdir(d)) {
        const char* n = e->d_name;
        if (n[0] == '.' || n[0] == '_') continue;
        bool dir = e->d_type == DT_DIR;
        if (!dir && e->d_type != DT_REG) {           // the card driver did not say; ask the filesystem
            struct stat st;
            dir = stat(storage::path(p + "/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
        }
        if (!dir && !isAudio(n)) continue;
        // Growing the buffer needs a second copy for a moment: stop while there is still room.
        if (f->_names.size() + strlen(n) + 1 > f->_names.capacity() && hal::largestBlock() < f->_names.capacity() * 2 + 24000) { f->truncated = true; break; }
        (dir ? dirs : files).push_back(f->_names.size());
        f->_names.append(n, strlen(n) + 1);
    }
    closedir(d);
    const char* base = f->_names.c_str();
    auto cmp = [base](uint32_t a, uint32_t b) { return util::naturalCompare(base + a, base + b) < 0; };
    std::sort(dirs.begin(), dirs.end(), cmp);
    std::sort(files.begin(), files.end(), cmp);
    f->_dirs = dirs.size();
    f->_items = std::move(dirs);
    f->_items.insert(f->_items.end(), files.begin(), files.end());
    return f;
}
std::shared_ptr<Folder> Folder::of(const std::vector<std::string>& files) {
    auto f = std::make_shared<Folder>();
    for (auto& p : files) {
        f->_items.push_back(f->_names.size());
        f->_names.append(p.c_str() + 1, p.size());       // names are relative to an empty path
    }
    return f;
}

namespace queue {
static std::shared_ptr<Folder> cur;
static int at = -1, failures = 0;
static uint32_t seenEnd = 0;
static bool on = false;
static std::vector<std::string> recents;
static const char* kRecent = "/recent.txt";

void begin() { recents.clear(); storage::eachLine(kRecent, [](const std::string& l) { if (!l.empty() && recents.size() < 10) recents.push_back(l); }); }
const std::vector<std::string>& recent() { return recents; }
std::string displayName(const std::string& p) {
    size_t s = p.rfind('/');
    std::string n = s == std::string::npos ? p : p.substr(s + 1);
    size_t dot = n.rfind('.');
    return dot == std::string::npos ? n : n.substr(0, dot);
}
static void start(int i) {
    at = i; on = true;
    std::string p = cur->fullPath(i);
    seenEnd = player::status().endedCount;
    player::playFile(p);
    if (recents.empty() || recents[0] != p) {
        recents.erase(std::remove(recents.begin(), recents.end(), p), recents.end());
        recents.insert(recents.begin(), p);
        if (recents.size() > 10) recents.pop_back();
        std::string o;
        for (auto& r : recents) o += r + "\n";
        storage::writeAll(kRecent, o);
    }
}
void play(std::shared_ptr<Folder> f, int i) { cur = f; failures = 0; start(i); }
void next(bool manual) {
    if (!cur) return;
    int first = cur->dirs(), n = cur->count() - first;
    if (n <= 0) return;
    if (!manual && repeat() == One) { start(at); return; }
    if (shuffle() && n > 1) {
        int i;
        do i = first + rand() % n; while (i == at);
        start(i);
        return;
    }
    if (at + 1 < cur->count()) start(at + 1);
    else if (manual || repeat() == All) start(first);
    else stop();
}
void prev() {
    if (!cur) return;
    if (player::status().positionMs > 4000 || at <= cur->dirs()) start(at);
    else start(at - 1);
}
void stop() { on = false; player::stop(); }
void release() { on = false; cur.reset(); at = -1; }
void toggle() {
    auto s = player::status().state;
    if (s == player::Playing) player::pause(true);
    else if (s == player::Paused) player::pause(false);
    else if (cur && at >= 0) start(at);
}
bool active() { return on && !player::status().stream; }
std::shared_ptr<Folder> folder() { return cur; }
int index() { return at; }
Repeat repeat() { return (Repeat)settings::getInt("repeat", All); }
void cycleRepeat() { settings::setInt("repeat", (repeat() + 1) % 3); }
bool shuffle() { return settings::getInt("shuffle", 0); }
void toggleShuffle() { settings::setInt("shuffle", !shuffle()); }
void tick() {
    if (!on) return;
    auto s = player::status();
    if (s.stream) { on = false; return; }
    if (s.state == player::Playing && s.positionMs > 1000) failures = 0;
    if (s.endedCount != seenEnd) { seenEnd = s.endedCount; next(false); }
    else if (s.state == player::Failed) {
        // Skip an unreadable file, but give up if nothing in the folder plays.
        if (++failures >= 5 || repeat() == One) on = false;
        else next(false);
    }
}
}
