#ifdef ESP_PLATFORM
#include "http.h"
#include "wifi.h"
#include <NetworkClient.h>
#include <NetworkClientSecure.h>

// Root certificates that ship with the ESP32 core.
extern const uint8_t kBundle[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t kBundleEnd[] asm("_binary_x509_crt_bundle_end");

class EspSocket : public Socket {
    std::unique_ptr<NetworkClient> _c;
public:
    bool connect(const std::string& host, int port, bool tls) override {
        if (tls) {
            auto* s = new NetworkClientSecure;
            s->setCACertBundle(kBundle, kBundleEnd - kBundle);
            s->setHandshakeTimeout(12);
            _c.reset(s);
        } else _c.reset(new NetworkClient);
        if (!_c->connect(host.c_str(), port, 10000)) return false;
        _c->setNoDelay(true);
        return true;
    }
    int read(char* buf, int n, int timeoutMs) override {
        for (uint32_t t = millis();;) {
            int a = _c->available();
            if (a > 0) { wifi::touch(); int r = _c->read((uint8_t*)buf, a < n ? a : n); return r > 0 ? r : -1; }
            if (!_c->connected()) return -1;
            if (millis() - t > (uint32_t)timeoutMs) return 0;
            delay(4);
        }
    }
    bool write(const char* d, size_t n) override { wifi::touch(); return _c->write((const uint8_t*)d, n) == n; }
    bool connected() override { return _c && _c->connected(); }
    void close() override { if (_c) _c->stop(); }
};
std::unique_ptr<Socket> Socket::create() { return std::unique_ptr<Socket>(new EspSocket); }
#endif
