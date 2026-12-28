#include "tools.h"
#include "../core/util.h"
#include <math.h>

// A bubble level using the BMI270 IMU on the Cardputer ADV.
class LevelTool : public Tool {
    float _x = 0, _y = 0, _z = 1;
    bool _ok = true;
public:
    const char* name() const override { return "Level"; }
    Icon icon() const override { return Icon::Radar; }
    const char* blurb() const override { return "Bubble level (IMU)"; }
    const char* help() const override { return "Lay it flat to zero\nDel\tBack\n"; }
    bool animating() const override { return true; }
    void tick() override {
        float x, y, z;
        _ok = hal::accel(x, y, z);
        if (_ok) { _x = _x * 0.8f + x * 0.2f; _y = _y * 0.8f + y * 0.2f; _z = _z * 0.8f + z * 0.2f; shell::dirty(); }
    }
    bool key(const Key& k) override { if (k.code == K::Back) return false; return true; }
    void draw(Gfx& g) override {
        if (!_ok) { ui::empty(g, Icon::Radar, "No IMU", "This board has no motion sensor the firmware can read."); return; }
        int cx = 120, cy = 74, r = 48;
        g.circle(cx, cy, r + 2, TH.surface);
        for (int rr = r; rr > 0; rr -= 16) g.circle(cx, cy, rr, TH.bg), g.circle(cx, cy, rr, rr == r ? TH.faint : TH.faint);
        // crosshair
        g.rect(cx - r, cy, 2 * r, 1, TH.faint);
        g.rect(cx, cy - r, 1, 2 * r, TH.faint);
        // bubble: offset by tilt, clamped to the ring
        float bx = _x * 2.2f, by = _y * 2.2f;
        float m = sqrtf(bx * bx + by * by);
        if (m > 1) { bx /= m; by /= m; }
        int px = cx + (int)(bx * r), py = cy - (int)(by * r);
        bool lvl = fabsf(_x) < 0.03f && fabsf(_y) < 0.03f;
        g.circle(px, py, 9, lvl ? TH.good : TH.accent);
        float roll = atan2f(_x, _z) * 57.2958f, pitch = atan2f(_y, _z) * 57.2958f;
        g.text(10, 120, util::format("roll %+.1f\xC2\xB0", roll), Font::Small, TH.muted);
        g.text(230, 120, util::format("pitch %+.1f\xC2\xB0", pitch), Font::Small, TH.muted, Align::Right);
        if (lvl) g.text(120, 6, "LEVEL", Font::Bold, TH.good, Align::Center);
    }
};
Tool* levelTool() { static LevelTool t; return &t; }
