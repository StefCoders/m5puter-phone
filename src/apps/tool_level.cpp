#include "tools.h"
#include "../core/util.h"
#include <math.h>

// A level using the BMI270 IMU. Two modes:
//  - Surface: lay the device flat, a round bubble shows tilt in both axes.
//  - Wall:    hold it upright (screen facing you) against a frame or shelf; a
//             horizontal tube shows whether the long edge is level. Works at
//             any upright rotation because it reads gravity in the screen plane.
class LevelTool : public Tool {
    float _x = 0, _y = 0, _z = 1;
    bool _ok = true, _wall = false;
public:
    const char* name() const override { return "Level"; }
    Icon icon() const override { return Icon::Radar; }
    const char* blurb() const override { return "Bubble level (IMU)"; }
    const char* help() const override { return "Space\tSurface / wall mode\nSurface: lay it flat\nWall: hold it upright\nDel\tBack\n"; }
    bool animating() const override { return true; }
    std::string status() const override { return _wall ? "wall" : "surface"; }
    void tick() override {
        float x, y, z;
        _ok = hal::accel(x, y, z);
        if (_ok) { _x = _x * 0.8f + x * 0.2f; _y = _y * 0.8f + y * 0.2f; _z = _z * 0.8f + z * 0.2f; shell::dirty(); }
    }
    bool key(const Key& k) override {
        if (k.is(' ') || k.is('m')) { _wall = !_wall; shell::dirty(); return true; }
        if (k.code == K::Back) return false;
        return true;
    }
    void draw(Gfx& g) override {
        if (!_ok) { ui::empty(g, Icon::Radar, "No IMU", "This board has no motion sensor the firmware can read."); return; }
        g.text(120, 6, _wall ? "WALL" : "SURFACE", Font::Small, TH.faint, Align::Center);
        _wall ? drawWall(g) : drawSurface(g);
    }
private:
    void drawSurface(Gfx& g) {
        int cx = 120, cy = 74, r = 48;
        g.circle(cx, cy, r + 2, TH.surface);
        for (int rr = r; rr > 0; rr -= 16) g.circle(cx, cy, rr, TH.bg), g.circle(cx, cy, rr, TH.faint);
        g.rect(cx - r, cy, 2 * r, 1, TH.faint);
        g.rect(cx, cy - r, 1, 2 * r, TH.faint);
        float bx = _x * 2.2f, by = _y * 2.2f, m = sqrtf(bx * bx + by * by);
        if (m > 1) { bx /= m; by /= m; }
        int px = cx + (int)(bx * r), py = cy - (int)(by * r);
        bool lvl = fabsf(_x) < 0.03f && fabsf(_y) < 0.03f;
        g.circle(px, py, 9, lvl ? TH.good : TH.accent);
        float roll = atan2f(_x, _z) * 57.2958f, pitch = atan2f(_y, _z) * 57.2958f;
        g.text(10, 120, util::format("roll %+.1f\xC2\xB0", roll), Font::Small, TH.muted);
        g.text(230, 120, util::format("pitch %+.1f\xC2\xB0", pitch), Font::Small, TH.muted, Align::Right);
        if (lvl) g.text(120, 20, "LEVEL", Font::Bold, TH.good, Align::Center);
    }
    void drawWall(Gfx& g) {
        // Near-flat? The wall tube is meaningless lying down - nudge the user.
        if (fabsf(_z) > 0.7f) {
            g.text(120, 70, "Hold it upright", Font::Bold, TH.muted, Align::Center);
            g.text(120, 92, "screen facing you, against the surface", Font::Small, TH.faint, Align::Center);
            return;
        }
        // Lean of the long (horizontal) edge from true level, read in the screen
        // plane so it works whichever way up the device is held.
        float lean = atan2f(_x, fabsf(_y) < 1e-3f ? 1e-3f : fabsf(_y)) * 57.2958f;
        int cx = 120, cy = 74, halfW = 104, h = 26;
        g.rrect(cx - halfW, cy - h / 2, halfW * 2, h, h / 2, TH.surface);
        // centre target lines
        g.rect(cx - 12, cy - h / 2, 1, h, TH.faint);
        g.rect(cx + 12, cy - h / 2, 1, h, TH.faint);
        float f = lean / 25.0f; if (f > 1) f = 1; if (f < -1) f = -1;   // +-25 deg spans the tube
        int px = cx + (int)(f * (halfW - 12));
        bool lvl = fabsf(lean) < 0.6f;
        g.circle(px, cy, 10, lvl ? TH.good : TH.accent);
        g.text(120, cy + 28, util::format("%+.1f\xC2\xB0", lean), Font::Bold, lvl ? TH.good : TH.muted, Align::Center);
        if (lvl) g.text(120, 20, "LEVEL", Font::Bold, TH.good, Align::Center);
        else g.text(120, 112, _x > 0 ? "lower the right \xE2\x86\x92" : "\xE2\x86\x90 lower the left", Font::Small, TH.faint, Align::Center);
    }
};
Tool* levelTool() { static LevelTool t; return &t; }
