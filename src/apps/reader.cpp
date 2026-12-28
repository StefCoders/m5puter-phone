#include "apps.h"
#include "../core/storage.h"
#include "../core/util.h"
#include <vector>
#include <stdio.h>

// A paginated reader for plain-text books (.txt / .md) kept in a "Books" folder
// on the card. Pages are wrapped and drawn straight from the file a few KB at a
// time, so a whole novel costs almost no RAM. The reading position is
// bookmarked per file, so you pick up where you left off.
class Reader : public App {
    enum View { Browse, Read } _view = Browse;
    List _list;
    std::vector<storage::Entry> _books;
    std::string _name;                 // open book's file name
    FILE* _f = nullptr;
    uint32_t _size = 0, _pos = 0;      // byte offset of the current page's first char
    std::vector<uint32_t> _back;       // page-start offsets, for going back
    uint32_t _pageBytes = 0;           // bytes the last drawn page used (set in draw)
    int _font = 1;                     // 0 = small, 1 = body

    static std::string dir() { return "/Books"; }
    std::string posFile() const { return dir() + "/.pos/" + _name + ".txt"; }
    static bool isBook(const std::string& n) {
        return util::endsWithNoCase(n, ".txt") || util::endsWithNoCase(n, ".md") || util::endsWithNoCase(n, ".text");
    }
    Font font() const { return _font ? Font::Body : Font::Small; }

    void scan() {
        _books.clear();
        for (auto& e : storage::list(dir(), 300))
            if (!e.dir && isBook(e.name)) _books.push_back(e);
        _list.setCount(_books.size());
    }
    void closeBook() {
        if (_f) { saveBookmark(); fclose(_f); _f = nullptr; }
    }
    void saveBookmark() {
        if (_name.empty()) return;
        storage::makeDirs(dir() + "/.pos");
        storage::writeAll(posFile(), std::to_string(_pos));
    }
    void openBook(int i) {
        if (i < 0 || i >= (int)_books.size()) return;
        closeBook();
        _name = _books[i].name;
        _f = fopen(storage::path(dir() + "/" + _name).c_str(), "rb");
        if (!_f) { shell::toast("Could not open the book", Icon::TriangleAlert); _name.clear(); return; }
        fseek(_f, 0, SEEK_END); _size = ftell(_f);
        std::string saved;
        _pos = storage::readAll(posFile(), saved, 32) && !saved.empty() ? (uint32_t)strtoul(saved.c_str(), nullptr, 10) : 0;
        if (_pos > _size) _pos = 0;
        _back.clear();
        _view = Read;
    }
    void next() {
        if (!_f || _pos + _pageBytes >= _size || !_pageBytes) return;
        _back.push_back(_pos);
        _pos += _pageBytes;
        shell::dirty();
    }
    void prev() {
        if (_back.empty()) return;
        _pos = _back.back(); _back.pop_back();
        shell::dirty();
    }
public:
    const char* title() const override { return "Reader"; }
    Icon icon() const override { return Icon::BookOpen; }
    void open() override { if (_view == Browse) scan(); }
    void close() override { closeBook(); _view = Browse; }
    const char* help() const override {
        return "Enter\tOpen book\nSpace / \xE2\x86\x92\tNext page\n\xE2\x86\x90\tPrevious page\nF\tText size\nDel\tBack\n";
    }
    std::string subtitle() const override { return _view == Read ? bookTitle() : ""; }
    std::string bookTitle() const {
        std::string s = _name;
        for (auto e : {".txt", ".md", ".text"}) { auto p = util::lower(s).rfind(e); if (p != std::string::npos) { s = s.substr(0, p); break; } }
        for (auto& c : s) if (c == '_') c = ' ';     // underscores read as spaces
        return s;
    }

