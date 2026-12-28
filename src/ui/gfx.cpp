#include "gfx.h"
#include <algorithm>
#include "font_data.h"
#include "../core/util.h"

// VLWfont normally builds its glyph tables in RAM; these point at flash instead.
struct FlashFont : public lgfx::VLWfont {
    lgfx::PointerWrapper file;
    void use(const FontInfo& f) {
        file.set(f.data, f.size);
        _fontData = &file;
        gCount = f.count;
        gUnicode = const_cast<uint16_t*>(f.code);
        gWidth = const_cast<uint8_t*>(f.width);
        gxAdvance = const_cast<uint8_t*>(f.advance);
        gdX = const_cast<int8_t*>(f.dx);
        gBitmap = const_cast<uint32_t*>(f.offset);
        ascent = f.ascent; descent = f.descent; maxAscent = f.up; maxDescent = f.down;
        yAdvance = f.up + f.down;
        spaceWidth = f.advance[0];
        _fontLoaded = true;
    }
};
static FlashFont vlw[5];

bool Gfx::begin(LovyanGFX* target) {
    _target = target;
    static const FontInfo* const info[5] = {&font_small_info, &font_body_info, &font_bold_info, &font_huge_info, &font_mega_info};
    for (int i = 0; i < 5; i++) vlw[i].use(*info[i]);
    _s.setColorDepth(16);
    if (!_s.createSprite(W, STRIP)) return false;
    _s.setTextWrap(false);
    return true;
}
int Gfx::lineHeight(Font f) { static const int h[5] = {14, 18, 18, 46, 86}; return h[(int)f]; }

void Gfx::rect(int x, int y, int w, int h, uint32_t c) { x += _tx; if (visible(y, h) && w > 0) _s.fillRect(x, y - _oy, w, h, c); }
void Gfx::rrect(int x, int y, int w, int h, int r, uint32_t c) {
    x += _tx;
    if (visible(y, h) && w > 0) _s.fillSmoothRoundRect(x, y - _oy, w, h, r, c);
}
void Gfx::gradient(int x, int y, int w, int h, int r, uint32_t a, uint32_t b) {
    x += _tx;
    if (!visible(y, h) || w <= 0) return;
    if (r * 2 > w) r = w / 2;
    int cx, cy, cw, ch;
    { int32_t l, t, ww, hh; _s.getClipRect(&l, &t, &ww, &hh); cx = l; cy = t; cw = ww; ch = hh; }
    // Tint an anti-aliased shape column by column.
    for (int i = 0; i < w; i += 2) {
        int cl = x + i, cr = cl + 2;
        if (cl < cx) cl = cx;
        if (cr > cx + cw) cr = cx + cw;
        if (cr > x + w) cr = x + w;
        if (cr <= cl) continue;
        _s.setClipRect(cl, cy, cr - cl, ch);
        uint32_t col = theme::mix(a, b, i * 100 / w);
        if (i < r || i + 2 > w - r) _s.fillSmoothRoundRect(x, y - _oy, w, h, r, col);
        else _s.fillRect(cl, y - _oy, cr - cl, h, col);
    }
    _s.setClipRect(cx, cy, cw, ch);
}
void Gfx::circle(int x, int y, int r, uint32_t c) { x += _tx; if (visible(y - r, 2 * r + 1)) _s.fillSmoothCircle(x, y - _oy, r, c); }

void Gfx::line(int x0, int y0, int x1, int y1, uint32_t c, float thick) {
    x0 += _tx; x1 += _tx;
    int lo = std::min(y0, y1), hi = std::max(y0, y1);
    if (!visible(lo - (int)thick - 1, hi - lo + 2 * (int)thick + 2)) return;
    _s.drawWideLine(x0, y0 - _oy, x1, y1 - _oy, thick, c);
}
bool Gfx::imageMem(const uint8_t* data, size_t len, bool png) {
    if (!data || !len) return false;
    if (png) return _s.drawPng(data, len, _tx, -_oy, W, H, 0, 0, 1.0f, 1.0f);
    return _s.drawJpg(data, len, _tx, -_oy, W, H, 0, 0, 1.0f, 1.0f);
}
static bool jpegSize(const uint8_t* d, size_t n, int& w, int& h) {
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return false;
    size_t i = 2;
    while (i + 9 < n) {
        if (d[i] != 0xFF) { i++; continue; }
        uint8_t m = d[i + 1];
        if (m == 0xD8 || m == 0xD9 || (m >= 0xD0 && m <= 0xD7)) { i += 2; continue; }
        size_t seg = (size_t)(d[i + 2] << 8 | d[i + 3]);
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            h = d[i + 5] << 8 | d[i + 6]; w = d[i + 7] << 8 | d[i + 8]; return w > 0 && h > 0;
        }
        if (seg < 2) return false;
        i += 2 + seg;
    }
    return false;
}
static bool pngSize(const uint8_t* d, size_t n, int& w, int& h) {
    if (n < 24 || d[0] != 0x89 || d[1] != 0x50) return false;
    w = d[16] << 24 | d[17] << 16 | d[18] << 8 | d[19];
    h = d[20] << 24 | d[21] << 16 | d[22] << 8 | d[23];
    return w > 0 && h > 0;
}
bool Gfx::imageBox(int x, int y, int w, int h, const uint8_t* data, size_t len, bool png) {
    if (!data || !len) return false;
    int sw = 0, sh = 0;
    if (!(png ? pngSize(data, len, sw, sh) : jpegSize(data, len, sw, sh))) return false;
    float s = (float)w / sw; if ((float)h / sh < s) s = (float)h / sh;   // fit, keep aspect
    if (s <= 0) return false;
    int dw = (int)(sw * s + 0.5f), dh = (int)(sh * s + 0.5f);
    int ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;                    // centre in the box
    if (png) return _s.drawPng(data, len, _tx + ox, oy - _oy, dw, dh, 0, 0, s, s);
    return _s.drawJpg(data, len, _tx + ox, oy - _oy, dw, dh, 0, 0, s, s);
}

