#ifdef ESP_PLATFORM
#include "http.h"
#include "wifi.h"
#include "tlsgate.h"
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"

// Root certificates that ship with the ESP32 core.
extern const uint8_t kBundle[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t kBundleEnd[] asm("_binary_x509_crt_bundle_end");

namespace net {
    std::atomic<int> gTlsWaiters{0};
    static SemaphoreHandle_t tlsSem() {
        static SemaphoreHandle_t s = [] { auto h = xSemaphoreCreateBinary(); if (h) xSemaphoreGive(h); return h; }();
        return s;
    }
    bool tlsTake(uint32_t waitMs) {
        auto s = tlsSem();
        if (!s) return true;                       // no gate: never block the request
        gTlsWaiters.fetch_add(1);
        bool ok = xSemaphoreTake(s, pdMS_TO_TICKS(waitMs)) == pdTRUE;
        gTlsWaiters.fetch_sub(1);
        return ok;
    }
    void tlsGive() { auto s = tlsSem(); if (s) xSemaphoreGive(s); }

    // Fragmentation guard. While the network is idle we hold two contiguous
    // 16 KB blocks, so that when a TLS session is needed the space is there even
    // after a radio stream has chopped up the heap. The blocks are freed the
    // moment any connection opens (so they never starve the radio) and
    // recaptured once everything closes - right after an HTTPS stream stops, the
    // two record buffers it just freed are contiguous and get grabbed back.
    static void* gRsv[2] = { nullptr, nullptr };
    static int gBusy = 0;
    static SemaphoreHandle_t rsvMux() { static SemaphoreHandle_t m = xSemaphoreCreateMutex(); return m; }
    static void rsvGrab() { for (auto& r : gRsv) if (!r) r = heap_caps_malloc(16 * 1024, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
    static void rsvDrop() { for (auto& r : gRsv) if (r) { heap_caps_free(r); r = nullptr; } }
    void netBusy(bool on) {
        auto m = rsvMux(); if (m) xSemaphoreTake(m, portMAX_DELAY);
        if (on) { if (gBusy++ == 0) rsvDrop(); }
        else { if (--gBusy <= 0) { gBusy = 0; rsvGrab(); } }
        if (m) xSemaphoreGive(m);
    }
    void netReserveBoot() {
        auto m = rsvMux(); if (m) xSemaphoreTake(m, portMAX_DELAY);
        if (gBusy == 0) rsvGrab();
        if (m) xSemaphoreGive(m);
    }
    int tlsReservedKB() { return (gRsv[0] ? 16 : 0) + (gRsv[1] ? 16 : 0); }
    bool heapCanTls() {
        // A session needs two 16 KB record buffers plus handshake scratch. If the
        // heap can't give a block that big, don't even try - a failed mbedTLS/lwIP
        // allocation on a near-empty heap tends to abort the device, not return.
        size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        size_t total = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        return largest >= 17 * 1024 && total >= 48 * 1024;
    }
}

class EspSocket : public Socket {
    std::unique_ptr<NetworkClient> _c;
    bool _tlsHeld = false, _busy = false;
    void release() { if (_tlsHeld) { net::tlsGive(); _tlsHeld = false; } }
    void endBusy() { if (_busy) { net::netBusy(false); _busy = false; } }
public:
    ~EspSocket() override { if (_c) _c->stop(); _c.reset(); release(); endBusy(); }
    bool connect(const std::string& host, int port, bool tls) override {
        if (!_busy) { net::netBusy(true); _busy = true; }   // frees the reserved TLS blocks for this connection
        if (tls) {
            if (!net::tlsTake(10000)) { endBusy(); return false; } // the single TLS slot is busy
            _tlsHeld = true;
            if (!net::heapCanTls()) { release(); endBusy(); return false; }   // too little contiguous RAM - fail, don't crash
            auto* s = new NetworkClientSecure;
            s->setCACertBundle(kBundle, kBundleEnd - kBundle);
            s->setHandshakeTimeout(12);
            _c.reset(s);
        } else _c.reset(new NetworkClient);
        if (!_c->connect(host.c_str(), port, 10000)) { _c.reset(); release(); endBusy(); return false; }
        _c->setNoDelay(true);
        return true;
    }
    int read(char* buf, int n, int timeoutMs) override {
        if (!_c) return -1;
        for (uint32_t t = millis();;) {
            int a = _c->available();
            if (a > 0) { wifi::touch(); int r = _c->read((uint8_t*)buf, a < n ? a : n); return r > 0 ? r : -1; }
            if (!_c->connected()) return -1;
            if (millis() - t > (uint32_t)timeoutMs) return 0;
            delay(4);
        }
    }
    bool write(const char* d, size_t n) override { if (!_c) return false; wifi::touch(); return _c->write((const uint8_t*)d, n) == n; }
    bool connected() override { return _c && _c->connected(); }
    void close() override { if (_c) { _c->stop(); _c.reset(); } release(); endBusy(); }
};
std::unique_ptr<Socket> Socket::create() { return std::unique_ptr<Socket>(new EspSocket); }
#endif
