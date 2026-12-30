#ifdef ESP_PLATFORM
#include "ble.h"
#include "ancs.h"
#include "../hal/hal.h"
#include "../net/jobs.h"
#include "../core/util.h"
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <algorithm>
#include <atomic>
#include <mutex>

namespace ble {
static std::vector<Device> list;
static std::mutex mx;
static std::atomic<int> ver{0};
static std::atomic<bool> busy{false}, inited{false};
static std::string err;

// A rough guess at what a device is, from the advertised appearance and vendor.
static void classify(Device& d, int appearance, uint16_t company) {
    const char* v = company == 0x004C ? "Apple" : company == 0x0006 ? "Microsoft" : company == 0x0075 ? "Samsung"
                  : company == 0x00E0 ? "Google" : company == 0x0157 ? "Huawei" : company == 0x0499 ? "Ruuvi" : nullptr;
    if (v) d.vendor = v;
    int c = appearance >> 6;
    d.kind = c == 1 ? 1 : c == 7 ? 2 : (c == 8 || c == 9) ? 3 : 0;
    std::string n = util::lower(d.name);
    if (d.kind == 0) {
        if (n.find("buds") != std::string::npos || n.find("pods") != std::string::npos || n.find("headphone") != std::string::npos) d.kind = 2;
        else if (n.find("watch") != std::string::npos || n.find("band") != std::string::npos || n.find("fit") != std::string::npos) d.kind = 3;
        else if (n.find("tag") != std::string::npos || n.find("tile") != std::string::npos) d.kind = 5;
        else if (company == 0x004C) d.kind = 4;        // Apple with no name: usually a beacon/continuity advert
    }
}
void scan(int seconds) {
    if (busy.exchange(true)) return;
    ancs::suspend();                 // hand BLE over from the notifications link
    { std::lock_guard<std::mutex> l(mx); list.clear(); err.clear(); }
    ver++;
    jobs::run([seconds] {
        if (!inited) { BLEDevice::init(""); inited = true; }
        BLEScan* s = BLEDevice::getScan();
        s->setActiveScan(true);
        s->setInterval(100);
        s->setWindow(80);
        BLEScanResults* r = s->start(seconds, false);
        std::vector<Device> found;
        for (int i = 0; i < r->getCount(); i++) {
            BLEAdvertisedDevice a = r->getDevice(i);
            Device d;
            d.name = a.haveName() ? std::string(a.getName().c_str()) : "";
            util::utf8Truncate(d.name, 40);
            d.address = a.getAddress().toString().c_str();
            d.rssi = a.getRSSI();
            uint16_t company = 0;
            if (a.haveManufacturerData()) {
                std::string m = a.getManufacturerData().c_str();
                if (m.size() >= 2) company = (uint8_t)m[0] | (uint8_t)m[1] << 8;
            }
            classify(d, a.haveAppearance() ? a.getAppearance() : 0, company);
            found.push_back(std::move(d));
        }
        s->clearResults();
        std::sort(found.begin(), found.end(), [](const Device& a, const Device& b) { return a.rssi > b.rssi; });
        std::lock_guard<std::mutex> l(mx);
        list = std::move(found);
    }, [] {
        busy = false; ver++;
        // Hand the radio back so it stops drawing power.
        if (inited) { BLEDevice::deinit(false); inited = false; }
        ancs::resume();              // let the notifications link come back
    });
}
void stop() {}
void release() { if (inited && !busy) { BLEDevice::deinit(false); inited = false; } }
bool scanning() { return busy; }
const std::vector<Device>& devices() { return list; }
int version() { return ver; }
bool supported() { return true; }
std::string error() { std::lock_guard<std::mutex> l(mx); return err; }
}
#endif
