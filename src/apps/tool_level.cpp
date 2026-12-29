#include "tools.h"
#include "../core/util.h"
#include <math.h>

// A level using the BMI270 IMU, with two modes that switch automatically by how
// you hold it:
//  - Flat:  lay it on a surface -> a 2D bubble shows tilt in both directions.
//  - Plumb: stand it up (like a water bottle) -> a 2D bubble shows lean from
//           vertical, centred when it's truly upright.
// Space locks the current mode if the auto-switch ever gets in the way.
class LevelTool : public Tool {
    float _x = 0, _y = 0, _z = 1;
    bool _ok = true;
    int _lock = 0;                         // 0 auto, 1 flat, 2 plumb
public:
    const char* name() const override { return "Level"; }
    Icon icon() const override { return Icon::Radar; }
    const char* blurb() const override { return "Surface & plumb level"; }
    const char* help() const override { return "Lay flat\tsurface level\nStand up\tplumb level\nSpace\tLock mode\nDel\tBack\n"; }
    bool animating() const override { return true; }
    std::string status() const override { return plumb() ? "plumb" : "flat"; }
    bool plumb() const { return _lock ? _lock == 2 : fabsf(_z) < 0.55f; }
    void tick() override {
        float x, y, z;
        _ok = hal::accel(x, y, z);
        if (_ok) { _x = _x * 0.82f + x * 0.18f; _y = _y * 0.82f + y * 0.18f; _z = _z * 0.82f + z * 0.18f; shell::dirty(); }
    }
    bool key(const Key& k) override {
        if (k.is(' ') || k.is('m')) { _lock = (_lock + 1) % 3; shell::dirty(); return true; }
        return k.code != K::Back;
    }
    void draw(Gfx& g) override {
        if (!_ok) { ui::empty(g, Icon::Radar, "No IMU", "This board has no motion sensor the firmware can read."); return; }
        bool p = plumb();
        const char* mode = _lock == 0 ? (p ? "PLUMB (auto)" : "FLAT (auto)") : (p ? "PLUMB (locked)" : "FLAT (locked)");
        g.text(120, 6, mode, Font::Small, TH.faint, Align::Center);

        // ax,ay = the two axes to level; 0,0 means level/plumb.
        float ax = _x, ay = p ? _z : _y;
        int cx = 120, cy = 74, r = 46;
        g.circle(cx, cy, r + 2, TH.surface);
        for (int rr = r; rr > 0; rr -= 15) { g.circle(cx, cy, rr, TH.bg); g.circle(cx, cy, rr, TH.faint); }
        g.rect(cx - r, cy, 2 * r, 1, TH.faint);
        g.rect(cx, cy - r, 1, 2 * r, TH.faint);

        float bx = ax * 2.4f, by = ay * 2.4f, m = sqrtf(bx * bx + by * by);
        if (m > 1) { bx /= m; by /= m; }
        int px = cx + (int)(bx * r), py = cy - (int)(by * r);
        bool ok = fabsf(ax) < 0.025f && fabsf(ay) < 0.025f;
        g.circle(px, py, 9, ok ? TH.good : TH.accent);
        if (ok) g.text(120, 22, p ? "PLUMB" : "LEVEL", Font::Bold, TH.good, Align::Center);

        float tilt = asinf(fminf(1.0f, sqrtf(ax * ax + ay * ay))) * 57.2958f;
        g.text(10, 120, util::format("tilt %.1f\xC2\xB0", tilt), Font::Small, TH.muted);
        if (p) g.text(230, 120, "hold upright", Font::Small, TH.faint, Align::Right);
        else   g.text(230, 120, "lay it flat", Font::Small, TH.faint, Align::Right);
    }
};
Tool* levelTool() { static LevelTool t; return &t; }
