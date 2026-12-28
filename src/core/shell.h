// The shell owns the apps, routes keys, draws the status bar and dialogs, and
// decides when the screen and the chip may sleep.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "../ui/gfx.h"
#include "../ui/widgets.h"

class App {
public:
    virtual ~App() {}
    virtual const char* title() const = 0;
    virtual Icon icon() const = 0;
    virtual void open() {}
    virtual void close() {}
    virtual bool key(const Key&) { return false; }        // unhandled Back/Esc goes home
    virtual void tick() {}                                // called often while open
    virtual void draw(Gfx& g) = 0;                        // content starts at Gfx y = shell::TOP
    virtual bool wantsText() const { return false; }      // keys type instead of navigating
    virtual bool ownStatusBar() const { return false; }
    virtual bool animating() const { return false; }      // true to get frequent redraws
    virtual std::string subtitle() const { return ""; }   // replaces the title in the status bar
    virtual const char* help() const { return ""; }       // "key\tmeaning\n..."
};

namespace shell {
constexpr int TOP = 20;
void splash();                             // first; also sets up drawing
void begin(const std::vector<App*>& apps, App* home);
void loop();
void dirty();
void open(App* app);
void home();
App* current();
const std::vector<App*>& apps();

void toast(const std::string& text, Icon icon = Icon::Info);
struct Prompt { std::string title, value, hint; bool secret = false; size_t maxLen = 200; };
void prompt(const Prompt& p, std::function<void(const std::string&)> done);
void confirm(const std::string& title, const std::string& body, const std::string& ok, std::function<void()> yes);
void choose(const std::string& title, std::vector<std::string> items, int selected, std::function<void(int)> done);
void busy(const std::string& text);        // blocking message; Esc hides it
void closeDialog();

int statusIcons(Gfx& g);                   // right part of the status bar; returns its left edge
std::string clockText();
void applyPowerSettings();
}