    bool key(const Key& k) override {
        if (_view == Browse) {
            if (_list.key(k, _list.rowsIn(112))) return true;
            if (k.code == K::Enter) { openBook(_list.sel); return true; }
            if (k.code == K::Back || k.code == K::Esc) return false;
            return true;
        }
        // Read view
        if (k.code == K::Back || k.code == K::Esc) { closeBook(); _view = Browse; scan(); return true; }
        if (k.is(' ') || k.code == K::Right || k.code == K::Down) { next(); return true; }
        if (k.code == K::Left || k.code == K::Up) { prev(); return true; }
        if (k.is('f')) { _font ^= 1; shell::dirty(); return true; }
        return true;
    }
    void draw(Gfx& g) override {
        if (_view == Browse) { drawBrowse(g); return; }
        drawPage(g);
    }
private:
    void drawBrowse(Gfx& g) {
        if (!storage::available()) { ui::empty(g, Icon::BookOpen, "No card", "Insert a microSD card and make a folder called Books."); return; }
        if (_books.empty()) { ui::empty(g, Icon::BookOpen, "No books", "Put .txt or .md files in a folder called Books on the card."); return; }
        _list.draw(g, shell::TOP + 1, 112, [&](int i) {
            Row r; r.icon = Icon::BookOpen; r.title = _books[i].name;
            return r;
        });
    }
    void drawPage(Gfx& g) {
        if (!_f) { _view = Browse; return; }
        int lh = Gfx::lineHeight(font());
        int startY = shell::TOP + 4;
        int maxLines = (Gfx::H - startY - 12) / lh;
        if (maxLines < 1) maxLines = 1;
        const int x0 = 12, maxW = Gfx::W - 24;

        char buf[6144];
        fseek(_f, _pos, SEEK_SET);
        size_t n = fread(buf, 1, sizeof buf, _f);

        std::vector<std::string> lines;
        std::vector<size_t> starts;             // buf index where each line begins
        std::string cur; size_t curStart = 0, i = 0;
        auto emit = [&](size_t nextStart) { lines.push_back(cur); starts.push_back(curStart); cur.clear(); curStart = nextStart; };
        while (i < n && (int)lines.size() <= maxLines) {
            if (buf[i] == '\r') { i++; if (cur.empty()) curStart = i; continue; }
            if (buf[i] == '\n') { emit(i + 1); i++; continue; }
            size_t ws = i;
            while (i < n && buf[i] != ' ' && buf[i] != '\n' && buf[i] != '\r') i++;
            std::string tok(buf + ws, buf + i);
            std::string trial = cur.empty() ? tok : cur + " " + tok;
            if (!cur.empty() && g.width(trial, font()) > maxW) { emit(ws); cur = tok; curStart = ws; }
            else cur = trial;
            while (i < n && buf[i] == ' ') i++;
        }
        bool eof = _pos + n >= _size;
        if (!cur.empty() && (int)lines.size() <= maxLines) emit(i);

        int shown = (int)lines.size(); if (shown > maxLines) shown = maxLines;
        for (int l = 0; l < shown; l++) g.text(x0, startY + l * lh, lines[l], font(), TH.text);

        // Where the next page starts, and whether this is the last page.
        bool lastPage = (int)lines.size() <= maxLines && eof;
        if ((int)lines.size() > maxLines) _pageBytes = starts[maxLines];
        else _pageBytes = n;                       // the whole chunk fit on this page
        uint32_t nextPos = _pos + _pageBytes; if (nextPos > _size) nextPos = _size;

        int permille = _size ? (int)((uint64_t)nextPos * 1000 / _size) : 1000;
        if (permille > 1000) permille = 1000;
        ui::progress(g, 12, Gfx::H - 7, Gfx::W - 24, 3, permille);
        g.text(Gfx::W - 12, Gfx::H - 16, util::format("%d%%", permille / 10), Font::Small, TH.faint, Align::Right);
        if (lastPage) g.text(12, Gfx::H - 16, "End", Font::Small, TH.faint);
    }
};
Reader gReader;
App* readerApp() { return &gReader; }
