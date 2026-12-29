#include "tools.h"
#ifdef ESP_PLATFORM
#include "../core/util.h"
#include "../hal/hal.h"
#include <M5Unified.h>
#include <math.h>

// A live microphone level meter in dBFS, with a peak-hold marker. Uses the
// internal mic; shows a clear message if the board has none.
class SoundTool : public Tool {
    static const int N = 256;
    int16_t _buf[N];
    bool _on = false;
    float _db = -60, _peak = -60;
    uint32_t _peakAt = 0;
public:
    const char* name() const override { return "Sound meter"; }
    Icon icon() const override { return Icon::Volume2; }
    const char* blurb() const override { return "Live microphone level"; }
    const char* help() const override { return "Del\tBack\n"; }
    bool animating() const override { return true; }
    void open() override {
        auto mc = M5.Mic.config();
        mc.magnification = 64;             // default 16 is far too quiet - boost the gain
        mc.noise_filter_level = 0;
        mc.over_sampling = 2;
        M5.Mic.config(mc);
        _on = M5.Mic.begin();
        _db = _peak = -60; _peakAt = 0;
    }
    void close() override { if (_on) M5.Mic.end(); _on = false; }
    bool key(const Key& k) override { return k.code != K::Back; }
    void tick() override {
        if (!_on) return;
        if (!M5.Mic.isRecording()) {
            double sum = 0; int pk = 0;
            for (int i = 0; i < N; i++) { int v = _buf[i]; if (v < 0) v = -v; sum += (double)v * v; if (v > pk) pk = v; }
            float rms = sqrtf(sum / N);
            float db = rms > 1 ? 20.0f * log10f(rms / 32768.0f) : -60.0f;
            _db = _db * 0.6f + db * 0.4f;
            if (_db > _peak || hal::ms() - _peakAt > 1500) { _peak = _db; _peakAt = hal::ms(); }
            M5.Mic.record(_buf, N, 16000);
        }
        shell::dirty();
    }
    void draw(Gfx& g) override {
        if (!_on) { ui::empty(g, Icon::VolumeX, "No microphone", "The mic isn't available in this firmware/board."); return; }
        auto pct = [](float db) { float p = (db + 55) / 50; return p < 0 ? 0.0f : (p > 1 ? 1.0f : p); };  // -55..-5 dBFS fills the bar
        g.text(20, shell::TOP + 4, "Microphone level", Font::Small, TH.faint);
        int bx = 20, bw = 200, by = shell::TOP + 28, bh = 28;
        g.rrect(bx, by, bw, bh, 7, TH.surface);
        int w = (int)(bw * pct(_db));
        uint32_t col = _db > -6 ? TH.bad : (_db > -20 ? TH.accent : TH.good);
        if (w > 4) g.rrect(bx, by, w, bh, 7, col);
        int px = bx + (int)(bw * pct(_peak));
        g.rect(px, by - 3, 2, bh + 6, TH.text);
        g.text(bx, by + 42, util::format("%.0f dBFS", _db), Font::Bold, TH.text);
        g.text(bx, by + 42 + 20, util::format("peak %.0f", _peak), Font::Small, TH.faint);
    }
};
Tool* soundTool() { static SoundTool t; return &t; }
#else
class SoundTool : public Tool {
public:
    const char* name() const override { return "Sound meter"; }
    Icon icon() const override { return Icon::Volume2; }
    const char* blurb() const override { return "Live microphone level"; }
    bool key(const Key& k) override { return k.code != K::Back; }
    void draw(Gfx& g) override { ui::empty(g, Icon::Volume2, "Sound meter", "Runs on the device."); }
};
Tool* soundTool() { static SoundTool t; return &t; }
#endif
