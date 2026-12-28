// Thin wrapper around Espressif's esp_audio_codec library.
#pragma once
#include <stdint.h>
#include <functional>
#include <string>
#include "source.h"

struct Pcm { const uint8_t* data; int frames; int channels; int bits; int rate; };

class Decoder {
public:
    ~Decoder() { close(); }
    bool open(Codec codec);
    void close();
    void reset();
    // Feeds compressed bytes; calls `out` for every decoded block. False on a fatal error.
    bool feed(uint8_t* data, int n, bool last, const std::function<void(const Pcm&)>& out);
    std::string name() const;          // "HE-AAC v2"
private:
    void* _h = nullptr;
    uint8_t* _out = nullptr;
    uint32_t _cap = 0;
    Codec _codec = Codec::None;
    int _coreRate = 0, _coreChans = 0, _rate = 0, _chans = 0, _errors = 0;
};
