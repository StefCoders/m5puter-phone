#include "script.h"
#include "../core/storage.h"
#include "../core/tz.h"
#include "../core/util.h"
#include "../hal/hal.h"
#include "../ui/widgets.h"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

// The running app is stashed in the Lua state's extra space so C bindings find it.
static ScriptApp*& self(lua_State* L) { return *(ScriptApp**)lua_getextraspace(L); }
static Gfx* G(lua_State* L) { return self(L)->gfx(); }
static uint32_t col(lua_State* L, int i, uint32_t fallback) { return (uint32_t)(long)luaL_optnumber(L, i, fallback); }
static Font font(lua_State* L, int i) { int f = (long)luaL_optnumber(L, i, 1); return (Font)(f < 0 ? 0 : f > 3 ? 3 : f); }

// ---- screen.* drawing (valid only inside draw) ----
static int s_fill(lua_State* L) { if (auto* g = G(L)) g->rect(0, shell::TOP, Gfx::W, Gfx::H, col(L, 1, TH.bg)); return 0; }
static int s_text(lua_State* L) {
    auto* g = G(L); if (!g) return 0;
    int x = (long)luaL_checknumber(L, 1), y = (long)luaL_checknumber(L, 2);
    const char* s = luaL_checkstring(L, 3);
    int w = g->text(x, y, s, font(L, 5), col(L, 4, TH.text));
    lua_pushinteger(L, w); return 1;
}
static int s_textc(lua_State* L) {   // centered
    auto* g = G(L); if (!g) return 0;
    g->text((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), luaL_checkstring(L, 3), font(L, 5), col(L, 4, TH.text), Align::Center);
    return 0;
}
static int s_rect(lua_State* L) { if (auto* g = G(L)) g->rect((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), (long)luaL_checknumber(L, 3), (long)luaL_checknumber(L, 4), col(L, 5, TH.text)); return 0; }
static int s_rrect(lua_State* L) { if (auto* g = G(L)) g->rrect((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), (long)luaL_checknumber(L, 3), (long)luaL_checknumber(L, 4), (long)luaL_checknumber(L, 5), col(L, 6, TH.text)); return 0; }
static int s_circle(lua_State* L) { if (auto* g = G(L)) g->circle((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), (long)luaL_checknumber(L, 3), col(L, 4, TH.text)); return 0; }
static int s_gradient(lua_State* L) { if (auto* g = G(L)) g->gradient((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), (long)luaL_checknumber(L, 3), (long)luaL_checknumber(L, 4), (long)luaL_checknumber(L, 5), col(L, 6, TH.accent), col(L, 7, TH.accent2)); return 0; }
static int s_width(lua_State* L) { lua_pushinteger(L, self(L)->gfx() ? self(L)->gfx()->width(luaL_checkstring(L, 1), font(L, 2)) : 0); return 1; }
static int s_rgb(lua_State* L) { lua_pushinteger(L, ((long)luaL_checknumber(L, 1) & 255) << 16 | ((long)luaL_checknumber(L, 2) & 255) << 8 | ((long)luaL_checknumber(L, 3) & 255)); return 1; }
static int s_mix(lua_State* L) { lua_pushinteger(L, theme::mix((long)luaL_checknumber(L, 1), (long)luaL_checknumber(L, 2), (long)luaL_checknumber(L, 3))); return 1; }

// ---- m5.* system ----
static int m_millis(lua_State* L) { lua_pushinteger(L, hal::ms()); return 1; }
static int m_epoch(lua_State* L) { lua_pushinteger(L, hal::epoch()); return 1; }
static int m_clock(lua_State* L) { lua_pushstring(L, shell::clockText().c_str()); return 1; }
static int m_time(lua_State* L) {
    Civil c = tz::toLocal(hal::epoch());
    lua_newtable(L);
    auto set = [&](const char* k, int v) { lua_pushinteger(L, v); lua_setfield(L, -2, k); };
    set("hour", c.hour); set("min", c.min); set("sec", c.sec);
    set("day", c.day); set("month", c.month); set("year", c.year); set("wday", c.weekday);
    return 1;
}
static int m_battery(lua_State* L) { lua_pushinteger(L, hal::batteryPercent()); return 1; }
static int m_toast(lua_State* L) { shell::toast(luaL_checkstring(L, 1)); return 0; }
static int m_animate(lua_State* L) { self(L)->setAnimate(lua_isnoneornil(L, 1) ? true : lua_toboolean(L, 1)); return 0; }
static int m_exit(lua_State* L) { self(L)->requestExit(); return 0; }
static int m_save(lua_State* L) {
    std::string n = luaL_checkstring(L, 1); size_t len; const char* d = luaL_checklstring(L, 2, &len);
    for (char ch : n) if (!isalnum((uint8_t)ch) && ch != '.' && ch != '-' && ch != '_') return 0;
    lua_pushboolean(L, storage::writeAll("/apps/data/" + n, std::string(d, len))); return 1;
}
static int m_load(lua_State* L) {
    std::string n = luaL_checkstring(L, 1), out;
    for (char ch : n) if (!isalnum((uint8_t)ch) && ch != '.' && ch != '-' && ch != '_') { lua_pushnil(L); return 1; }
    if (storage::readAll("/apps/data/" + n, out, 8192)) lua_pushlstring(L, out.data(), out.size());
    else lua_pushnil(L);
    return 1;
}

static void setInt(lua_State* L, const char* k, lua_Integer v) { lua_pushinteger(L, v); lua_setfield(L, -2, k); }
static void setFn(lua_State* L, const char* k, lua_CFunction f) { lua_pushcfunction(L, f); lua_setfield(L, -2, k); }

