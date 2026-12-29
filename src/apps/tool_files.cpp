#include "tools.h"
#include "../core/storage.h"
#include "../core/util.h"
#include <algorithm>

// A file manager for the SD card: browse folders, see sizes, rename, delete
// and make folders. Delete on a folder removes it and everything inside.
class FilesTool : public Tool {
    std::string _dir = "";                 // "" is the card root; children are "/name"
    std::vector<storage::Entry> _entries;
    List _list;

    static std::string human(int64_t b) {
        if (b < 0) return "";
        if (b < 1024) return util::format("%lld B", (long long)b);
        if (b < 1024 * 1024) return util::format("%.1f KB", b / 1024.0);
        return util::format("%.1f MB", b / 1048576.0);
    }
    std::string child(const std::string& name) const { return _dir + "/" + name; }
    void reload() {
        _entries = storage::list(_dir.empty() ? "/" : _dir, 500);
        std::sort(_entries.begin(), _entries.end(), [](const storage::Entry& a, const storage::Entry& b) {
            if (a.dir != b.dir) return a.dir;                       // folders first
            return util::naturalCompare(a.name.c_str(), b.name.c_str()) < 0;
        });
        _list.setCount(_entries.size());
        if (_list.sel >= (int)_entries.size()) _list.select(0);
        shell::dirty();
    }
    void removeTree(const std::string& p) {                        // recursive delete
        for (auto& e : storage::list(p, 500)) {
            if (e.dir) removeTree(p + "/" + e.name);
            else storage::remove(p + "/" + e.name);
        }
        storage::remove(p);
    }
public:
    const char* name() const override { return "Files"; }
    Icon icon() const override { return Icon::HardDrive; }
    const char* blurb() const override { return "Browse the SD card"; }
    const char* help() const override { return "Enter\tOpen folder\nN\tNew folder\nR\tRename\nX\tDelete\nDel\tUp / back\n"; }
    std::string status() const override { return _dir.empty() ? "" : _dir; }
    void open() override { reload(); }
    bool key(const Key& k) override {
        if (_list.key(k, _list.rowsIn(112))) return true;
        int i = _list.sel;
        bool has = i >= 0 && i < (int)_entries.size();
        if (k.code == K::Enter && has && _entries[i].dir) { _dir = child(_entries[i].name); _list.select(0); reload(); return true; }
        if (k.code == K::Enter && has) { shell::toast(human(storage::size(child(_entries[i].name))), Icon::Info); return true; }
        if (k.code == K::Back) {
            if (_dir.empty()) return false;                        // leave the tool at the root
            size_t s = _dir.rfind('/'); _dir = s == std::string::npos ? "" : _dir.substr(0, s);
            _list.select(0); reload(); return true;
        }
        if (k.is('n')) {
            shell::Prompt p; p.title = "New folder"; p.hint = "Name"; p.maxLen = 48;
            shell::prompt(p, [this](const std::string& v) {
                std::string n = util::trim(v);
                if (!n.empty()) { storage::makeDirs(child(n)); reload(); }
            });
            return true;
        }
        if (k.is('r') && has) {
            std::string old = _entries[i].name;
            shell::Prompt p; p.title = "Rename"; p.value = old; p.maxLen = 48;
            shell::prompt(p, [this, old](const std::string& v) {
                std::string n = util::trim(v);
                if (!n.empty() && n != old) {
                    if (storage::rename(child(old), child(n))) reload();
                    else shell::toast("Could not rename", Icon::TriangleAlert);
                }
            });
            return true;
        }
        if (k.is('x') && has) {
            auto e = _entries[i];
            std::string p = child(e.name);
            shell::confirm(e.dir ? "Delete folder?" : "Delete file?", e.name + (e.dir ? "  and everything in it" : ""), "Delete", [this, p, dir = e.dir] {
                if (dir) removeTree(p); else storage::remove(p);
                reload();
            });
            return true;
        }
        return true;
    }
    void draw(Gfx& g) override {
        if (!storage::available()) { ui::empty(g, Icon::HardDrive, "No card", "Insert a microSD card."); return; }
        g.text(10, shell::TOP + 2, _dir.empty() ? "SD card  /" : ("SD" + _dir), Font::Small, TH.faint);
        if (_entries.empty()) { ui::empty(g, Icon::Folder, "Empty", "Nothing here. N makes a folder."); return; }
        _list.draw(g, shell::TOP + 16, 96, [&](int i) {
            Row r;
            auto& e = _entries[i];
            r.title = e.name;
            r.icon = e.dir ? Icon::Folder : Icon::Hash;
            r.right = e.dir ? "" : human(storage::size(child(e.name)));
            return r;
        });
    }
};
Tool* filesTool() { static FilesTool t; return &t; }
