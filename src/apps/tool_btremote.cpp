#include "tools.h"
#ifdef ESP_PLATFORM
#include "../services/ble.h"
#include "../services/ancs.h"
#include "../net/jobs.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLEUtils.h>
#include <BLESecurity.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <new>

// Crash breadcrumb: the stage of BLE bring-up we last entered. RTC_NOINIT
// memory survives a panic-reboot, so after a crash the next open() can show
// exactly which step died - no serial cable needed.
RTC_NOINIT_ATTR static uint32_t gBleMagic;
RTC_NOINIT_ATTR static uint8_t  gBleStage;
static const uint32_t kBleMagic = 0xB1E0C0DEu;
static const char* kStageName[] = {
    "ok", "release", "init", "server", "hid-alloc", "hid-meta",
    "services", "battery", "security", "advertise"
};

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

// BLE lifecycle state. All stack-heavy BLE calls (init, HID GATT build,
// deinit) run on the jobs worker (10 KB stack) - never the UI/loop task,
// whose 8 KB stack overflows during HID setup and black-screens the device.
enum class BleSt { Off, Starting, Ready, Stopping };

class BtRemote : public Tool {
    BLEHIDDevice* _hid = nullptr;
    BLECharacteristic* _input = nullptr;
    BLEServer* _server = nullptr;
    volatile bool _conn = false;
    volatile BleSt _st = BleSt::Off;
    const char* _last = "";
    const char* _err = nullptr;     // set if setup bailed cleanly (no crash)
    uint8_t _crashedAt = 0;         // stage of a prior crash, read from RTC at open

    struct SC : public BLEServerCallbacks {
        BtRemote* t;
        void onConnect(BLEServer*) override { t->_conn = true; }
        void onDisconnect(BLEServer* s) override {
            t->_conn = false;
            if (t->_st == BleSt::Ready) s->getAdvertising()->start();  // not mid-teardown
        }
    } _cb;

    void stage(uint8_t s) { gBleMagic = kBleMagic; gBleStage = s; }

    // Runs on the jobs worker (10 KB stack). Every step is fenced by a
    // breadcrumb and null-checked so OOM shows a message, not a reboot.
    void setupBle() {
        // Need headroom for the NimBLE host + GATT; refuse instead of crashing.
        size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
        if (largest < 16384 || hal::freeHeap() < 40000) {
            _err = "Low memory - reboot, then open this first";
            _st = BleSt::Off; gBleMagic = 0;
            return;
        }
        stage(1); ble::release();           // free the BLE scanner before we take the radio
        stage(2); BLEDevice::init("m5puter Remote");
        stage(3); _server = BLEDevice::createServer();
        if (!_server) { _err = "BLE server alloc failed"; _st = BleSt::Off; gBleMagic = 0; return; }
        _cb.t = this; _server->setCallbacks(&_cb);
        stage(4); _hid = new (std::nothrow) BLEHIDDevice(_server);
        if (!_hid) { _err = "HID alloc failed"; _st = BleSt::Off; gBleMagic = 0; return; }
        stage(5);
        _input = _hid->inputReport(1);
        if (!_input) { _err = "HID report alloc failed"; _st = BleSt::Off; gBleMagic = 0; return; }
        _hid->manufacturer()->setValue("m5puter");  // create the char first: the
                                                     // manufacturer(String) overload
                                                     // derefs an uninit pointer (core bug)
        _hid->pnp(0x02, 0xE502, 0xA111, 0x0210);
        _hid->hidInfo(0x00, 0x01);
        _hid->reportMap((uint8_t*)REPORT_MAP, sizeof REPORT_MAP);
        stage(6); _hid->startServices();
        stage(7); _hid->setBatteryLevel(100);
        stage(8);
        BLESecurity sec;
        sec.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_BOND);
        sec.setCapability(ESP_IO_CAP_NONE);
        stage(9);
        auto* adv = _server->getAdvertising();
        adv->setAppearance(0x0180);         // generic remote control
        adv->addServiceUUID(_hid->hidService()->getUUID());
        adv->setScanResponse(true);
        adv->start();
        gBleMagic = 0;                       // survived: clear the breadcrumb
        _conn = false; _last = ""; _err = nullptr;
        _st = BleSt::Ready;
    }
    // Runs on the jobs worker, serialized after setupBle so there is no race.
    void teardownBle() {
        BLEDevice::deinit(false);
        _hid = nullptr; _input = nullptr; _server = nullptr; _conn = false;
        gBleMagic = 0;
        _st = BleSt::Off;
        ancs::resume();                  // give BLE back to the notifications link
    }

    void tap(uint8_t bits, const char* label) {
        _last = label;
        if (_st != BleSt::Ready || !_conn || !_input) return;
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
    void start() {
        _st = BleSt::Starting; _conn = false; _last = ""; _err = nullptr;
        ancs::suspend();                 // take BLE from the notifications link
        jobs::run([this] { setupBle(); });
    }
    void open() override {
        _err = nullptr; _conn = false;
        // Did a previous attempt panic-reboot the device? If so, surface the
        // failing stage and wait for Enter rather than crashing again.
        _crashedAt = (gBleMagic == kBleMagic) ? gBleStage : 0;
        gBleMagic = 0;
        if (_crashedAt) { _st = BleSt::Off; return; }
        start();
    }
    void close() override {
        if (_st == BleSt::Off) { gBleMagic = 0; return; }
        _st = BleSt::Stopping;
        jobs::run([this] { teardownBle(); });
    }
    bool key(const Key& k) override {
        if (k.code == K::Back) return false;
        if ((_crashedAt || _err) && _st == BleSt::Off) {   // retry gate
            if (k.code == K::Enter || k.is(' ')) { _crashedAt = 0; start(); }
            return true;
        }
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
        // Diagnostic / error gate: previous crash stage, or a clean bail-out.
        if ((_crashedAt || _err) && _st == BleSt::Off) {
            g.icon(110, shell::TOP + 24, Icon::Bluetooth, TH.bad, 20);
            if (_crashedAt) {
                char line[64];
                snprintf(line, sizeof line, "Last crash at: %s (step %d)",
                         _crashedAt < 10 ? kStageName[_crashedAt] : "?", _crashedAt);
                g.text(120, shell::TOP + 52, line, Font::Bold, TH.bad, Align::Center);
            } else {
                g.text(120, shell::TOP + 52, _err, Font::Bold, TH.text, Align::Center);
            }
            g.text(120, shell::TOP + 72, "Enter to retry \xC2\xB7 Del to exit", Font::Small, TH.faint, Align::Center);
            return;
        }
        bool starting = _st == BleSt::Starting || _st == BleSt::Stopping;
        uint32_t col = _conn ? TH.good : (starting ? TH.accent : TH.muted);
        g.circle(60, shell::TOP + 34, 9, col);
        g.icon(52, shell::TOP + 26, Icon::Bluetooth, TH.onAccent, 16);
        const char* head = _conn ? "Connected" : (starting ? "Starting\xE2\x80\xA6" : "Pair me\xE2\x80\xA6");
        g.text(80, shell::TOP + 22, head, Font::Bold, _conn ? TH.good : TH.text);
        const char* sub = _conn ? "Driving your device's media"
                        : starting ? "Bringing up Bluetooth"
                        : "Bluetooth settings \xE2\x86\x92 m5puter Remote";
        g.text(80, shell::TOP + 40, sub, Font::Small, TH.faint);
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
