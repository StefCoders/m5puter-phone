#include "tools.h"
#ifdef ESP_PLATFORM
#include "../services/ble.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLEUtils.h>
#include <BLESecurity.h>

// A Bluetooth media remote: the Cardputer pairs as a BLE HID consumer-control
// device, so a phone/computer sees it as a little keyboard and these keys drive
// its media - play/pause, track skip, volume, mute. BLE only starts while the
// tool is open, so it never touches boot or the rest of the firmware.
namespace {
// Consumer-control report: 8 bits, one function each (bit 0 = next ... bit 6 = vol-).
const uint8_t REPORT_MAP[] = {
    0x05, 0x0C,        // Usage Page (Consumer)
    0x09, 0x01,        // Usage (Consumer Control)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,   // 8 x 1-bit
    0x09, 0xB5,        //   Scan Next Track
    0x09, 0xB6,        //   Scan Previous Track
    0x09, 0xB7,        //   Stop
    0x09, 0xCD,        //   Play/Pause
    0x09, 0xE2,        //   Mute
    0x09, 0xE9,        //   Volume Up
    0x09, 0xEA,        //   Volume Down
    0x09, 0x00,        //   (unused)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0xC0               // End Collection
};
}

class BtRemote : public Tool {
    BLEHIDDevice* _hid = nullptr;
    BLECharacteristic* _input = nullptr;
    BLEServer* _server = nullptr;
    volatile bool _conn = false;
    bool _on = false;
    const char* _last = "";

    struct SC : public BLEServerCallbacks {
        BtRemote* t;
        void onConnect(BLEServer*) override { t->_conn = true; }
        void onDisconnect(BLEServer* s) override { t->_conn = false; s->getAdvertising()->start(); }
    } _cb;

    void tap(uint8_t bits, const char* label) {
        _last = label;
        if (!_conn || !_input) return;
        uint8_t r = bits; _input->setValue(&r, 1); _input->notify();
        delay(15);
        r = 0; _input->setValue(&r, 1); _input->notify();
    }
public:
    const char* name() const override { return "Media remote"; }
    Icon icon() const override { return Icon::Bluetooth; }
    const char* blurb() const override { return "Control a phone over BLE"; }
    const char* help() const override { return "Space\tPlay / pause\n\xE2\x86\x90 \xE2\x86\x92\tPrev / next\n\xE2\x86\x91 \xE2\x86\x93\tVolume\nM\tMute\nDel\tBack\n"; }
    bool animating() const override { return true; }
    void tick() override { shell::dirty(); }
    void open() override {
        ble::release();                     // free the BLE scanner before we take the radio
        BLEDevice::init("m5puter Remote");
        _server = BLEDevice::createServer();
        _cb.t = this; _server->setCallbacks(&_cb);
        _hid = new BLEHIDDevice(_server);
        _input = _hid->inputReport(1);
        _hid->manufacturer("m5puter");
        _hid->pnp(0x02, 0xE502, 0xA111, 0x0210);
        _hid->hidInfo(0x00, 0x01);
        _hid->reportMap((uint8_t*)REPORT_MAP, sizeof REPORT_MAP);
        _hid->startServices();
        _hid->setBatteryLevel(100);
        BLESecurity sec;
        sec.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_BOND);
        sec.setCapability(ESP_IO_CAP_NONE);
        auto* adv = _server->getAdvertising();
        adv->setAppearance(0x0180);         // generic remote control
        adv->addServiceUUID(_hid->hidService()->getUUID());
        adv->setScanResponse(true);
        adv->start();
        _on = true; _conn = false; _last = "";
    }
    void close() override {
        if (_on) { BLEDevice::deinit(false); _on = false; _hid = nullptr; _input = nullptr; _server = nullptr; _conn = false; }
    }
    bool key(const Key& k) override {
        if (k.code == K::Back) return false;
        if (k.is(' ')) tap(0x08, "Play / pause");
        else if (k.code == K::Right) tap(0x01, "Next track");
        else if (k.code == K::Left) tap(0x02, "Previous track");
        else if (k.code == K::Up) tap(0x20, "Volume up");
        else if (k.code == K::Down) tap(0x40, "Volume down");
        else if (k.is('m') || k.is('M')) tap(0x10, "Mute");
        return true;
    }
    void draw(Gfx& g) override {
        g.text(120, shell::TOP + 4, "Media remote", Font::Small, TH.faint, Align::Center);
        uint32_t col = _conn ? TH.good : TH.muted;
        g.circle(60, shell::TOP + 34, 9, col);
        g.icon(52, shell::TOP + 26, Icon::Bluetooth, TH.onAccent, 16);
        g.text(80, shell::TOP + 22, _conn ? "Connected" : "Pair me\xE2\x80\xA6", Font::Bold, _conn ? TH.good : TH.text);
        g.text(80, shell::TOP + 40, _conn ? "Driving your device's media" : "Bluetooth settings \xE2\x86\x92 m5puter Remote", Font::Small, TH.faint);
        // control legend
        int y = shell::TOP + 62;
        const char* rows[] = { "Space   play / pause", "\xE2\x86\x90 \xE2\x86\x92     prev / next", "\xE2\x86\x91 \xE2\x86\x93     volume", "M       mute" };
        for (auto r : rows) { g.text(16, y, r, Font::Small, TH.muted); y += 14; }
        if (_last[0]) g.text(230, shell::TOP + 22, _last, Font::Small, TH.accent, Align::Right);
    }
};
Tool* btRemoteTool() { static BtRemote t; return &t; }
#else
class BtRemote : public Tool {
public:
    const char* name() const override { return "Media remote"; }
    Icon icon() const override { return Icon::Bluetooth; }
    const char* blurb() const override { return "Control a phone over BLE"; }
    bool key(const Key& k) override { return k.code != K::Back; }
    void draw(Gfx& g) override { ui::empty(g, Icon::Bluetooth, "Media remote", "Runs on the device."); }
};
Tool* btRemoteTool() { static BtRemote t; return &t; }
#endif
