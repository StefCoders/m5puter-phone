// The music queue: the audio files of one folder, with shuffle and repeat.
#pragma once
#include <stdint.h>
#include <memory>
#include <string>
#include <vector>

// A folder listing packed into one buffer, so big folders stay affordable.
class Folder {
public:
    std::string path;
    bool truncated = false;
    int count() const { return _items.size(); }
    int dirs() const { return _dirs; }
    bool isDir(int i) const { return i < _dirs; }
    const char* name(int i) const { return _names.c_str() + _items[i]; }
    std::string fullPath(int i) const { return path + "/" + name(i); }
    static std::shared_ptr<Folder> read(const std::string& path);
    static std::shared_ptr<Folder> of(const std::vector<std::string>& files);   // absolute paths
    static bool isAudio(const std::string& name);
private:
    std::string _names;
    std::vector<uint32_t> _items;
    int _dirs = 0;
};

namespace queue {
enum Repeat { Off, One, All };
void begin();
void tick();                                   // starts the next track when one ends
void play(std::shared_ptr<Folder> f, int index);
void next(bool manual = true);
void prev();
void stop();
void release();                                // stops and frees the folder listing
void toggle();
bool active();
std::shared_ptr<Folder> folder();
int index();
Repeat repeat();
void cycleRepeat();
bool shuffle();
void toggleShuffle();
const std::vector<std::string>& recent();
std::string displayName(const std::string& path);
}
