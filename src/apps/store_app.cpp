#include "apps.h"
#include "../core/settings.h"
#include "../core/storage.h"
#include "../core/util.h"
#include "../net/http.h"
#include "../net/jobs.h"
#include "../net/wifi.h"
#include "../script/script.h"
#include <ArduinoJson.h>
#include <memory>

// Lua apps: run what's on the card, or browse a GitHub catalog and install more.
class Store : public App {
    enum View { Installed, Browse } _view = Installed;
    List _list;
    ScriptApp _script;
    struct Item { std::string name, file, author, desc; };
    std::vector<Item> _catalog, _local;
    bool _busy = false;
    std::string _err;
    int _ver = 0;

    static std::string base() { return settings::get("apps_repo", "https://raw.githubusercontent.com/StefCoders/m5puter-phone/modern-rewrite/apps/"); }
    static std::string nameOf(const std::string& file) {
        std::string n = file.substr(0, file.rfind('.'));
        if (!n.empty()) n[0] = toupper((uint8_t)n[0]);
        for (auto& c : n) if (c == '-' || c == '_') c = ' ';
        return n;
    }
    void scanLocal() {
        _local.clear();
        for (auto& e : storage::list("/apps", 100))
            if (!e.dir && util::endsWithNoCase(e.name, ".lua")) _local.push_back({nameOf(e.name), e.name, "", ""});
        if (_view == Installed) _list.setCount(_local.size());
    }
    void run(const std::string& file) {
        std::string nm = file.substr(0, file.rfind('.'));
        if (_script.load("/apps/" + file, nameOf(file)) || !_script.error().empty())
            shell::open(&_script);
        else shell::toast("Could not open " + file, Icon::TriangleAlert);
    }
    void fetchCatalog() {
        if (_busy) return;
        _busy = true; _err.clear(); _ver++;
        auto out = std::make_shared<std::vector<Item>>();
        auto err = std::make_shared<std::string>();
        std::string url = base() + "catalog.json";
        jobs::run([=] {
            if (!wifi::ensure()) { *err = "Could not connect to Wi-Fi"; return; }
            Http h;
            std::string body;
            if (!h.get(url) || !h.readAll(body, 32768)) { *err = "Catalog: " + h.error(); return; }
            JsonDocument d;
            if (deserializeJson(d, body)) { *err = "The catalog could not be read"; return; }
            for (JsonObject a : d["apps"].as<JsonArray>()) {
                if (out->size() >= 60) break;
                Item it;
                it.file = a["file"] | "";
                it.name = a["name"] | nameOf(it.file).c_str();
                it.author = a["author"] | "";
                it.desc = a["desc"] | "";
                if (!it.file.empty()) out->push_back(it);
            }
            if (out->empty()) *err = "The catalog is empty";
        }, [=] {
            _busy = false; _ver++;
            _err = *err;
            if (_err.empty()) { _catalog = *out; if (_view == Browse) _list.setCount(_catalog.size()); }
        });
    }
    void install(const Item& it, bool andRun) {
        if (_busy) return;
        _busy = true; _ver++;
        auto err = std::make_shared<std::string>();
        auto data = std::make_shared<std::string>();
        std::string url = base() + it.file, file = it.file;
        jobs::run([=] {
            if (!wifi::ensure()) { *err = "Could not connect to Wi-Fi"; return; }
            Http h;
            if (!h.get(url) || !h.readAll(*data, 64 * 1024)) { *err = "Download: " + h.error(); return; }
            if (data->find("function") == std::string::npos && data->find("draw") == std::string::npos) *err = "That did not look like an app";
        }, [=] {
            _busy = false; _ver++;
            if (!err->empty()) { _err = *err; shell::toast(*err, Icon::TriangleAlert); return; }
            storage::makeDirs("/apps");
            if (!storage::writeAll("/apps/" + file, *data)) { shell::toast("Could not save (card full?)", Icon::TriangleAlert); return; }
            scanLocal();
            shell::toast(nameOf(file) + " installed", Icon::Check);
            if (andRun) run(file);
        });
    }
public:
    const char* title() const override { return "Apps"; }
    Icon icon() const override { return Icon::HardDrive; }
    std::string subtitle() const override { return _busy ? "Loading\xE2\x80\xA6" : _view == Browse ? "Store" : ""; }
    const char* help() const override { return "Enter\tRun / install\nTab\tInstalled / store\nU\tRefresh store\nX\tDelete\n"; }
    void open() override { _view = Installed; scanLocal(); }
    void tick() override {
        static int seen = -1;
        if (seen != _ver) { seen = _ver; if (_view == Browse) _list.setCount(_catalog.size()); shell::dirty(); }
    }
    bool key(const Key& k) override {
        if (k.code == K::Tab) {
            _view = _view == Installed ? Browse : Installed;
            if (_view == Browse) { _list.setCount(_catalog.size()); if (_catalog.empty()) withWifi([this] { fetchCatalog(); }); }
            else scanLocal();
            _list.select(0);
            return true;
        }
        if (k.is('u') && _view == Browse) { withWifi([this] { fetchCatalog(); }); return true; }
        if (_list.key(k, _list.rowsIn(112))) return true;
        if (_view == Installed) {
            if (k.code == K::Enter && _list.count) { run(_local[_list.sel].file); return true; }
            if (k.is('x') && _list.count) {
                auto f = _local[_list.sel].file;
                shell::confirm("Delete app?", nameOf(f), "Delete", [this, f] { storage::remove("/apps/" + f); scanLocal(); });
                return true;
            }
        } else {
            if (k.code == K::Enter && _list.count) { withWifi([this] { install(_catalog[_list.sel], true); }); return true; }
        }
        return false;
    }
    void draw(Gfx& g) override {
        if (_view == Installed) {
            if (_local.empty()) { ui::empty(g, Icon::HardDrive, "No apps yet", "Press Tab to open the store and install some, or drop .lua files in an /apps folder on the card."); return; }
            _list.rowH = 24;
            _list.draw(g, 21, 112, [&](int i) { Row r; r.icon = Icon::Zap; r.title = _local[i].name; r.right = "run"; return r; });
            return;
        }
        if (_catalog.empty()) {
            ui::empty(g, Icon::HardDrive, _busy ? "Loading store\xE2\x80\xA6" : _err.empty() ? "Store empty" : "Store unavailable",
                      _err.empty() ? "Press U to refresh." : _err + ". Press U to retry.");
            return;
        }
        _list.rowH = 34;
        _list.draw(g, 21, 112, [&](int i) {
            Row r;
            bool have = false;
            for (auto& l : _local) have |= l.file == _catalog[i].file;
            r.icon = have ? Icon::Check : Icon::Plus;
            r.iconColor = have ? TH.good : TH.accent;
            r.title = _catalog[i].name;
            r.sub = _catalog[i].desc.empty() ? ("by " + _catalog[i].author) : _catalog[i].desc;
            return r;
        });
    }
};
App* storeApp() { static Store a; return &a; }
