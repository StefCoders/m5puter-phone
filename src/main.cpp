#ifdef ESP_PLATFORM
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include "core/boot.h"
#include "core/shell.h"
#include "core/storage.h"
#include "core/util.h"
#include "hal/hal.h"

// microSD wiring on the Cardputer ADV
static constexpr int kSck = 40, kMiso = 39, kMosi = 14, kCs = 12;

static void mountStorage() {
    pinMode(kCs, OUTPUT);
    digitalWrite(kCs, HIGH);
    SPI.begin(kSck, kMiso, kMosi, kCs);
    // A safe clock first; reset the card between tries, or a failed attempt
    // leaves it wedged and the next one fails too.
    for (uint32_t freq : {10000000u, 4000000u, 1000000u, 20000000u}) {
        if (SD.begin(kCs, SPI, freq, "/sd", 10)) {
            storage::setRoot("/sd", true);
            uint64_t gb = (SD.cardSize() / (1024 * 1024) + 512) / 1024;
            const char* t = SD.cardType() == CARD_SDHC ? "SDHC" : SD.cardType() == CARD_MMC ? "MMC" : "SD";
            storage::setStatus(util::format("microSD (%s, %llu GB)", t, (unsigned long long)gb));
            return;
        }
        SD.end();
        delay(20);
    }
    // No readable card: fall back to the chip's own flash so notes and settings still work.
    if (LittleFS.begin(true, "/flash", 10, "storage")) {
        storage::setRoot("/flash", false);
        storage::setStatus("No readable microSD. If a card is in, format it FAT32 (not exFAT).");
    } else storage::setStatus("No storage available.");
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
