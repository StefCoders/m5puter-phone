#include "boot.h"
#include "settings.h"
#include "shell.h"
#include "tz.h"
#include "../apps/apps.h"
#include "../audio/player.h"
#include "../net/wifi.h"
#include "../services/calendar.h"
#include "../services/queue.h"

void bootApps() {
    settings::load();
    theme::set(settings::getInt("theme", 0));
    tz::setLocal(settings::get("timezone", "Europe/London"));
    player::begin();
    player::setVolume(settings::getInt("volume", 10));
    wifi::begin();
    queue::begin();
    calendar::begin();
    shell::begin({musicApp(), radioApp(), calendarApp(), notesApp(), discordApp(), toolsApp(), settingsApp()}, homeScreen());
}
