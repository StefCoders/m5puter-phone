#include "tools.h"
#include "../services/ble.h"
#include "../core/util.h"

// A Bluetooth scanner: nearby BLE devices that are advertising. Read-only.
class BleTool : public Tool {
    List _list;
    int _ver = -1;
public:
    const char* name() const override { return "Bluetooth"; }
    Icon icon() const override { return Icon::Bluetooth; }
    const char* blurb() const override { return "Find nearby devices"; }
    const char* help() const override { return "U\tScan again\nDel\tBack\n"; }
    std::string status() const override { return ble::scanning() ? "scanning\xE2\x80\xA6" : ble::devices().empty() ? "" : std::to_string(ble::devices().size()) + " found"; }
    void open() override { if (ble::devices().empty() && !ble::scanning()) ble::scan(5); }
    void close() override { ble::stop(); }
    void tick() override { if (_ver != ble::version()) { _ver = ble::version(); _list.setCount(ble::devices().size()); shell::dirty(); } }
    bool key(const Key& k) override {
        if (k.is('u')) { if (!ble::scanning()) ble::scan(5); return true; }
        if (_list.key(k, _list.rowsIn(112))) return true;
        if (k.code == K::Back) return false;
        return true;
    }
    static Icon kindIcon(uint8_t k) {
        switch (k) { case 1: return Icon::Keyboard; case 2: return Icon::Volume2; case 3: return Icon::Clock; case 4: return Icon::RadioTower; case 5: return Icon::MapPin; }
        return Icon::Bluetooth;
    }
    void draw(Gfx& g) override {
        auto& d = ble::devices();
        if (!ble::supported()) { ui::empty(g, Icon::Bluetooth, "Bluetooth unavailable", "This build has no Bluetooth support."); return; }
        if (d.empty()) {
            ui::empty(g, Icon::BluetoothSearching, ble::scanning() ? "Scanning\xE2\x80\xA6" : "Nothing nearby", ble::scanning() ? "Listening for Bluetooth devices." : "Press U to scan again.");
            return;
        }
        _list.rowH = 33;
        _list.draw(g, 21, 112, [&](int i) {
            Row r;
            auto& x = d[i];
            r.icon = kindIcon(x.kind);
            r.title = !x.name.empty() ? x.name : !x.vendor.empty() ? x.vendor + " device" : "Unknown device";
            r.sub = x.vendor.empty() ? x.address : x.address + "  \xC2\xB7  " + x.vendor;
            r.right = std::to_string(x.rssi) + " dBm";
            return r;
        });
    }
};
Tool* bleTool() { static BleTool t; return &t; }
