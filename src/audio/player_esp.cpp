// One task decodes. For streams a second task keeps a buffer filled, so a slow
// network never stalls the decoder and a slow frame never stalls the network.
#ifdef ESP_PLATFORM
#include "player.h"
#include <M5Unified.h>
#include <atomic>
#include <freertos/stream_buffer.h>
#include <mutex>
#include <vector>
#include "../core/storage.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../net/http.h"
#include "../net/tlsgate.h"
#include "../net/wifi.h"
#include "decoder.h"
#include "eq.h"

namespace player {
static std::mutex mx;                      // guards st and req
static Status st;
static struct Request { std::string target; bool stream = false; } req;
static std::atomic<uint32_t> gen{0};       // changes on every play/stop
static std::atomic<bool> paused{false};
static std::atomic<int> seekDelta{0};
static TaskHandle_t taskHandle = nullptr;

// ---- speaker ---------------------------------------------------------------
// The codec chip is mono, so channels are mixed here and the buffers halve.
static constexpr int kPcm = 1024, kBufs = 3;
static uint32_t gSleepAt = 0;          // hal::ms() deadline for the sleep timer, 0 = off
static std::mutex artMx;               // guards the current track's cover image
static std::vector<uint8_t> gArt;
static bool gArtPng = false;
static void setArt(std::vector<uint8_t>&& a, bool png) { std::lock_guard<std::mutex> l(artMx); gArt = std::move(a); gArtPng = png; }
static void clearArt() { std::lock_guard<std::mutex> l(artMx); gArt.clear(); }
static int16_t* pcm[kBufs];
static int which = 0, filled = 0, spkRate = 0;
static std::atomic<bool> spkOn{false};
static std::atomic<uint32_t> spkIdle{0};
static std::atomic<int> vol{128};

static void speakerOn(int rate) {
    int hw = rate >= 32000 ? rate : 48000;
    if (spkOn && spkRate == hw) return;
    hal::I2cGuard g;
    if (spkOn) { M5.Speaker.end(); }
    auto c = M5.Speaker.config();
    c.sample_rate = hw;
    c.task_priority = 4;
    c.dma_buf_len = 256;
    c.dma_buf_count = 6;
    M5.Speaker.config(c);
    M5.Speaker.begin();
    M5.Speaker.setVolume(vol);
    spkRate = hw;
    spkOn = true;
}
static void speakerOff() {
    hal::I2cGuard g;
    spkOn = false;                         // first, so a new track waits and starts it again
    M5.Speaker.end();
    // Power down the ES8311 output stage and its analog supplies.
    M5.In_I2C.writeRegister8(0x18, 0x32, 0x00, 400000);
    M5.In_I2C.writeRegister8(0x18, 0x12, 0x02, 400000);
    M5.In_I2C.writeRegister8(0x18, 0x0D, 0xFC, 400000);
}
static void flushPcm(int rate) {
    if (!filled) return;
    eq::process(pcm[which], filled, rate);
    speakerOn(rate);
    M5.Speaker.playRaw(pcm[which], filled, rate, false, 1, 0);     // waits while two are queued
    which = (which + 1) % kBufs;
    filled = 0;
}
static void emit(const Pcm& p) {
    const int by = p.bits / 8;
    const uint8_t* s = p.data;
    for (int i = 0; i < p.frames; i++) {
        int32_t sum = 0;
        for (int c = 0; c < p.channels; c++, s += by)
            sum += by == 2 ? *(const int16_t*)s : by == 3 ? (int16_t)(s[1] | s[2] << 8) : by == 4 ? (int16_t)(s[2] | s[3] << 8) : (s[0] - 128) << 8;
        pcm[which][filled++] = p.channels > 1 ? sum / p.channels : sum;
        if (filled == kPcm) flushPcm(p.rate);
    }
}

// ---- network reader --------------------------------------------------------
struct Net {
    uint32_t gen;
    std::string url;
    StreamBufferHandle_t ring;
    std::atomic<int> codec{0};             // Codec, 0 = not known yet
    std::atomic<bool> cancel{false}, ended{false}, gone{false};
    std::string error;
};
static bool wanted(uint32_t g) { return gen == g; }
static std::string firstLink(const std::string& body) {     // M3U or PLS
    std::string line;
    for (size_t i = 0; i <= body.size(); i++) {
        if (i < body.size() && body[i] != '\n') { line += body[i]; continue; }
        std::string l = util::trim(line);
        line.clear();
        if (util::startsWith(util::lower(l.substr(0, 4)), "file")) { size_t e = l.find('='); if (e != std::string::npos) l = l.substr(e + 1); }
        if (util::startsWith(l, "http://") || util::startsWith(l, "https://")) return l;
    }
    return "";
}
static bool alive(Net* n) { return gen == n->gen && !n->cancel; }
static void netTask(void* arg) {
    Net* n = (Net*)arg;
    {
        Http http;
        IcyFilter icy;
        std::string url = n->url;
        uint8_t buf[1024];
        int fails = 0, lists = 0;
        bool yielding = false;
        while (alive(n) && fails < 6) {
            if (fails) vTaskDelay(pdMS_TO_TICKS(500 << (fails < 5 ? fails : 5)));
            if (!alive(n)) break;
            // Let a foreground TLS request (messaging) take the single TLS slot
            // before we grab it back for the stream.
            while (alive(n) && net::gTlsWaiters.load() > 0) vTaskDelay(pdMS_TO_TICKS(50));
            if (!alive(n)) break;
            if (!wifi::ensure()) { n->error = "Could not connect to Wi-Fi"; fails += 2; continue; }
            http.close();
            if (!http.get(url, {{"Icy-MetaData", "1"}})) {
                n->error = "Station: " + http.error();
                if (http.status() >= 400 && http.status() < 500) break;
                fails++;
                continue;
            }
            std::string type = util::lower(http.header("Content-Type")), path = util::lower(url.substr(0, url.find('?')));
            bool pls = type.find("mpegurl") != std::string::npos || type.find("scpls") != std::string::npos
                    || util::endsWithNoCase(path, ".m3u") || util::endsWithNoCase(path, ".pls") || util::endsWithNoCase(path, ".m3u8");
            if (pls) {
                std::string body;
                http.readAll(body, 8192);
                if (body.find("#EXT-X-") != std::string::npos) { n->error = "HLS streams (.m3u8) are not supported"; break; }
                std::string next = firstLink(body);
                if (next.empty() || ++lists > 3) { n->error = "The playlist has no usable link"; break; }
                url = next;
                continue;
            }
            if (type.find("ogg") != std::string::npos || type.find("text/html") != std::string::npos) { n->error = "This link is not an MP3 or AAC stream"; break; }
            if (type.find("aac") != std::string::npos) n->codec = (int)Codec::Aac;
            else if (type.find("mpeg") != std::string::npos || type.find("mp3") != std::string::npos) n->codec = (int)Codec::Mp3;
            else if (type.find("flac") != std::string::npos) n->codec = (int)Codec::Flac;
            icy.reset(atoi(http.header("icy-metaint").c_str()));
            int r;
            bool https = util::startsWith(url, "https://");
            while (alive(n) && (r = http.read((char*)buf, sizeof buf)) > 0) {
                fails = 0;
                // An HTTPS stream holds the one TLS slot; drop it the instant
                // messaging needs it, then reconnect once it's done.
                if (https && net::gTlsWaiters.load() > 0) { yielding = true; break; }
                int k = icy.feed(buf, r), done = 0;
                if (!n->codec && k > 2) n->codec = (int)(buf[0] == 0xFF && (buf[1] & 0xF6) == 0xF0 ? Codec::Aac : Codec::Mp3);
                while (done < k && alive(n)) done += xStreamBufferSend(n->ring, buf + done, k - done, pdMS_TO_TICKS(100));
                std::string t;
                if (icy.takeTitle(t)) {
                    std::lock_guard<std::mutex> l(mx);
                    if (alive(n)) {
                        size_t d = t.find(" - ");
                        st.artist = d == std::string::npos ? "" : t.substr(0, d);
                        st.title = d == std::string::npos ? t : t.substr(d + 3);
                    }
                }
            }
            if (!alive(n)) break;
            if (yielding) {                        // released TLS for messaging, not a real failure
                http.close();                      // frees the 32 KB mbedTLS buffers + the slot
                yielding = false;
                continue;                          // top of loop waits for messaging, then reconnects
            }
            n->error = "The station stopped sending";
            fails++;
        }
    }
    n->ended = true;
    n->gone = true;                        // last touch: the player frees n after this
    vTaskDelete(nullptr);
}

// ---- decoding --------------------------------------------------------------
static void fail(uint32_t g, const std::string& e) {
    std::lock_guard<std::mutex> l(mx);
    if (wanted(g)) { st.state = Failed; st.error = e; }
}
static void setState(uint32_t g, State s) { std::lock_guard<std::mutex> l(mx); if (wanted(g)) st.state = s; }
static std::string describe(const Decoder& d, int rate) {
    return d.name() + util::format(rate % 1000 ? " %.1f kHz" : " %.0f kHz", rate / 1000.0);
}
static const char* kNoRam = "Not enough memory for this format. Restart and try again.";

static void playFileNow(uint32_t g, const std::string& path) {
    std::string err;
    auto src = FileSource::open(path, err);
    if (!src) { fail(g, err); return; }
    setArt(std::move(src->art), src->artPng);          // embedded cover, if any
    Decoder dec;
    if (!dec.open(src->codec)) { fail(g, kNoRam); return; }
    {
        std::lock_guard<std::mutex> l(mx);
        if (!wanted(g)) return;
        st.title = src->title; st.artist = src->artist; st.durationMs = src->durationMs; st.state = Playing;
    }
    uint8_t buf[1024];
    uint64_t frames = 0;
    uint32_t base = 0, shown = 0;
    int rate = 0;
    bool any = false;
    while (wanted(g)) {
        if (paused) { vTaskDelay(pdMS_TO_TICKS(30)); continue; }
        if (int d = seekDelta.exchange(0)) {
            int64_t want = (int64_t)base + (rate ? frames * 1000 / rate : 0) + d;
            int64_t got = src->seek(want < 0 ? 0 : (uint32_t)want);
            if (got >= 0) { dec.reset(); M5.Speaker.stop(0); filled = 0; base = got; frames = 0; shown = ~0u; }
        }
        int n = src->read(buf, sizeof buf);
        if (n <= 0) break;
        bool ok = dec.feed(buf, n, false, [&](const Pcm& p) {
            if (!wanted(g)) return;
            if (rate != p.rate) {
                flushPcm(rate ? rate : p.rate);
                rate = p.rate;
                std::lock_guard<std::mutex> l(mx);
                if (wanted(g)) st.codec = describe(dec, rate);
            }
            frames += p.frames;
            any = true;
            emit(p);
        });
        if (!ok) { fail(g, any ? "Playback stopped: the file is damaged" : kNoRam); return; }
        uint32_t pos = base + (rate ? frames * 1000 / rate : 0);
        if (pos / 250 != shown / 250) { shown = pos; std::lock_guard<std::mutex> l(mx); if (wanted(g)) st.positionMs = pos; }
    }
    if (!wanted(g)) return;
    if (!any) { fail(g, "This file has no playable audio"); return; }
    flushPcm(rate);
    while (wanted(g) && M5.Speaker.isPlaying(0)) vTaskDelay(pdMS_TO_TICKS(5));
    std::lock_guard<std::mutex> l(mx);
    if (wanted(g)) { st.state = Stopped; st.endedCount++; }
}
static Codec guessStreamCodec(const std::string& url) {
    std::string p = util::lower(url.substr(0, url.find('?')));
    if (p.find("aac") != std::string::npos || util::endsWithNoCase(p, ".m4a")) return Codec::Aac;
    if (util::endsWithNoCase(p, ".flac")) return Codec::Flac;
    if (util::endsWithNoCase(p, ".wav")) return Codec::Wav;
    return Codec::Mp3;                      // by far the most common for radio
}
static void playStreamNow(uint32_t g, const std::string& url) {
    // Open the decoder BEFORE Wi-Fi/TLS runs. The codec grabs its working
    // buffers (Helix MP3 ~27 KB in several chunks, the AAC core, etc.) at open,
    // and can only get them while the heap is unfragmented. A TLS handshake
    // alone carves the heap into sub-25 KB pieces, so a decoder opened
    // afterwards starves even with 70 KB free - exactly the "plays the
    // prebuffer then no memory" failure. Guess the codec from the URL now and
    // correct it if the Content-Type disagrees.
    Decoder dec;
    Codec cc = guessStreamCodec(url);
    bool opened = dec.open(cc);

    size_t cap = 8192;                     // small, so the decoder keeps the largest heap block
    Net* n = new Net;
    n->gen = g; n->url = url;
    // HTTPS needs about 45 KB for itself, so its buffer is smaller.
    if (util::startsWith(url, "https://")) cap = 6144;
    while (!(n->ring = xStreamBufferCreate(cap, 1)) && cap > 4096) cap /= 2;
    if (!n->ring || xTaskCreatePinnedToCore(netTask, "stream", util::startsWith(url, "https://") ? 9216 : 6144, n, 2, nullptr, 0) != pdPASS) {
        if (n->ring) vStreamBufferDelete(n->ring);
        delete n;
        fail(g, kNoRam);
        return;
    }
    {
        uint8_t buf[768];
        int rate = 0;
        uint64_t frames = 0;
        bool buffering = true, confirmed = false;
        while (wanted(g)) {
            if (paused) {                  // live radio: drop what arrives meanwhile
                xStreamBufferReceive(n->ring, buf, sizeof buf, pdMS_TO_TICKS(50));
                continue;
            }
            if (!confirmed) {
                int c = n->codec.load();
                if (!c) {                      // wait until the codec is known (Content-Type / first frame)
                    if (n->ended && !xStreamBufferBytesAvailable(n->ring)) { fail(g, n->error.empty() ? "The stream ended" : n->error); break; }
                    vTaskDelay(pdMS_TO_TICKS(20));
                    continue;
                }
                if ((Codec)c != cc) {          // the guess was wrong: reopen (heap is fragmented now)
                    dec.close();
                    cc = (Codec)c;
                    opened = dec.open(cc);
                }
                confirmed = true;
                if (!opened) { fail(g, kNoRam); break; }
            }
            size_t have = xStreamBufferBytesAvailable(n->ring);
            if (buffering && have < cap / 2 && !n->ended) { vTaskDelay(pdMS_TO_TICKS(40)); continue; }
            if (!have && n->ended) { fail(g, n->error.empty() ? "The stream ended" : n->error); break; }
            if (buffering) { buffering = false; setState(g, Playing); }
            size_t k = xStreamBufferReceive(n->ring, buf, sizeof buf, pdMS_TO_TICKS(250));
            if (!k) { buffering = true; if (rate) flushPcm(rate); setState(g, Connecting); continue; }
            bool ok = dec.feed(buf, k, false, [&](const Pcm& p) {
                if (!wanted(g)) return;
                if (rate != p.rate) {
                    flushPcm(rate ? rate : p.rate);
                    rate = p.rate;
                    std::lock_guard<std::mutex> l(mx);
                    if (wanted(g)) st.codec = describe(dec, rate);
                }
                frames += p.frames;
                emit(p);
            });
            if (!ok) { fail(g, rate ? "The stream is damaged" : kNoRam); break; }
            if (rate) { uint32_t pos = frames * 1000 / rate; std::lock_guard<std::mutex> l(mx); if (wanted(g)) st.positionMs = pos; }
        }
    }
    n->cancel = true;
    while (!n->gone) { xStreamBufferReset(n->ring); vTaskDelay(pdMS_TO_TICKS(20)); }
    vStreamBufferDelete(n->ring);
    delete n;
}
static void task(void*) {
    uint32_t seen = 0;
    while (true) {
        uint32_t g = gen;
        if (g == seen) { ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000)); continue; }
        seen = g;
        if (spkOn) M5.Speaker.stop(0);
        filled = 0;
        Request r;
        { std::lock_guard<std::mutex> l(mx); r = req; }
        if (r.target.empty()) continue;
        if (r.stream) playStreamNow(g, r.target);
        else playFileNow(g, r.target);
    }
}
static void request(const std::string& target, bool stream, State s) {
    if (!taskHandle) {
        for (auto& p : pcm) if (!p) p = (int16_t*)malloc(kPcm * 2);
        if (!pcm[kBufs - 1] || xTaskCreatePinnedToCore(task, "audio", 9216, nullptr, 2, &taskHandle, 1) != pdPASS) {
            std::lock_guard<std::mutex> l(mx);
            st.state = Failed; st.error = kNoRam;
            taskHandle = nullptr;
            return;
        }
    }
    {
        std::lock_guard<std::mutex> l(mx);
        uint32_t ended = st.endedCount;
        req.target = target; req.stream = stream;
        st = Status();
        st.state = s; st.stream = stream; st.endedCount = ended;
        paused = false; seekDelta = 0;
        gen++;
    }
    clearArt();                            // drop the old cover; a file will set its own
    eq::reset();
    wifi::hold(1, stream && s != Stopped);
    xTaskNotifyGive(taskHandle);
}
void begin() {}
void playFile(const std::string& p) { request(storage::path(p), false, Connecting); }
void playUrl(const std::string& u) { request(u, true, Connecting); }
void stop() { if (taskHandle) request("", false, Stopped); }
void pause(bool on) {
    std::lock_guard<std::mutex> l(mx);
    if (on && st.state == Playing) { paused = true; st.state = Paused; }
    else if (!on && st.state == Paused) { paused = false; st.state = Playing; }
}
bool lockArt(const uint8_t*& d, size_t& n, bool& png) { artMx.lock(); if (gArt.empty()) { artMx.unlock(); return false; } d = gArt.data(); n = gArt.size(); png = gArtPng; return true; }
void unlockArt() { artMx.unlock(); }
void sleepIn(int minutes) { gSleepAt = minutes > 0 ? hal::ms() + (uint32_t)minutes * 60000u : 0; }
int sleepLeft() { if (!gSleepAt) return 0; uint32_t now = hal::ms(); return now < gSleepAt ? (int)((gSleepAt - now) / 1000) : 0; }
int cycleSleep() { int m = sleepLeft() / 60; int n = m == 0 ? 15 : m <= 15 ? 30 : m <= 30 ? 45 : m <= 45 ? 60 : m <= 60 ? 90 : 0; sleepIn(n); return n; }
void seekBy(int d) { seekDelta += d; }
void setVolume(int v) { vol = v * 255 / 20; if (spkOn) M5.Speaker.setVolume(vol); }
void beep(int freq, int ms) {
    hal::I2cGuard g;
    if (!spkOn) {
        auto c = M5.Speaker.config();
        c.sample_rate = 48000; c.task_priority = 4; c.dma_buf_len = 256; c.dma_buf_count = 6;
        M5.Speaker.config(c); M5.Speaker.begin();
        spkRate = 48000; spkOn = true;
    }
    M5.Speaker.setVolume((int)vol < 60 ? 60 : (int)vol);   // audible even if music volume is low
    M5.Speaker.tone(freq, ms);
    spkIdle = 0;                                  // tick() re-arms the idle power-down
}
Status status() { std::lock_guard<std::mutex> l(mx); return st; }
void tick() {
    if (gSleepAt && hal::ms() >= gSleepAt) { gSleepAt = 0; stop(); }   // sleep timer fired
    // Let the amplifier and codec sleep after three silent seconds.
    State s;
    { std::lock_guard<std::mutex> l(mx); s = st.state; }
    if (s == Playing || s == Connecting) { spkIdle = 0; return; }
    if (s == Failed && st.stream) wifi::hold(1, false);
    if (!spkOn) return;
    if (!spkIdle) spkIdle = hal::ms() | 1;
    else if (hal::ms() - spkIdle > 3000 && !M5.Speaker.isPlaying(0)) { speakerOff(); spkIdle = 0; }
}
}
#endif
