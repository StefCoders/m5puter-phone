#include "tools.h"
#include "../hal/ir.h"
#include "../services/queue.h"
#include "../core/util.h"

// A universal remote. The ADV can only transmit, so codes come from a built-in
// library rather than learning from your own remote.
class IrTool : public Tool {
    enum View { Menu, Pad, Sweep } _view = Menu;
    List _menu;
    int _brand = 0, _sel = 0;
    uint32_t _flash = 0;        // when a button was last pressed, for the glow
    int _sweepAt = 0;
    uint32_t _sweepStep = 0;
    bool _sweepRun = false;

    const ir::Button& btn(int i) { int n; auto* r = ir::remotes(n); return r[_brand].buttons[i]; }
    void fire(const IrCode& c, const std::string& label) {
        ir::send(c);
        _flash = hal::ms() | 1;
        shell::toast("Sent " + label, Icon::Tv);
    }
public:
    const char* name() const override { return "IR remote"; }
    Icon icon() const override { return Icon::Tv; }
    const char* blurb() const override { return "Universal TV remote"; }
    const char* help() const override { return "Enter\tSend\n, . ; /\tMove\nDel\tBack\n"; }
    std::string status() const override {
        if (_view == Sweep) return _sweepRun ? "sweeping" : "";
        int n; auto* r = ir::remotes(n);
        return _view == Pad ? r[_brand].brand : "";
    }
    void open() override { _view = Menu; int n; ir::remotes(n); _menu.setCount(n + 1); }
    void tick() override {
        if (_view == Sweep && _sweepRun && hal::ms() - _sweepStep > 150) {
            int n; auto* codes = ir::powerCodes(n);
            if (_sweepAt >= n) { _sweepRun = false; shell::toast("Done", Icon::Check); }
            else { ir::send(codes[_sweepAt++]); _sweepStep = hal::ms(); }
            shell::dirty();
        }
    }
    bool key(const Key& k) override {
        if (_view == Menu) {
            int n; ir::remotes(n);
            if (_menu.key(k, _menu.rowsIn(112))) return true;
            if (k.code == K::Enter) {
                if (_menu.sel == 0) { _view = Sweep; _sweepAt = 0; _sweepRun = true; _sweepStep = hal::ms(); }
                else { _brand = _menu.sel - 1; _sel = 0; _view = Pad; }
                return true;
            }
            return k.code != K::Back && k.code != K::Esc;   // Back leaves the tool
        }
        if (_view == Sweep) {
            if (k.code == K::Enter) { _sweepRun = !_sweepRun; _sweepStep = hal::ms(); return true; }
            if (k.code == K::Back) { _sweepRun = false; _view = Menu; return true; }
            return true;
        }
        // Pad: a 4x4 grid driven by the arrow keys.
        int col = _sel % 4, row = _sel / 4;
        if (k.code == K::Left) _sel = row * 4 + (col + 3) % 4;
        else if (k.code == K::Right) _sel = row * 4 + (col + 1) % 4;
        else if (k.code == K::Up) _sel = (_sel + 12) % 16;
        else if (k.code == K::Down) _sel = (_sel + 4) % 16;
        else if (k.code == K::Enter) fire(btn(_sel).code, btn(_sel).label);
        else if (k.code == K::Back) _view = Menu;
        return true;
    }
    void draw(Gfx& g) override {
        if (_view == Menu) {
            _menu.rowH = 30;
            _menu.draw(g, 21, 112, [&](int i) {
                Row r;
                if (i == 0) { r.icon = Icon::PowerOff; r.iconColor = TH.bad; r.title = "Turn TVs off"; r.sub = "Send power to many brands"; return r; }
                int n; auto* rm = ir::remotes(n);
                r.icon = Icon::Tv; r.title = rm[i - 1].brand; r.sub = "Remote control";
                return r;
            });
            return;
        }
        if (_view == Sweep) {
            int n; ir::powerCodes(n);
            g.icon(109, 30, Icon::PowerOff, _sweepRun ? TH.accent : TH.muted, 22);
            g.text(120, 58, _sweepRun ? "Turning TVs off\xE2\x80\xA6" : _sweepAt >= n ? "Finished" : "Paused", Font::Bold, TH.text, Align::Center);
            ui::progress(g, 20, 80, 200, 6, n ? _sweepAt * 1000 / n : 0);
            g.text(120, 92, util::format("%d of %d codes", _sweepAt, n), Font::Small, TH.muted, Align::Center);
            g.text(120, 116, _sweepRun ? "Point at the TV  \xC2\xB7  Enter to pause" : "Enter to resume  \xC2\xB7  Del to go back", Font::Small, TH.faint, Align::Center);
            return;
        }
        int n; auto* rm = ir::remotes(n);
        bool lit = _flash && hal::ms() - _flash < 180;
        for (int i = 0; i < rm[_brand].count && i < 16; i++) {
            int x = 6 + (i % 4) * 58, y = 21 + (i / 4) * 27, w = 54, h = 24;
            bool on = i == _sel;
            if (on) g.gradient(x, y, w, h, 7, TH.accent, theme::mix(TH.accent, TH.accent2, 60));
            else g.rrect(x, y, w, h, 7, TH.surface);
            if (on && lit) g.rrect(x, y, w, h, 7, TH.onAccent);
            g.textFit(x + w / 2, y + 4, w - 8, rm[_brand].buttons[i].label, Font::Small, on ? (lit ? TH.accent : TH.onAccent) : TH.text, Align::Center);
        }
    }
};
Tool* irTool() { static IrTool t; return &t; }