static void openApi(lua_State* L) {
    lua_newtable(L);                 // screen
    setFn(L, "fill", s_fill); setFn(L, "text", s_text); setFn(L, "textc", s_textc);
    setFn(L, "rect", s_rect); setFn(L, "rrect", s_rrect); setFn(L, "circle", s_circle);
    setFn(L, "gradient", s_gradient); setFn(L, "width", s_width); setFn(L, "rgb", s_rgb); setFn(L, "mix", s_mix);
    setInt(L, "W", Gfx::W); setInt(L, "H", Gfx::H); setInt(L, "TOP", shell::TOP);
    setInt(L, "SMALL", 0); setInt(L, "BODY", 1); setInt(L, "BOLD", 2); setInt(L, "HUGE", 3);
    setInt(L, "BG", TH.bg); setInt(L, "SURFACE", TH.surface); setInt(L, "RAISED", TH.raised);
    setInt(L, "TEXT", TH.text); setInt(L, "MUTED", TH.muted); setInt(L, "FAINT", TH.faint);
    setInt(L, "ACCENT", TH.accent); setInt(L, "ACCENT2", TH.accent2); setInt(L, "GOOD", TH.good); setInt(L, "BAD", TH.bad);
    lua_setglobal(L, "screen");

    lua_newtable(L);                 // m5
    setFn(L, "millis", m_millis); setFn(L, "epoch", m_epoch); setFn(L, "clock", m_clock); setFn(L, "time", m_time);
    setFn(L, "battery", m_battery); setFn(L, "toast", m_toast); setFn(L, "animate", m_animate); setFn(L, "exit", m_exit);
    setFn(L, "save", m_save); setFn(L, "load", m_load);
    lua_setglobal(L, "m5");
}

bool ScriptApp::load(const std::string& path, const std::string& name) {
    unload();
    _path = path; _name = name; _err.clear();
    std::string code;
    if (!storage::readAll(path, code, 64 * 1024)) { _err = "Could not read " + name; return false; }
    _lua = luaL_newstate();
    if (!_lua) { _err = "Out of memory"; return false; }
    self(_lua) = this;
    // Only safe libraries, so a store app cannot touch the filesystem or system.
    static const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table},
        {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {nullptr, nullptr}};
    for (auto* l = libs; l->name; l++) { luaL_requiref(_lua, l->name, l->func, 1); lua_pop(_lua, 1); }
    openApi(_lua);
    if (luaL_loadbuffer(_lua, code.c_str(), code.size(), ("@" + name).c_str()) || lua_pcall(_lua, 0, 0, 0)) {
        _err = lua_tostring(_lua, -1) ? lua_tostring(_lua, -1) : "Load error";
        return true;   // keep the app so it can show the error
    }
    return true;
}
void ScriptApp::unload() { if (_lua) { lua_close(_lua); _lua = nullptr; } _animate = false; }
void ScriptApp::fault(const std::string& e) { _err = e; _animate = false; }

bool ScriptApp::has(const char* fn) {
    lua_getglobal(_lua, fn);
    bool ok = lua_isfunction(_lua, -1);
    lua_pop(_lua, 1);
    return ok;
}
bool ScriptApp::callNoArgs(const char* fn) {
    if (!_lua || !_err.empty()) return false;
    lua_getglobal(_lua, fn);
    if (!lua_isfunction(_lua, -1)) { lua_pop(_lua, 1); return false; }
    if (lua_pcall(_lua, 0, 0, 0)) { fault(lua_tostring(_lua, -1) ? lua_tostring(_lua, -1) : "error"); lua_pop(_lua, 1); return false; }
    return true;
}
void ScriptApp::open() { _exit = false; callNoArgs("on_open"); }
void ScriptApp::close() { callNoArgs("on_close"); }
void ScriptApp::tick() {
    callNoArgs("on_tick");
    if (_exit) { _exit = false; shell::home(); }
}
bool ScriptApp::key(const Key& k) {
    if (!_err.empty()) return false;         // let Back/Esc leave an errored app
    if (!_lua || !has("on_key")) return false;
    lua_getglobal(_lua, "on_key");
    char buf[8] = {0};
    const char* name = buf;
    switch (k.code) {
        case K::Up: name = "up"; break; case K::Down: name = "down"; break;
        case K::Left: name = "left"; break; case K::Right: name = "right"; break;
        case K::Enter: name = "enter"; break; case K::Back: name = "back"; break;
        case K::Esc: name = "esc"; break; case K::Tab: name = "tab"; break;
        case K::Char: buf[0] = k.ch; break; default: lua_pop(_lua, 1); return false;
    }
    lua_pushstring(_lua, name);
    if (lua_pcall(_lua, 1, 1, 0)) { fault(lua_tostring(_lua, -1) ? lua_tostring(_lua, -1) : "error"); lua_pop(_lua, 1); return true; }
    bool handled = lua_toboolean(_lua, -1);
    lua_pop(_lua, 1);
    if (_exit) { _exit = false; shell::home(); return true; }
    return handled;
}
void ScriptApp::draw(Gfx& g) {
    if (!_err.empty()) { ui::empty(g, Icon::TriangleAlert, "App error", _err); return; }
    if (!_lua) return;
    _g = &g;
    lua_getglobal(_lua, "draw");
    if (lua_isfunction(_lua, -1)) {
        if (lua_pcall(_lua, 0, 0, 0)) { fault(lua_tostring(_lua, -1) ? lua_tostring(_lua, -1) : "draw error"); lua_pop(_lua, 1); }
    } else lua_pop(_lua, 1);
    _g = nullptr;
}
