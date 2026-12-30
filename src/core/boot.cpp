#include "boot.h"
#include "settings.h"
#include "shell.h"
#include "tz.h"
#include "../apps/apps.h"
#include "../audio/eq.h"
#include "../audio/player.h"
#include "../net/wifi.h"
#include "../services/calendar.h"
#include "../services/queue.h"
#include "../services/ancs.h"

void bootApps() {
    settings::load();
    theme::set(settings::getInt("theme", 0));
    tz::setLocal(settings::get("timezone", "Europe/London"));
    player::begin();
    player::setVolume(settings::getInt("volume", 10));
    eq::setGains(settings::getInt("eq_bass", 0), settings::getInt("eq_mid", 0), settings::getInt("eq_treble", 0));
    wifi::begin();
    queue::begin();
    calendar::begin();
    ancs::begin();
    shell::begin({musicApp(), radioApp(), calendarApp(), notesApp(), messagingApp(), notificationsApp(), toolsApp(), storeApp(), settingsApp(), readerApp(), weatherApp()}, homeScreen());
}
