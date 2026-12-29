#include "tools.h"
#include "apps.h"
#include <vector>

class ToolsApp : public App {
    List _menu;
    std::vector<Tool*> _tools;
    Tool* _active = nullptr;
public:
    ToolsApp() : _tools{irTool(), wifiTool(), bleTool(), btRemoteTool(), stopwatchTool(), timerTool(), alarmTool(), levelTool(), filesTool(), netTool(), totpTool(), soundTool(), recordTool(), usbTool()} {}
    const char* title() const override { return "Tools"; }
    Icon icon() const override { return Icon::Wrench; }
    std::string subtitle() const override { return _active ? _active->name() + (_active->status().empty() ? "" : "  " + _active->status()) : ""; }
    bool wantsText() const override { return _active && _active->wantsText(); }
    bool animating() const override { return _active && _active->animating(); }
    const char* help() const override { return _active ? _active->help() : "Enter\tOpen tool\n"; }
    void open() override { _menu.setCount(_tools.size()); }
    void close() override { if (_active) { _active->close(); _active = nullptr; } }
    void tick() override { if (_active) _active->tick(); }
    bool key(const Key& k) override {
        if (_active) {
            if (!_active->key(k)) { _active->close(); _active = nullptr; shell::dirty(); }
            return true;
        }
        if (_menu.key(k, _menu.rowsIn(112))) return true;
        if (k.code == K::Enter) { _active = _tools[_menu.sel]; _active->open(); shell::dirty(); return true; }
        return false;   // Back/Esc -> home
    }
    void draw(Gfx& g) override {
        if (_active) { _active->draw(g); return; }
        _menu.rowH = 27;
        _menu.draw(g, 21, 112, [&](int i) {
            Row r;
            r.icon = _tools[i]->icon();
            r.title = _tools[i]->name();
            r.sub = _tools[i]->blurb();
            return r;
        });
    }
};
App* toolsApp() { static ToolsApp a; return &a; }
