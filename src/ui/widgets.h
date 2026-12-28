#pragma once
#include <functional>
#include <string>
#include "../hal/hal.h"
#include "gfx.h"

struct Row {
    std::string title;
    std::string sub;              // second line, only drawn in tall rows
    std::string right;
    Icon icon = Icon::None;
    uint32_t iconColor = 0;       // 0 = automatic
    bool strong = false;          // e.g. the playing track
    int dot = -1;                 // colour dot index, -1 = none
};

// Scrolling list. Rows are produced on demand so long lists cost no memory.
class List {
public:
    int count = 0, sel = 0, top = 0;
    int rowH = 22;
    void setCount(int n);
    void select(int i);
    bool key(const Key& k, int visibleRows);      // true if the selection moved
    void draw(Gfx& g, int y, int h, const std::function<Row(int)>& row);
    int rowsIn(int h) const { return h / rowH; }
private:
    void clampTop(int visible);
};

// Single-line text field with a cursor.
class TextField {
public:
    std::string value;
    size_t cursor = 0;
    size_t maxLen = 200;
    bool secret = false;
    void set(const std::string& v) { value = v; cursor = v.size(); }
    bool key(const Key& k);
    void draw(Gfx& g, int x, int y, int w, const std::string& hint);
};

namespace ui {
uint32_t dotColor(int i);
void progress(Gfx& g, int x, int y, int w, int h, int permille);
void empty(Gfx& g, Icon icon, const std::string& title, const std::string& hint);   // full-area message
void chip(Gfx& g, int xRight, int y, const std::string& s);                        // small label, right-aligned
void volume(Gfx& g, int x, int y, int w);                                          // speaker icon + level bar, reads settings
// Word-wraps text; calls fn(line start, line end) in byte offsets.
void wrap(Gfx& g, const std::string& s, Font f, int width, const std::function<void(size_t, size_t)>& fn);
}
