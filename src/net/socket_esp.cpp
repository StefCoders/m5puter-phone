#ifdef ESP_PLATFORM
#include "http.h"
#include "wifi.h"
#include "tlsgate.h"
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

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
}

class EspSocket : public Socket {
    std::unique_ptr<NetworkClient> _c;
    bool _tlsHeld = false;
    void release() { if (_tlsHeld) { net::tlsGive(); _tlsHeld = false; } }
public:
    ~EspSocket() override { if (_c) _c->stop(); _c.reset(); release(); }
    bool connect(const std::string& host, int port, bool tls) override {
        if (tls) {
            if (!net::tlsTake(10000)) return false; // the single TLS slot is busy
            _tlsHeld = true;
            auto* s = new NetworkClientSecure;
            s->setCACertBundle(kBundle, kBundleEnd - kBundle);
            s->setHandshakeTimeout(12);
            _c.reset(s);
        } else _c.reset(new NetworkClient);
        if (!_c->connect(host.c_str(), port, 10000)) { _c.reset(); release(); return false; }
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
    void close() override { if (_c) { _c->stop(); _c.reset(); } release(); }
};
std::unique_ptr<Socket> Socket::create() { return std::unique_ptr<Socket>(new EspSocket); }
#endif
