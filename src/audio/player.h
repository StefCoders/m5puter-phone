// Playback engine: MP3, AAC-LC, HE-AAC v1/v2, FLAC and WAV, from files or streams.
#pragma once
#include <stdint.h>
#include <string>

namespace player {
enum State { Stopped, Connecting, Playing, Paused, Failed };
struct Status {
    State state = Stopped;
    uint32_t positionMs = 0, durationMs = 0;
    std::string title, artist;       // tags, or the stream's current song
    std::string codec;               // "HE-AAC v2 44.1 kHz"
    std::string error;
    uint32_t endedCount = 0;         // goes up when a file plays to its end
    bool stream = false;
};
void begin();
void tick();
void playFile(const std::string& path);
void playUrl(const std::string& url);
void stop();
void pause(bool on);
void seekBy(int deltaMs);            // files only
void sleepIn(int minutes);          // stop playback after N minutes (0 cancels)
int sleepLeft();                    // seconds left on the sleep timer, 0 if off
int cycleSleep();                   // off->15->30->45->60->90->off; returns the new minutes
// The current track's embedded cover (offline files only). Holds a lock while
// you draw, so call unlockArt() straight after. Returns false if there's none.
bool lockArt(const uint8_t*& data, size_t& len, bool& png);
void unlockArt();
void setVolume(int v);               // 0-20
void beep(int freq = 2100, int ms = 90);   // a short tone through the speaker
Status status();
}
