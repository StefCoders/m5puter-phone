// Stand-in for M5Unified: a speaker that consumes audio in real time and
// measures it, so the player can be tested without I2S hardware.
#pragma once
#include <Arduino.h>
#include <atomic>
#include <math.h>
struct FakeSpeaker {
    struct Cfg { int sample_rate = 48000, task_priority = 2, dma_buf_len = 256, dma_buf_count = 8; } cfg;
    std::atomic<int> queued{0};
    std::atomic<uint32_t> samples{0}, underruns{0}, rate{0};
    std::atomic<bool> on{false};
    float t440 = 0, t1000 = 0;
    uint32_t busyUntil = 0;          // when everything queued has played
    uint32_t lastLen = 0;
    Cfg config() { return cfg; }
    void config(const Cfg& c) { cfg = c; }
    void begin() { on = true; }
    void end() { on = false; busyUntil = 0; }
    void setVolume(int) {}
    void stop(int) { busyUntil = 0; }
    bool isPlaying(int) { return (int32_t)(busyUntil - millis()) > 0; }
    static float tone(const int16_t* b, int n, float f, float sr) { float w = 2 * PI * f / sr, c = 2 * cosf(w), s0, s1 = 0, s2 = 0; for (int i = 0; i < n; i++) { s0 = b[i] + c * s1 - s2; s2 = s1; s1 = s0; } return sqrtf(s1 * s1 + s2 * s2 - c * s1 * s2) * 2 / n; }
    bool playRaw(const int16_t* d, int n, int r, bool, int, int) {
        if (!on) { printf("PLAY WHILE OFF\n"); return false; }
        uint32_t ms = (uint64_t)n * 1000 / r;
        if (busyUntil && (int32_t)(busyUntil - millis()) < 0) underruns++;
        while ((int32_t)(busyUntil - millis()) > (int32_t)(2 * ms)) delay(2);
        uint32_t now = millis();
        busyUntil = ((int32_t)(busyUntil - now) > 0 ? busyUntil : now) + ms;
        samples += n; rate = r;
        if (n == 1024) { t440 = tone(d, n, 440, r); t1000 = tone(d, n, 1000, r); }
        return true;
    }
};
struct FakeI2c { void writeRegister8(int, int, int, int) {} };
struct FakeM5 { FakeSpeaker Speaker; FakeI2c In_I2C; };
extern FakeM5 M5;
