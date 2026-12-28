// Runs a Lua app. The script defines draw(), and optionally on_key(k), on_tick()
// and on_open(). A small API (screen.*, m5.*) is exposed; see the examples.
#pragma once
#include <string>
#include "../core/shell.h"

struct lua_State;

class ScriptApp : public App {
public:
    bool load(const std::string& path, const std::string& name);
    void unload();
    const std::string& error() const { return _err; }

    const char* title() const override { return _name.c_str(); }
    Icon icon() const override { return Icon::Zap; }
    std::string subtitle() const override { return _err.empty() ? "" : "Error"; }
    bool animating() const override { return _animate; }
    void open() override;
    void close() override;
    void tick() override;
    bool key(const Key& k) override;
    void draw(Gfx& g) override;

    // For the bindings.
    Gfx* gfx() { return _g; }
    void setAnimate(bool a) { _animate = a; }
    void requestExit() { _exit = true; }
    void fault(const std::string& e);

private:
    bool has(const char* fn);
    bool callNoArgs(const char* fn);
    lua_State* _lua = nullptr;
    std::string _name, _path, _err;
    Gfx* _g = nullptr;
    bool _animate = false, _exit = false;
};
