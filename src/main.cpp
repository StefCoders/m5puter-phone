#ifdef ESP_PLATFORM
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include "core/boot.h"
#include "core/shell.h"
#include "core/storage.h"
#include "hal/hal.h"

// microSD wiring on the Cardputer ADV
static constexpr int kSck = 40, kMiso = 39, kMosi = 14, kCs = 12;

static void mountStorage() {
    SPI.begin(kSck, kMiso, kMosi, kCs);
    if (SD.begin(kCs, SPI, 25000000, "/sd", 6) || SD.begin(kCs, SPI, 4000000, "/sd", 6)) { storage::setRoot("/sd", true); return; }
    // Without a card, settings and notes go to the chip's own flash.
    if (LittleFS.begin(true, "/flash", 6, "storage")) storage::setRoot("/flash", false);
}
void setup() {
    Serial.begin(115200);
    hal::begin();
    shell::splash();
    mountStorage();
    bootApps();
    Serial.printf("m5puter ready, %u bytes free, largest block %u\n", (unsigned)hal::freeHeap(), (unsigned)hal::largestBlock());
}
void loop() { shell::loop(); }
#endif
