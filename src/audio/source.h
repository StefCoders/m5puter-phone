// Turns an audio file into a plain stream for the decoder, and reads its tags,
// length and seek positions. No hardware code, so it is tested on the PC.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <memory>
#include <string>
#include <vector>

enum class Codec : uint8_t { None, Mp3, Aac, Flac, Wav };

class FileSource {
public:
    static std::unique_ptr<FileSource> open(const std::string& fullPath, std::string& error);
    virtual ~FileSource() { if (_f) fclose(_f); }
    virtual int read(uint8_t* buf, int n);
    // Moves near `ms` and returns the position really reached, or -1.
    virtual int64_t seek(uint32_t ms);

    Codec codec = Codec::None;
    uint32_t durationMs = 0;
    std::string title, artist;
    std::vector<uint8_t> art;          // embedded cover image (JPEG/PNG), empty if none
    bool artPng = false;

protected:
    bool openMp3();
    bool openFlac();
    void openAac();
    void id3v2(uint32_t size, uint8_t version, bool unsync);
    void readPicture(uint32_t at, uint32_t len, uint8_t ver);
    static constexpr uint32_t kMaxArt = 48 * 1024;   // skip covers larger than this (RAM)
    FILE* _f = nullptr;
    uint32_t _start = 0, _end = 0;     // audio bytes
    uint8_t _head[42];                 // rebuilt FLAC header
    int _headLen = 0, _headPos = 0;
};

// iTunes-style MP4 audio. Frames come out with ADTS headers.
// Sample tables stay on the card and are read through small windows.
class M4aSource : public FileSource {
public:
    bool parse(FILE* f, uint32_t size, std::string& error);
    int read(uint8_t* buf, int n) override;
    int64_t seek(uint32_t ms) override;
private:
    struct Table {
        uint32_t at = 0, count = 0;
        uint8_t width = 4;             // bytes per number
        uint32_t base = ~0u, have = 0, win[64];
        uint32_t get(FILE* f, uint32_t i);
    };
    bool atom(uint32_t from, uint32_t end, const char* type, uint32_t& body, uint32_t& bodyEnd);
    void tags(uint32_t moov, uint32_t moovEnd);
    uint32_t sizeOf(uint32_t sample) { return _fixed ? _fixed : _stsz.get(_f, sample); }
    bool toSample(uint32_t s);
    void nextFrame();
    void header(uint32_t frameBytes);
    Table _stco, _stsz, _stsc;
    uint32_t _fixed = 0, _samples = 0, _rate = 44100;
    uint8_t _rateIdx = 4, _chans = 2;
    uint32_t _sample = 0, _chunk = 0, _inChunk = 0, _perChunk = 1, _run = 0, _off = 0;
    uint32_t _left = 0;
    uint8_t _adts[7];
    int _adtsPos = 7;
};

// Removes ICY song titles from a radio stream.
class IcyFilter {
public:
    void reset(int interval) { _every = _left = interval; _meta = -1; _text.clear(); }
    int feed(uint8_t* buf, int n);     // strips metadata in place, returns the audio bytes left
    bool takeTitle(std::string& out);  // true once after each change
private:
    int _every = 0, _left = 0, _meta = -1;
    std::string _text, _title;
    bool _new = false;
};
