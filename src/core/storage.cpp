#include "storage.h"
#include "util.h"
#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

namespace storage {
static std::string root, statusStr;
static bool busyFlag = false;
static bool card = false;
void setStatus(const std::string& s) { statusStr = s; }
std::string status() { return statusStr; }

void setRoot(const std::string& r, bool c) { root = r; card = c; }
bool onCard() { return card; }
bool available() { return !root.empty() && !busyFlag; }
void setBusy(bool b) { busyFlag = b; }
bool busy() { return busyFlag; }
std::string path(const std::string& p) { return root + p; }

bool exists(const std::string& p) { struct stat st; return available() && stat(path(p).c_str(), &st) == 0; }
void makeDirs(const std::string& p) {
    if (!available()) return;
    for (size_t i = 1; i <= p.size(); i++)
        if (i == p.size() || p[i] == '/') mkdir(path(p.substr(0, i)).c_str(), 0777);
}
bool readAll(const std::string& p, std::string& out, size_t maxBytes) {
    out.clear();
    if (!available()) return false;
    FILE* f = fopen(path(p).c_str(), "rb");
    if (!f) return false;
    char buf[512];
    size_t n;
    while (out.size() < maxBytes && (n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    if (out.size() > maxBytes) out.resize(maxBytes);
    return true;
}
bool writeAll(const std::string& p, const std::string& data) {
    if (!available()) return false;
    size_t slash = p.rfind('/');
    if (slash != std::string::npos && slash > 0) makeDirs(p.substr(0, slash));
    // Write beside the target first, so losing power never leaves half a file.
    std::string dst = path(p), tmp = dst + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fclose(f) == 0 && ok;
    if (!ok) { unlink(tmp.c_str()); return false; }
    unlink(dst.c_str());                 // FAT cannot rename over an existing file
    return ::rename(tmp.c_str(), dst.c_str()) == 0;
}
void eachLine(const std::string& p, const std::function<void(const std::string&)>& fn) {
    if (!available()) return;
    FILE* f = fopen(path(p).c_str(), "rb");
    if (!f) { f = fopen((path(p) + ".tmp").c_str(), "rb"); }   // interrupted save
    if (!f) return;
    std::string line;
    char buf[256];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        for (size_t i = 0; i < n; i++) {
            if (buf[i] == '\n') { fn(line); line.clear(); }
            else if (buf[i] != '\r' && line.size() < 1024) line += buf[i];
        }
    if (!line.empty()) fn(line);
    fclose(f);
}
bool remove(const std::string& p) { return available() && ::remove(path(p).c_str()) == 0; }   // file or empty dir
bool rename(const std::string& from, const std::string& to) {
    if (!available()) return false;
    ::unlink(path(to).c_str());          // FAT cannot rename onto an existing name
    return ::rename(path(from).c_str(), path(to).c_str()) == 0;
}
int64_t size(const std::string& p) {
    struct stat st;
    if (!available() || stat(path(p).c_str(), &st) != 0) return -1;
    return (int64_t)st.st_size;
}
std::vector<Entry> list(const std::string& p, size_t maxEntries) {
    std::vector<Entry> out;
    if (!available()) return out;
    DIR* d = opendir(path(p).c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        if (out.size() >= maxEntries) break;
        out.push_back({e->d_name, e->d_type == DT_DIR});
    }
    closedir(d);
    return out;
}
}
