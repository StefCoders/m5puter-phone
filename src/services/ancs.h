// Apple Notification Center Service (ANCS) client.
//
// The Cardputer advertises as a BLE accessory that solicits ANCS; once the
// iPhone pairs and shares its notifications, this service receives them in the
// background - calls, messages, app alerts - regardless of which app is open.
// The shell pumps tick() each loop (UI thread) to surface toasts and the
// incoming-call banner; the Notifications app reads the stored list.
//
// iPhone-only by nature: ANCS is an Apple service. On the device this runs on
// NimBLE; off-device (simulator) it is a no-op stub.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace ancs {

// ANCS CategoryID values (Apple spec).
enum Category : uint8_t {
    Other = 0, IncomingCall = 1, MissedCall = 2, Voicemail = 3, Social = 4,
    Schedule = 5, Email = 6, News = 7, HealthFitness = 8, BusinessFinance = 9,
    Location = 10, Entertainment = 11
};

struct Note {
    uint32_t uid = 0;
    uint8_t  category = 0;
    std::string app;        // app name ("Messages", "WhatsApp"...)
    std::string title;      // sender / title
    std::string message;    // body
    uint32_t at = 0;        // millis when received
};

void begin();               // boot: load the saved on/off preference (no radio yet)
void enable(bool on);       // start/stop the ANCS link; persisted
bool enabled();
void forgetPairings();      // wipe stored bonds so the iPhone can pair fresh

// Link state: 0 off, 1 advertising/waiting, 2 connected (pairing), 3 ready.
int  state();
const char* status();       // short human string for the UI
uint8_t crashStage();       // non-zero if a previous run panicked mid-setup
std::string debug();        // one-line lifecycle counters for on-screen diagnostics

void tick();                // UI-thread pump: drains the radio-task event queue

// Recent notifications, most recent first.
std::vector<Note> list();
int  version();             // bumps whenever the list changes
void clear();

// Incoming-call banner (driven by IncomingCall category add/remove).
bool callRinging();
std::string callLabel();    // caller name or number, when known
void dismissCall();         // hide the banner locally

// A one-shot toast signal for a freshly arrived notification.
bool popToast(std::string& text, uint8_t& category);

// Cooperative BLE hand-off: the scanner / media remote call these so only one
// BLE role is live at a time. resume() re-enables ANCS if it was on.
void suspend();
void resume();

}