void Gfx::icon(int x, int y, Icon i, uint32_t c, int size) {
    x += _tx;
    if (i == Icon::None || !visible(y, size)) return;
    const uint8_t* a = size == 22 ? icons_22[(int)i - 1] : icons_14[(int)i - 1];
    int32_t cx, cy, cw, ch;
    _s.getClipRect(&cx, &cy, &cw, &ch);
    auto* buf = (lgfx::swap565_t*)_s.getBuffer();
    int cr = c >> 16 & 255, cg = c >> 8 & 255, cb = c & 255;
    for (int py = 0; py < size; py++) {
        int sy = y - _oy + py;
        if (sy < cy || sy >= cy + ch) continue;
        for (int px = 0; px < size; px++) {
            int sx = x + px;
            if (sx < cx || sx >= cx + cw) continue;
            int n = py * size + px, v = (n & 1) ? a[n >> 1] & 15 : a[n >> 1] >> 4;
            if (!v) continue;
            auto& p = buf[sy * W + sx];
            p.set(p.R8() + (cr - p.R8()) * v / 15, p.G8() + (cg - p.G8()) * v / 15, p.B8() + (cb - p.B8()) * v / 15);
        }
    }
}

int Gfx::charWidth(uint32_t cp, Font f) {
    uint16_t g;
    auto& font = vlw[(int)f];
    if (cp >= 32 && cp < 127 && (int)f < (int)Font::Huge) return font.gxAdvance[cp - 32];  // only small/body/bold hold the ASCII table
    return cp < 0x10000 && font.getUnicodeIndex(cp, &g) ? font.gxAdvance[g] : 0;
}
int Gfx::width(const std::string& s, Font f) {
    int w = 0;
    for (size_t i = 0; i < s.size(); i = util::utf8Next(s, i)) w += charWidth(util::utf8At(s, i), f);
    return w;
}
int Gfx::text(int x, int y, const std::string& s, Font f, uint32_t c, Align a) {
    x += _tx;
    int w = width(s, f);
    if (a == Align::Center) x -= w / 2;
    if (a == Align::Right) x -= w;
    if (!visible(y - 2, lineHeight(f) + 6)) return w;
    auto& font = vlw[(int)f];
    _s.setFont(&font);
    _s.setTextColor(c);
    _s.setTextDatum(textdatum_t::top_left);
    int pad = (f == Font::Huge || f == Font::Mega) ? 0 : (lineHeight(f) - font.ascent) / 2;
    int ty = y + pad - (font.maxAscent - font.ascent) - _oy;
    // Characters the font lacks (emoji and so on) are skipped instead of drawn as boxes.
    std::string run;
    int cx = x;
    for (size_t i = 0; i < s.size();) {
        size_t n = util::utf8Next(s, i);
        if (charWidth(util::utf8At(s, i), f)) run.append(s, i, n - i);
        i = n;
    }
    if (!run.empty()) _s.drawString(run.c_str(), cx, ty);
    return w;
}
int Gfx::textFit(int x, int y, int maxW, const std::string& s, Font f, uint32_t c, Align a) {
    if (width(s, f) <= maxW) return text(x, y, s, f, c, a);
    int room = maxW - charWidth(0x2026, f), w = 0;
    size_t i = 0;
    while (i < s.size()) {
        int cw = charWidth(util::utf8At(s, i), f);
        if (w + cw > room) break;
        w += cw;
        i = util::utf8Next(s, i);
    }
    while (i > 0 && s[i - 1] == ' ') i--;
    return text(x, y, s.substr(0, i) + "\xE2\x80\xA6", f, c, a);
}
void Gfx::clip(int x, int y, int w, int h) { _s.setClipRect(x + _tx, y - _oy, w, h); }
void Gfx::unclip() { _s.clearClipRect(); }
