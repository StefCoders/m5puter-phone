// A 3-band equaliser (bass, mid, treble) applied to the mono output stream.
// Plain biquads, so it is cheap and testable on a PC.
#pragma once
#include <stdint.h>

namespace eq {
void setGains(int bass, int mid, int treble);   // each -8..+8, roughly 1.5 dB per step
bool active();
void reset();                                    // clear filter history (on track change)
void process(int16_t* samples, int n, int sampleRate);
int gain(int band);                              // 0 bass, 1 mid, 2 treble
extern const char* const bandName[3];
}
