#include "widgets.h"
#include "../core/util.h"
#include "../core/settings.h"

void List::setCount(int n) {
    count = n;
    if (sel >= n) sel = n - 1;
    if (sel < 0) sel = 0;
    if (top > sel) top = sel;
}
void List::select(int i) { sel = i < 0 ? 0 : i >= count ? (count ? count - 1 : 0) : i; }
void List::clampTop(int v) {
    if (sel < top) top = sel;
    if (sel >= top + v) top = sel - v + 1;
    if (top > count - v) top = count - v;
    if (top < 0) top = 0;
}
bool List::key(const Key& k, int v) {
    if (!count) return false;
    int s = sel;
    if (k.code == K::Up) s = s > 0 ? s - 1 : (k.repeat ? 0 : count - 1);
    else if (k.code == K::Down) s = s < count - 1 ? s + 1 : (k.repeat ? s : 0);
    else if (k.code == K::Left) s = s > v ? s - v : 0;
    else if (k.code == K::Right) s = s + v < count ? s + v : count - 1;
    else return false;
    sel = s;
    clampTop(v);
    return true;
}
void List::draw(Gfx& g, int y, int h, const std::function<Row(int)>& row) {
    int v = rowsIn(h);
    clampTop(v);
    bool bar = count > v;
    int w = Gfx::W - 8 - (bar ? 5 : 0);
    for (int i = 0; i < v && top + i < count; i++) {
        int ry = y + i * rowH, idx = top + i;
        Row r = row(idx);
        bool on = idx == sel;
        if (on) g.rrect(4, ry, w, rowH - 1, 6, TH.raised);
        int x = 11, tall = rowH >= 30;
        if (r.dot >= 0) { g.circle(x + 3, ry + rowH / 2, 3, ui::dotColor(r.dot)); x += 14; }
        if (r.icon != Icon::None) {
            uint32_t c = r.iconColor ? r.iconColor : (r.strong || on) ? TH.accent : TH.muted;
            g.icon(x, ry + (rowH - 14) / 2, r.icon, c);
            x += 21;
        }
        int right = 4 + w - 7;
        if (!r.right.empty()) {
            int rw = g.width(r.right, Font::Small);
            g.text(right, ry + (rowH - 14) / 2, r.right, Font::Small, on ? TH.text : TH.muted, Align::Right);
            right -= rw + 6;
        }
        uint32_t tc = r.strong ? TH.accent : TH.text;
        if (tall && !r.sub.empty()) {
            g.textFit(x, ry + 1, right - x, r.title, Font::Body, tc);
            g.textFit(x, ry + 16, right - x, r.sub, Font::Small, TH.muted);
        } else {
            g.textFit(x, ry + (rowH - 19) / 2, right - x, r.title, r.strong ? Font::Bold : Font::Body, tc);
        }
    }
    if (bar) {
        int bh = h * v / count, by = y + (h - (bh < 10 ? 10 : bh)) * top / (count - v);
        g.rrect(Gfx::W - 5, by, 3, bh < 10 ? 10 : bh, 1, TH.faint);
    }
}

bool TextField::key(const Key& k) {
    switch (k.code) {
        case K::Char:
            if (value.size() >= maxLen) return true;
            value.insert(cursor++, 1, k.ch);
            return true;
        case K::Back:
            if (cursor > 0) { size_t p = util::utf8Prev(value, cursor); value.erase(p, cursor - p); cursor = p; }
            return true;
        case K::Left: cursor = util::utf8Prev(value, cursor); return true;
        case K::Right: cursor = util::utf8Next(value, cursor); return true;
        default: return false;
    }
}
void TextField::draw(Gfx& g, int x, int y, int w, const std::string& hint) {
    g.rrect(x, y, w, 24, 7, TH.accent);
    g.rrect(x + 1, y + 1, w - 2, 22, 6, TH.surface);
    int ix = x + 9, iw = w - 18;
    if (value.empty()) {
        g.textFit(ix + 3, y + 3, iw, hint, Font::Body, TH.faint);
        g.rect(ix, y + 5, 1, 14, TH.accent);
        return;
    }
    // The last typed character of a password stays readable while it is hidden.
    std::string shown = value;
    size_t cur = cursor;
    if (secret) {
        shown.clear();
        for (size_t i = 0; i < value.size(); i++) shown += i + 1 == value.size() && cursor == value.size() ? std::string(1, value[i]) : "\xE2\x80\xA2";
        cur = cursor == value.size() ? shown.size() : cursor * 3;
    }
    int cx = g.width(shown.substr(0, cur), Font::Body);
    int scroll = cx > iw - 4 ? cx - iw + 4 : 0;
    g.clip(ix, y, iw + 2, 24);
    g.text(ix - scroll, y + 3, shown, Font::Body, TH.text);
    g.rect(ix + cx - scroll, y + 5, 1, 14, TH.accent);
    g.unclip();
}

namespace ui {
uint32_t dotColor(int i) {
    const uint32_t c[4] = {TH.accent, TH.accent2, TH.good, 0xF2A63C};
    return c[i & 3];
}
void progress(Gfx& g, int x, int y, int w, int h, int pm) {
    if (pm < 0) pm = 0;
    if (pm > 1000) pm = 1000;
    g.rrect(x, y, w, h, h / 2, TH.raised);
    int f = w * pm / 1000;
    if (f > 0) g.gradient(x, y, f < h ? h : f, h, h / 2, TH.accent, TH.accent2);
}
void empty(Gfx& g, Icon icon, const std::string& title, const std::string& hint) {
    g.rrect(100, 28, 40, 40, 13, TH.surface);
    g.icon(109, 37, icon, TH.accent, 22);
    g.textFit(120, 74, 228, title, Font::Bold, TH.text, Align::Center);
    int y = 93;
    wrap(g, hint, Font::Small, 216, [&](size_t a, size_t b) {
        g.text(120, y, hint.substr(a, b - a), Font::Small, TH.muted, Align::Center);
        y += 14;
    });
}
void chip(Gfx& g, int xr, int y, const std::string& s) {
    int w = g.width(s, Font::Small) + 12;
    g.rrect(xr - w, y, w, 15, 5, TH.raised);
    g.text(xr - w + 6, y, s, Font::Small, TH.muted);
}
void volume(Gfx& g, int x, int y, int w) {
    int v = settings::getInt("volume", 10);                 // 0..20
    g.icon(x, y - 5, v == 0 ? Icon::VolumeX : Icon::Volume2, v == 0 ? TH.muted : TH.accent, 14);
    int bx = x + 19, bw = w - 19;
    g.rrect(bx, y, bw, 4, 2, TH.raised);
    int f = v * bw / 20;
    if (f > 0) g.gradient(bx, y, f < 4 ? 4 : f, 4, 2, TH.accent, TH.accent2);
}
void wrap(Gfx& g, const std::string& s, Font f, int width, const std::function<void(size_t, size_t)>& fn) {
    size_t start = 0, i = 0, brk = 0;
    int w = 0;
    bool haveBrk = false;
    while (i < s.size()) {
        if (s[i] == '\n') { fn(start, i); start = ++i; w = 0; haveBrk = false; continue; }
        size_t n = util::utf8Next(s, i);
        int cw = g.charWidth(util::utf8At(s, i), f);
        if (s[i] == ' ') { brk = n; haveBrk = true; }
        if (w + cw > width && i > start && s[i] != ' ') {
            size_t cut = haveBrk ? brk : i;
            fn(start, cut);
            start = cut; i = cut; w = 0; haveBrk = false;
            continue;
        }
        w += cw;
        i = n;
    }
    fn(start, s.size());
}
}
