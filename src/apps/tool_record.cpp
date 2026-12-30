#include "tools.h"
#ifdef ESP_PLATFORM
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../audio/player.h"
#include <M5Unified.h>
#include <stdio.h>
#include <algorithm>

// Voice recorder: capture the mic to a 16 kHz mono WAV on the card, then play
// it back through the normal player. Recordings live in /Recordings.
class RecordTool : public Tool {
    static const int RATE = 16000, N = 512, MAX_SEC = 120;
    int16_t _buf[2][N];                 // two DMA slots, kept full so capture never stops
    int _idx = 0;
    bool _micOk = false, _recording = false;
    FILE* _f = nullptr;
    uint32_t _samples = 0;
    std::vector<storage::Entry> _files;
    List _list;

    static std::string dir() { return "/Recordings"; }

    static void w32(FILE* f, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, f); }
    static void w16(FILE* f, uint16_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; fwrite(b, 1, 2, f); }
    void header(FILE* f, uint32_t dataBytes) {
        fseek(f, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, f); w32(f, 36 + dataBytes); fwrite("WAVE", 1, 4, f);
        fwrite("fmt ", 1, 4, f); w32(f, 16); w16(f, 1); w16(f, 1);
        w32(f, RATE); w32(f, RATE * 2); w16(f, 2); w16(f, 16);
        fwrite("data", 1, 4, f); w32(f, dataBytes);
    }
    void reload() {
        _files.clear();
        for (auto& e : storage::list(dir(), 200)) if (!e.dir && util::endsWithNoCase(e.name, ".wav")) _files.push_back(e);
        std::sort(_files.begin(), _files.end(), [](auto& a, auto& b) { return a.name > b.name; });   // newest first
        _list.setCount(_files.size());
    }
    void startRec() {
        if (player::status().state == player::Playing) player::stop();
        storage::makeDirs(dir());
        std::string path = storage::path(dir() + "/" + util::format("rec_%u.wav", (unsigned)(hal::epoch() ? hal::epoch() : hal::ms())));
        _f = fopen(path.c_str(), "wb");
        if (!_f) { shell::toast("Could not open file", Icon::TriangleAlert); return; }
        header(_f, 0);
        auto mc = M5.Mic.config();
        mc.magnification = 48;             // louder captures (default 16 is very quiet)
        mc.noise_filter_level = 0;
        M5.Mic.config(mc);
        _micOk = M5.Mic.begin();
        if (!_micOk) { fclose(_f); _f = nullptr; shell::toast("No microphone", Icon::TriangleAlert); return; }
        _samples = 0; _recording = true; _idx = 0;
        // Queue BOTH slots so the mic DMA runs continuously - no dropped audio
        // between buffers (that gap is what made playback fast and choppy).
        M5.Mic.record(_buf[0], N, RATE);
        M5.Mic.record(_buf[1], N, RATE);
    }
    void stopRec() {
        _recording = false;
        M5.Mic.end();
        if (_f) { header(_f, _samples * 2); fclose(_f); _f = nullptr; }
        reload();
    }
public:
    const char* name() const override { return "Voice recorder"; }
    Icon icon() const override { return Icon::FileMusic; }
    const char* blurb() const override { return "Record from the mic"; }
    const char* help() const override { return "Enter\tRecord / stop\nSpace\tPlay\nX\tDelete\nDel\tBack\n"; }
    bool animating() const override { return _recording; }
    std::string status() const override { return _recording ? util::format("rec %us", _samples / RATE) : ""; }
    void open() override { reload(); }
    void close() override { if (_recording) stopRec(); }
    void tick() override {
        if (!_recording) return;
        // Each freed slot means the buffer we queued longest ago has filled.
        // Write it and re-queue it, keeping both slots in flight (gapless).
        while (_recording && M5.Mic.isRecording() < 2) {
            if (_f) fwrite(_buf[_idx], 2, N, _f);
            _samples += N;
            if (_samples >= (uint32_t)RATE * MAX_SEC) { stopRec(); shell::toast("Reached the length limit", Icon::Info); return; }
            M5.Mic.record(_buf[_idx], N, RATE);
            _idx ^= 1;
        }
        shell::dirty();
    }
    bool key(const Key& k) override {
        if (_recording) { if (k.code == K::Enter || k.code == K::Back) stopRec(); return true; }
        if (_list.key(k, _list.rowsIn(96))) return true;
        if (k.code == K::Enter) { startRec(); return true; }
        bool has = _list.sel >= 0 && _list.sel < (int)_files.size();
        if (k.is(' ') && has) { player::playFile(dir() + "/" + _files[_list.sel].name); return true; }
        if (k.is('x') && has) {
            int i = _list.sel;
            shell::confirm("Delete recording?", _files[i].name, "Delete", [this, i] {
                storage::remove(dir() + "/" + _files[i].name); reload();
            });
            return true;
        }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        if (_recording) {
            g.circle(120, shell::TOP + 34, 12, TH.bad);
            g.text(120, shell::TOP + 54, util::format("Recording  %u s", _samples / RATE), Font::Bold, TH.text, Align::Center);
            g.text(120, shell::TOP + 76, "Enter to stop", Font::Small, TH.faint, Align::Center);
            return;
        }
        g.text(10, shell::TOP + 2, "Recordings", Font::Small, TH.faint);
        if (_files.empty()) { ui::empty(g, Icon::FileMusic, "No recordings", "Press Enter to record from the mic."); return; }
        _list.rowH = 24;
        _list.draw(g, shell::TOP + 16, 92, [&](int i) {
            Row r; r.title = _files[i].name; r.icon = Icon::FileMusic;
            int64_t b = storage::size(dir() + "/" + _files[i].name);
            if (b > 44) r.right = util::format("%llds", (long long)((b - 44) / (RATE * 2)));
            return r;
        });
        g.text(10, Gfx::H - 12, "Enter rec  \xC2\xB7  Space play  \xC2\xB7  X delete", Font::Small, TH.faint);
    }
};
Tool* recordTool() { static RecordTool t; return &t; }
#else
class RecordTool : public Tool {
public:
    const char* name() const override { return "Voice recorder"; }
    Icon icon() const override { return Icon::FileMusic; }
    const char* blurb() const override { return "Record from the mic"; }
    bool key(const Key& k) override { return k.code != K::Back; }
    void draw(Gfx& g) override { ui::empty(g, Icon::FileMusic, "Voice recorder", "Runs on the device."); }
};
Tool* recordTool() { static RecordTool t; return &t; }
#endif
