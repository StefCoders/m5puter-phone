#include "shell.h"
#include "settings.h"
#include "storage.h"
#include "tz.h"
#include "util.h"
#include "../audio/player.h"
#include "../net/jobs.h"
#include "../net/wifi.h"
#include "../services/ble.h"
#include "../services/alarm.h"
#include "../services/queue.h"
#include "../services/ancs.h"

namespace shell {
static std::vector<App*> all;
static App *homeApp, *app;
static Gfx gfx;
static bool needsDraw = true;
static bool ringMode = false;
static uint32_t ringBeepAt = 0;
static bool callMode = false;         // incoming-call banner from ANCS
static uint32_t callBeepAt = 0;

// ---- dialogs ---------------------------------------------------------------
enum class Dlg { None, Prompt, Confirm, Choose, Busy, Help };
static Dlg dlg = Dlg::None;
static std::string dTitle, dBody, dOk, dHint;
static TextField field;
static bool canReveal = false;
static List dList;
static std::vector<std::string> dItems;
static std::function<void(const std::string&)> onText;
static std::function<void()> onYes;
static std::function<void(int)> onPick;

static std::string toastText;
static Icon toastIcon;
static uint32_t toastUntil = 0;

// ---- power -----------------------------------------------------------------
static uint32_t lastInput = 0, dimMs = 20000, offMs = 45000, sleepMs = 0, asleepSince = 0;
static uint8_t bright = 140;
static int level = 0;             // 0 on, 1 dimmed, 2 off
static int battery = -1;
static uint32_t batteryAt = 0;
static int lastMinute = -1;

void applyPowerSettings() {
    static const uint8_t kLevels[] = {20, 50, 90, 140, 200, 255};
    int b = settings::getInt("brightness", 3);
    bright = kLevels[b < 0 ? 0 : b > 5 ? 5 : b];
    offMs = settings::getInt("screen_off", 45) * 1000u;
    dimMs = offMs ? offMs / 2 : 0;
    sleepMs = settings::getInt("power_off", 60) * 60000u;
    if (level == 0) hal::brightness(bright);
}
static void setLevel(int l) {
    if (l == level) return;
    if (level == 2) { hal::screenSleep(false); needsDraw = true; }
    else if (l == 0) hal::brightness(bright);
    level = l;
    if (l == 2) { hal::brightness(0); hal::screenSleep(true); asleepSince = hal::ms(); settings::flush(); }
    else if (l == 1) hal::brightness(bright / 5 + 2);
    // When waking, the first frame is drawn before the backlight comes on.
}
static bool audioActive() { auto s = player::status().state; return s == player::Playing || s == player::Connecting; }

static void managePower() {
    uint32_t now = hal::ms();
    if (wifi::scanning() || ble::scanning()) lastInput = now;   // a scan takes seconds; stay fully awake so it isn't cut short
    uint32_t idle = now - lastInput;
    if (offMs && idle > offMs) setLevel(2);
    else if (dimMs && idle > dimMs) setLevel(1);
    else setLevel(0);

    bool ap = ringMode || alarmclock::timerRunning();
    for (auto& a : alarmclock::alarms()) ap |= a.on;
    bool working = audioActive() || jobs::busy() || wifi::active() || ringMode;
    // Decoding needs more speed than a still screen does.
    hal::cpuMhz(audioActive() ? 160 : (idle < 3000 || jobs::busy()) ? 160 : 80);
    if (level != 2 || working || hal::usbHost()) { if (working) asleepSince = now; return; }
    if (!ap && sleepMs && now - asleepSince > sleepMs) { settings::flush(); hal::deepSleep(); }
    hal::lightSleep(ap ? 15000 : 60000);
}

// ---- drawing ---------------------------------------------------------------
void dirty() { needsDraw = true; }
std::string clockText() {
    int64_t t = hal::epoch();
    if (!t) return "--:--";
    Civil c = tz::toLocal(t);
    if (settings::getInt("clock24", 1)) return util::format("%02d:%02d", c.hour, c.min);
    return util::format("%d:%02d", c.hour % 12 ? c.hour % 12 : 12, c.min);
}
int statusIcons(Gfx& g) {
    int x = 234;
    if (battery >= 0) {
        uint32_t c = battery <= 15 ? TH.bad : TH.muted;
        x -= 21;
        g.rrect(x, 5, 18, 9, 3, c);
        g.rrect(x + 1, 6, 16, 7, 2, TH.bg);
        g.rect(x + 18, 8, 2, 3, c);
        int f = battery * 14 / 100;
        g.rect(x + 2, 7, f < 1 ? 1 : f, 5, hal::usbHost() ? TH.good : c);
        std::string p = std::to_string(battery);
        x -= 4;
        g.text(x, 2, p, Font::Small, TH.muted, Align::Right);
        x -= g.width(p, Font::Small);
    }
    if (wifi::state() != wifi::Off) {
        x -= 18;
        bool on = wifi::state() == wifi::On;
        g.icon(x, 2, wifi::state() == wifi::Failed ? Icon::WifiOff : Icon::Wifi, on ? TH.accent : TH.faint);
    }
    auto st = player::status().state;
    if (st == player::Playing || st == player::Paused) {
        x -= 17;
        g.icon(x, 2, st == player::Playing ? Icon::Volume2 : Icon::Pause, st == player::Playing ? TH.accent : TH.muted);
    }
    return x;
}
static void drawStatusBar(Gfx& g) {
    int w = g.text(8, 2, clockText(), Font::Small, TH.muted);
    std::string s = app->subtitle().empty() ? app->title() : app->subtitle();
    int right = statusIcons(g);
    g.textFit(8 + w + 10, 0, right - w - 24, s, Font::Bold, TH.text);
}
static void dialogKeys(Gfx& g, const std::string& s) { g.text(120, 118, s, Font::Small, TH.faint, Align::Center); }

static void drawHelp(Gfx& g) {
    g.text(10, 4, std::string(app->title()) + " keys", Font::Bold, TH.text);
    std::string all = std::string(app->help()) + "Fn  - / =\tVolume\nSide button\tScreen on/off\nEsc\tHome\n";
    int y = 25, col = 0;
    for (size_t i = 0; i < all.size();) {
        size_t tab = all.find('\t', i), nl = all.find('\n', i);
        int x = 10 + col * 116;
        int w = g.text(x, y, all.substr(i, tab - i), Font::Small, TH.accent);
        g.textFit(x + w + 6, y, 108 - w - 6, all.substr(tab + 1, nl - tab - 1), Font::Small, TH.text);
        if (++col == 2) { col = 0; y += 15; }
        i = nl + 1;
    }
}
static void drawDialog(Gfx& g) {
    if (dlg == Dlg::Help) { drawHelp(g); return; }
    if (dlg == Dlg::Busy) {
        g.rrect(100, 32, 40, 40, 13, TH.surface);
        g.icon(109, 41, Icon::Wifi, TH.accent, 22);
        g.textFit(120, 82, 220, dBody, Font::Body, TH.text, Align::Center);
        return;
    }
    g.textFit(12, 5, 216, dTitle, Font::Bold, TH.text);
    if (dlg == Dlg::Prompt) {
        field.draw(g, 10, 40, 220, dHint);
        dialogKeys(g, canReveal ? "Enter to join  \xC2\xB7  Tab to show  \xC2\xB7  Esc" : "Enter to save  \xC2\xB7  Esc to cancel");
    } else if (dlg == Dlg::Confirm) {
        int y = 30;
        ui::wrap(g, dBody, Font::Body, 214, [&](size_t a, size_t b) { g.text(12, y, dBody.substr(a, b - a), Font::Body, TH.muted); y += 18; });
        int w = g.width(dOk, Font::Bold) + 28;
        g.rrect(230 - w, 106, w, 23, 8, TH.accent);
        g.text(230 - w / 2, 109, dOk, Font::Bold, TH.onAccent, Align::Center);
        g.text(230 - w - 12, 111, "Enter", Font::Small, TH.faint, Align::Right);
        g.text(12, 111, "Esc to cancel", Font::Small, TH.faint);
    } else if (dlg == Dlg::Choose) {
        dList.draw(g, 25, 110, [&](int i) { Row r; r.title = dItems[i]; return r; });
    }
}
static void drawToast(Gfx& g) {
    int w = g.width(toastText, Font::Small);
    if (w > 190) w = 190;
    int x = 120 - (w + 38) / 2;
    g.rrect(x - 1, 105, w + 40, 24, 12, TH.bg);
    g.rrect(x, 106, w + 38, 22, 11, TH.accent);
    g.icon(x + 9, 110, toastIcon, TH.onAccent);
    g.textFit(x + 28, 110, 190, toastText, Font::Small, TH.onAccent);
}
static void drawRing(Gfx& g) {
    auto f = alarmclock::poll();
    g.gradient(0, 0, Gfx::W, Gfx::H, 0, TH.accent, TH.accent2);
    g.icon(109, 26, Icon::Clock, TH.onAccent, 22);
    // The Huge font is digits-only, so the label uses Bold; a HH:MM sub can go Huge.
    g.text(120, 60, f.title.empty() ? "Alarm" : f.title, Font::Bold, TH.onAccent, Align::Center);
    bool timeLike = !f.sub.empty() && f.sub.find(':') != std::string::npos;
    if (!f.sub.empty()) g.text(120, timeLike ? 80 : 84, f.sub, timeLike ? Font::Huge : Font::Bold, TH.onAccent, Align::Center);
    g.text(120, 118, "Enter dismiss  \xC2\xB7  S snooze 5m", Font::Small, TH.onAccent, Align::Center);
}
static void drawCall(Gfx& g) {
    g.gradient(0, 0, Gfx::W, Gfx::H, 0, TH.good, TH.accent2);
    g.icon(109, 24, Icon::Signal, TH.onAccent, 22);
    g.text(120, 54, "Incoming call", Font::Bold, TH.onAccent, Align::Center);
    std::string who = ancs::callLabel();
    if (!who.empty()) g.text(120, 76, who, Font::Body, TH.onAccent, Align::Center);
    g.text(120, 118, "C or Esc to dismiss", Font::Small, TH.onAccent, Align::Center);
}
static void frame() {
    needsDraw = false;
    gfx.render([](Gfx& g) {
        if (callMode) drawCall(g);
        else if (ringMode) drawRing(g);
        else if (dlg != Dlg::None) drawDialog(g);
        else {
            if (!app->ownStatusBar()) drawStatusBar(g);
            app->draw(g);
        }
        if (toastUntil) drawToast(g);
    });
    if (level == 0) hal::brightness(bright);
}

// ---- dialogs API -----------------------------------------------------------
void toast(const std::string& t, Icon i) { toastText = t; toastIcon = i; toastUntil = (hal::ms() + 2200) | 1; dirty(); }
void prompt(const Prompt& p, std::function<void(const std::string&)> done) {
    dlg = Dlg::Prompt; dTitle = p.title; dHint = p.hint; onText = done;
    canReveal = field.secret = p.secret; field.maxLen = p.maxLen; field.set(p.value);
    dirty();
}
void confirm(const std::string& t, const std::string& b, const std::string& ok, std::function<void()> yes) {
    dlg = Dlg::Confirm; dTitle = t; dBody = b; dOk = ok; onYes = yes; dirty();
}
void choose(const std::string& t, std::vector<std::string> items, int sel, std::function<void(int)> done) {
    dlg = Dlg::Choose; dTitle = t; dItems = std::move(items); onPick = done;
    dList.setCount(dItems.size()); dList.select(sel); dirty();
}
void busy(const std::string& t) { dlg = Dlg::Busy; dBody = t; dirty(); }
void closeDialog() { dlg = Dlg::None; dirty(); }

static void dialogKey(const Key& k) {
    dirty();
    if (dlg == Dlg::Help) { closeDialog(); return; }
    if (k.code == K::Esc) { closeDialog(); return; }
    if (dlg == Dlg::Prompt) {
        if (k.code == K::Tab) { if (canReveal) field.secret = !field.secret; return; }
        if (k.code == K::Enter) { auto f = onText; auto v = field.value; closeDialog(); if (f) f(v); return; }
        field.key(k);
    } else if (dlg == Dlg::Confirm) {
        if (k.code == K::Enter) { auto f = onYes; closeDialog(); if (f) f(); }
        else if (k.code == K::Back) closeDialog();
    } else if (dlg == Dlg::Choose) {
        if (k.code == K::Enter && dList.count) { auto f = onPick; int i = dList.sel; closeDialog(); if (f) f(i); }
        else if (k.code == K::Back) closeDialog();
        else dList.key(k, dList.rowsIn(110));
    }
}

void splash() {
    gfx.begin(&hal::screen());
    gfx.render([](Gfx& g) {
        g.gradient(100, 32, 40, 40, 12, TH.accent, TH.accent2);
        g.icon(109, 41, Icon::Radio, TH.onAccent, 22);
        g.text(120, 80, "m5puter", Font::Bold, TH.text, Align::Center);
    });
    hal::brightness(140);
}

// ---- navigation and keys ---------------------------------------------------
App* current() { return app; }
const std::vector<App*>& apps() { return all; }
void open(App* a) {
    if (a == app) return;
    app->close();
    app = a;
    app->open();
    dirty();
}
void home() { open(homeApp); }

static void volume(int d) {
    int v = settings::getInt("volume", 10) + d;
    v = v < 0 ? 0 : v > 20 ? 20 : v;
    settings::setInt("volume", v);
    player::setVolume(v);
    toast(v ? "Volume " + std::to_string(v * 5) + "%" : "Muted", Icon::Volume2);
}
static void handle(const Key& k) {
    if (k.code == K::Side) { lastInput = level == 2 ? hal::ms() : hal::ms() - offMs - 1; if (!offMs) setLevel(level == 2 ? 0 : 2); return; }
    bool wasOff = level == 2;
    lastInput = hal::ms();
    if (wasOff) { setLevel(0); return; }          // the waking key does nothing else
    if (callMode) {                                 // any key dismisses the call banner
        ancs::dismissCall(); callMode = false; dirty();
        return;
    }
    if (ringMode) {
        if (k.is('s')) alarmclock::snooze(5);
        else alarmclock::dismiss();                     // Enter / Esc / Del / anything dismisses
        ringMode = false; dirty();
        return;
    }
    bool text = dlg == Dlg::Prompt || (dlg == Dlg::None && app->wantsText());
    if ((k.fn || !text) && k.is('-')) { volume(-1); return; }
    if ((k.fn || !text) && (k.is('=') || k.is('+'))) { volume(+1); return; }
    if (dlg != Dlg::None) { dialogKey(k); return; }
    if (app->key(k)) { dirty(); return; }
    if (!text && k.is('h')) { dlg = Dlg::Help; dirty(); return; }
    if ((k.code == K::Esc || k.code == K::Back) && app != homeApp) home();
}

void begin(const std::vector<App*>& a, App* h) {
    all = a; homeApp = app = h;
    applyPowerSettings();
    lastInput = hal::ms();
    app->open();
}
void loop() {
    bool animating = ringMode || callMode || (level != 2 && (audioActive() || jobs::busy() || app->animating()));
    hal::waitInput(level == 2 ? 200 : hal::keyHeld() ? 15 : animating ? 60 : 150);

    Key k;
    bool text = dlg == Dlg::Prompt || (dlg == Dlg::None && app->wantsText());
    while (hal::nextKey(k, text)) {
        handle(k);
        text = dlg == Dlg::Prompt || (dlg == Dlg::None && app->wantsText());
    }
    uint32_t now = hal::ms();
    jobs::deliver();
    player::tick();
    queue::tick();
    wifi::tick();
    settings::tick();
    ancs::tick();
    app->tick();

    // iPhone notifications: raise a toast per new one, and a banner for calls.
    {
        std::string nt; uint8_t nc;
        while (ancs::popToast(nt, nc)) toast(nt, nc == ancs::Email ? Icon::MessageCircle : Icon::Info);
        bool ring = ancs::callRinging();
        if (ring && !callMode) { callMode = true; if (level) setLevel(0); lastInput = now; dirty(); }
        if (!ring && callMode) { callMode = false; dirty(); }
        if (callMode) { lastInput = now; if (now - callBeepAt > 1200) { callBeepAt = now; player::beep(1800, 160); dirty(); } }
    }

    {
        auto f = alarmclock::poll();
        if (f.active && !ringMode) { ringMode = true; lastInput = now; if (level) setLevel(0); dirty(); }
        if (ringMode) { lastInput = now; if (now - ringBeepAt > 700) { ringBeepAt = now; player::beep(2300, 180); dirty(); } }
    }

    if (toastUntil && (int32_t)(now - toastUntil) > 0) { toastUntil = 0; dirty(); }
    if (battery < 0 || now - batteryAt > 30000) {
        batteryAt = now;
        int b = hal::batteryPercent();
        if (b != battery) { battery = b; dirty(); }
    }
    if (int64_t t = hal::epoch()) { int m = t / 60 % 60; if (m != lastMinute) { lastMinute = m; dirty(); } }
    static int seenWifi = -1, seenPlayer = -1;
    if (seenWifi != wifi::state()) { seenWifi = wifi::state(); dirty(); }
    if (seenPlayer != player::status().state) { seenPlayer = player::status().state; dirty(); }

    managePower();
    if (needsDraw && level != 2) frame();
}
}
