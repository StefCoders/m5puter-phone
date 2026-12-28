#include "tools.h"
#include "../net/jobs.h"
#include "../net/wifi.h"
#include "../core/util.h"
#include <algorithm>

// A Wi-Fi analyzer: what is on the air nearby. Read-only; it joins nothing.
class WifiTool : public Tool {
    enum View { ListV, Channels } _view = ListV;
    List _list;
    std::vector<wifi::Network> _nets;
    bool _busy = false;
    uint32_t _at = 0;

    void rescan() {
        if (_busy) return;
        _busy = true;
        auto out = std::make_shared<std::vector<wifi::Network>>();
        jobs::run([out] { *out = wifi::scan(); }, [this, out] {
            _busy = false; _at = hal::ms();
            std::sort(out->begin(), out->end(), [](const wifi::Network& a, const wifi::Network& b) { return a.rssi > b.rssi; });
            _nets = std::move(*out);
            _list.setCount(_nets.size());
            shell::dirty();
        });
    }
    void drawChannels(Gfx& g) {
        int count[14] = {0};
        for (auto& n : _nets) if (n.channel >= 1 && n.channel <= 13) count[n.channel]++;
        int max = 1;
        for (int c = 1; c <= 13; c++) max = std::max(max, count[c]);
        g.text(10, 22, "2.4 GHz channels  \xC2\xB7  1, 6, 11 clear", Font::Small, TH.muted);
        int base = 118, w = 15;
        for (int c = 1; c <= 13; c++) {
            int x = 10 + (c - 1) * 17, h = count[c] * (base - 54) / max;
            if (count[c]) g.gradient(x, base - h, w, h, 3, TH.accent, TH.accent2);
            else g.rect(x, base - 2, w, 2, TH.faint);
            g.text(x + w / 2, base + 2, std::to_string(c), Font::Small, (c == 1 || c == 6 || c == 11) ? TH.text : TH.faint, Align::Center);
            if (count[c]) g.text(x + w / 2, base - h - 12, std::to_string(count[c]), Font::Small, TH.muted, Align::Center);
        }
    }
public:
    const char* name() const override { return "Wi-Fi analyzer"; }
    Icon icon() const override { return Icon::Wifi; }
    const char* blurb() const override { return "Scan nearby networks"; }
    const char* help() const override { return "U\tScan again\nTab\tList / channels\nDel\tBack\n"; }
    std::string status() const override { return _busy ? "scanning\xE2\x80\xA6" : _nets.empty() ? "" : std::to_string(_nets.size()) + " found"; }
    void open() override { _view = ListV; if (_nets.empty()) rescan(); }
    void tick() override {}
    bool key(const Key& k) override {
        if (k.is('u')) { rescan(); return true; }
        if (k.code == K::Tab) { _view = _view == ListV ? Channels : ListV; return true; }
        if (_view == ListV && _list.key(k, _list.rowsIn(112))) return true;
        if (k.code == K::Back) { if (_view == Channels) { _view = ListV; return true; } return false; }
        return _view == Channels;   // swallow arrows in the chart
    }
    void draw(Gfx& g) override {
        if (_view == Channels) { drawChannels(g); return; }
        if (_nets.empty()) {
            ui::empty(g, Icon::Wifi, _busy ? "Scanning\xE2\x80\xA6" : "No networks found", _busy ? "Looking for nearby Wi-Fi." : "Press U to scan again.");
            return;
        }
        _list.rowH = 33;
        _list.draw(g, 21, 112, [&](int i) {
            Row r;
            auto& n = _nets[i];
            r.title = n.ssid.empty() ? "(hidden network)" : n.ssid;
            r.sub = util::format("Ch %d  \xC2\xB7  %s", n.channel, wifi::authName(n.auth));
            r.right = util::format("%d dBm", n.rssi);
            r.icon = n.locked ? Icon::Lock : Icon::Wifi;
            r.iconColor = n.rssi >= -67 ? TH.good : n.rssi >= -80 ? TH.accent : TH.muted;
            return r;
        });
    }
};
Tool* wifiTool() { static WifiTool t; return &t; }
