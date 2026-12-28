#include "apps.h"
#include "../core/storage.h"
#include "../core/tz.h"
#include "../core/util.h"
#include <algorithm>
#include <string.h>

// Notes are plain .txt files in /Notes, so they open anywhere.
class Notes : public App {
    static constexpr size_t kMax = 12000;
    struct Item { std::string file, title; };
    std::vector<Item> _items;
    List _list;
    bool _editing = false, _changed = false;
    std::string _file, _text;
    size_t _cur = 0;
    int _top = 0, _goalX = -1;
    uint32_t _changedAt = 0;
    struct Line { size_t a, b; };
    std::vector<Line> _lines;          // from the last draw, used by Up and Down
    Gfx* _g = nullptr;

    void reload() {
        _items.clear();
        for (auto& e : storage::list("/Notes", 200)) {
            if (e.dir || !util::endsWithNoCase(e.name, ".txt")) continue;
            std::string head;
            storage::readAll("/Notes/" + e.name, head, 80);
            head = util::trim(head);
            head = head.substr(0, head.find('\n'));
            while (!head.empty() && !util::validUtf8(head)) head.pop_back();
            _items.push_back({e.name, head.empty() ? e.name.substr(0, e.name.size() - 4) : head});
        }
        std::sort(_items.begin(), _items.end(), [](const Item& a, const Item& b) { return util::naturalCompare(b.file.c_str(), a.file.c_str()) < 0; });
        _list.setCount(_items.size() + 1);
    }
    static std::string newName() {
        if (int64_t t = hal::epoch()) {
            Civil c = tz::toLocal(t);
            return util::format("%04d-%02d-%02d %02d%02d%02d.txt", c.year, c.month, c.day, c.hour, c.min, c.sec);
        }
        for (int i = 1;; i++) { std::string n = util::format("Note %d.txt", i); if (!storage::exists("/Notes/" + n)) return n; }
    }
    void edit(const std::string& file) {
        _file = file;
        _text.clear();
        if (!file.empty() && storage::readAll("/Notes/" + file, _text, kMax + 1) && _text.size() > kMax) {
            _text.clear();             // saving would cut the end off
            shell::toast("That note is too long to edit here", Icon::TriangleAlert);
            return;
        }
        _text.erase(std::remove(_text.begin(), _text.end(), '\r'), _text.end());
        _cur = _text.size();
        _top = 0; _goalX = -1;
        _lines.clear();
        _editing = true; _changed = false;
    }
    bool save() {
        if (!_changed) return true;
        if (_file.empty()) {
            if (util::trim(_text).empty()) return true;
            _file = newName();
        }
        if (!storage::writeAll("/Notes/" + _file, _text)) { shell::toast("Not saved. Is the card full?", Icon::TriangleAlert); _changedAt = hal::ms(); return false; }
        _changed = false;
        return true;
    }
    void layout(Gfx& g) { _lines.clear(); ui::wrap(g, _text, Font::Body, 218, [&](size_t a, size_t b) { _lines.push_back({a, b}); }); }
    int lineOf(size_t pos) const {
        for (size_t i = _lines.size(); i-- > 0;) if (pos >= _lines[i].a) return i;
        return 0;
    }
    void vertical(int d) {
        if (!_g || _lines.empty()) return;
        int l = lineOf(_cur), n = l + d;
        if (_goalX < 0) _goalX = _g->width(_text.substr(_lines[l].a, _cur - _lines[l].a), Font::Body);
        if (n < 0) { _cur = 0; return; }
        if (n >= (int)_lines.size()) { _cur = _text.size(); return; }
        size_t p = _lines[n].a, end = _lines[n].b;
        bool soft = end < _text.size() && _text[end] != '\n';
        int x = 0;
        while (p < end) {
            size_t q = util::utf8Next(_text, p);
            int w = _g->charWidth(util::utf8At(_text, p), Font::Body);
            if (x + w / 2 > _goalX || (soft && q >= end)) break;
            x += w; p = q;
        }
        _cur = p;
    }
public:
    const char* title() const override { return "Notes"; }
    Icon icon() const override { return Icon::NotebookPen; }
    bool wantsText() const override { return _editing; }
    std::string subtitle() const override { return _editing ? (_changed ? "Editing" : "Saved") : ""; }
    const char* help() const override { return "Enter\tOpen\nN\tNew note\nX\tDelete\nEsc\tSave & close\n"; }
    void open() override { reload(); }
    void close() override { if (_editing) { save(); _editing = false; } _text.clear(); _text.shrink_to_fit(); _lines.clear(); }
    void tick() override { if (_editing && _changed && hal::ms() - _changedAt > 4000) { save(); shell::dirty(); } }
    bool key(const Key& k) override {
        if (!_editing) {
            if (_list.key(k, _list.rowsIn(112))) return true;
            if (k.is('n') || (k.code == K::Enter && _list.sel == 0)) {
                if (!storage::available()) shell::toast("No storage found", Icon::TriangleAlert); else edit("");
                return true;
            }
            if (k.code == K::Enter) { edit(_items[_list.sel - 1].file); return true; }
            if (k.is('x') && _list.sel > 0) {
                auto it = _items[_list.sel - 1];
                shell::confirm("Delete note?", it.title, "Delete", [this, it] { storage::remove("/Notes/" + it.file); reload(); });
                return true;
            }
            return false;
        }
        int keep = _goalX;
        _goalX = -1;
        auto insert = [&](const char* s) {
            size_t n = strlen(s);
            if (_text.size() + n > kMax) { shell::toast("This note is full", Icon::TriangleAlert); return; }
            _text.insert(_cur, s); _cur += n; _changed = true; _changedAt = hal::ms();
        };
        switch (k.code) {
            case K::Esc: if (save()) { _editing = false; reload(); } return true;
            case K::Char: { char s[2] = {k.ch, 0}; insert(s); return true; }
            case K::Enter: insert("\n"); return true;
            case K::Tab: insert("  "); return true;
            case K::Back:
                if (_cur > 0) { size_t p = util::utf8Prev(_text, _cur); _text.erase(p, _cur - p); _cur = p; _changed = true; _changedAt = hal::ms(); }
                return true;
            case K::Left: _cur = util::utf8Prev(_text, _cur); return true;
            case K::Right: _cur = util::utf8Next(_text, _cur); return true;
            case K::Up: _goalX = keep; vertical(-1); return true;
            case K::Down: _goalX = keep; vertical(1); return true;
            default: return false;
        }
    }
    void draw(Gfx& g) override {
        _g = &g;
        if (!_editing) {
            _list.draw(g, 21, 112, [&](int i) {
                Row r;
                if (i == 0) { r.icon = Icon::Plus; r.iconColor = TH.accent; r.title = "New note"; return r; }
                r.icon = Icon::NotebookPen;
                r.title = _items[i - 1].title;
                return r;
            });
            return;
        }
        layout(g);
        const int lh = 18, vis = 6;
        int l = lineOf(_cur);
        if (l < _top) _top = l;
        if (l >= _top + vis) _top = l - vis + 1;
        if (_text.empty()) g.text(14, 23, "Start typing\xE2\x80\xA6", Font::Body, TH.faint);
        for (int i = 0; i < vis && _top + i < (int)_lines.size(); i++) {
            auto& ln = _lines[_top + i];
            int y = 22 + i * lh;
            g.text(10, y, _text.substr(ln.a, ln.b - ln.a), Font::Body, TH.text);
            if (_top + i == l) g.rect(10 + g.width(_text.substr(ln.a, _cur - ln.a), Font::Body), y + 2, 2, 15, TH.accent);
        }
        if ((int)_lines.size() > vis) {
            int h = std::max(12, 108 * vis / (int)_lines.size());
            g.rrect(235, 22 + (108 - h) * _top / ((int)_lines.size() - vis), 3, h, 1, TH.faint);
        }
    }
};
App* notesApp() { static Notes a; return &a; }
