#pragma once
#include <functional>
#include "../core/shell.h"

App* homeScreen();
App* musicApp();
App* radioApp();
App* calendarApp();
App* notesApp();
App* discordApp();
App* settingsApp();
App* toolsApp();
App* storeApp();
App* readerApp();
App* weatherApp();
App* messagingApp();
App* notificationsApp();

// Runs `then` once a Wi-Fi network is saved, asking the user to pick one if needed.
void withWifi(std::function<void()> then);
void pickWifi(std::function<void()> then);
