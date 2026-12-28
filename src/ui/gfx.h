// Drawing. The 240x135 screen is composed in five 27-line strips so frames
// never flicker, yet only 13 KB of RAM is needed instead of 65 KB.
#pragma once
#include <M5GFX.h>
#include <string>
#include "icon_data.h"
#include "theme.h"

enum class Font : uint8_t { Small, Body, Bold, Huge, Mega };
enum class Align : uint8_t { Left, Center, Right };

class Gfx {
public:
    static constexpr int W = 240, H = 135, STRIP = 15;
    bool begin(LovyanGFX* target);

    template <class F> void render(F&& draw) {
        for (_oy = 0; _oy < H; _oy += STRIP) {
            unclip();
            _tx = 0;
            _s.fillScreen(TH.bg);
            draw(*this);
            _s.pushSprite(_target, 0, _oy);
        }
        _oy = 0;
    }

    void rect(int x, int y, int w, int h, uint32_t c);
    void rrect(int x, int y, int w, int h, int r, uint32_t c);
    void gradient(int x, int y, int w, int h, int r, uint32_t from, uint32_t to);   // left to right, rounded
    void circle(int x, int y, int r, uint32_t c);
    void hline(int x, int y, int w, uint32_t c) { rect(x, y, w, 1, c); }
    void icon(int x, int y, Icon i, uint32_t c, int size = 14);                     // 14 or 22 px
    void line(int x0, int y0, int x1, int y1, uint32_t c, float thick = 1);
    bool imageMem(const uint8_t* data, size_t len, bool png);                       // draw a 240x135 JPG/PNG background
    bool imageBox(int x, int y, int w, int h, const uint8_t* data, size_t len, bool png);  // JPG/PNG fitted into a box

    // y is the top of the line box. Returns the drawn width.
    int text(int x, int y, const std::string& s, Font f, uint32_t c, Align a = Align::Left);
    int textFit(int x, int y, int maxW, const std::string& s, Font f, uint32_t c, Align a = Align::Left);
    int width(const std::string& s, Font f);
    int charWidth(uint32_t cp, Font f);
    static int lineHeight(Font f);

    void clip(int x, int y, int w, int h);
    void unclip();
    void translate(int x) { _tx = x; }   // shifts following draws horizontally (page slides)

private:
    bool visible(int y, int h) const { return y < _oy + STRIP && y + h > _oy; }
    M5Canvas _s;
    LovyanGFX* _target = nullptr;
    int _oy = 0, _tx = 0;
};
