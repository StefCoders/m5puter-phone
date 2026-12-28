#ifdef ESP_PLATFORM
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include "core/boot.h"
#include "core/shell.h"
#include "core/storage.h"
#include "services/softrtc.h"
#include "core/util.h"
#include "hal/hal.h"

// microSD wiring on the Cardputer ADV
static constexpr int kSck = 40, kMiso = 39, kMosi = 14, kCs = 12;

static void mountStorage() {
    pinMode(kCs, OUTPUT);
    digitalWrite(kCs, HIGH);
    pinMode(kMiso, INPUT_PULLUP);           // SPI-mode SD cards want a MISO pull-up
    pinMode(kMosi, INPUT_PULLUP);

    // Put the card on whichever SPI host the display does not use.
    int busNum = hal::freeSpiBus();
    const char* host = busNum == FSPI ? "SPI2" : "SPI3";
    static SPIClass* sdBus = nullptr;
    if (!sdBus) sdBus = new SPIClass(busNum);
    sdBus->begin(kSck, kMiso, kMosi, kCs);
    delay(50);                              // let the card finish powering up
    Serial.printf("SD: card bus %s (display avoids it), pins sck=%d mosi=%d miso=%d cs=%d\n", host, kSck, kMosi, kMiso, kCs);

    // Reset the card between attempts: a failed fast attempt wedges some cards so
    // the slower retries fail too. Safe now that the card is on its own SPI host.
    for (uint32_t freq : {20000000u, 10000000u, 4000000u, 1000000u, 400000u}) {
        bool ok = SD.begin(kCs, *sdBus, freq, "/sd", 10);
        Serial.printf("SD: begin %7u Hz -> %s  type=%d size=%lluMB\n", (unsigned)freq, ok ? "OK" : "fail",
                      (int)SD.cardType(), (unsigned long long)(SD.cardSize() / (1024 * 1024)));
        if (ok) {
            storage::setRoot("/sd", true);
            uint64_t gb = (SD.cardSize() / (1024 * 1024) + 512) / 1024;
            const char* t = SD.cardType() == CARD_SDHC ? "SDHC" : SD.cardType() == CARD_MMC ? "MMC" : "SD";
            storage::setStatus(util::format("microSD (%s, %llu GB, %s)", t, (unsigned long long)gb, host));
            return;
        }
        SD.end();
        digitalWrite(kCs, HIGH);
        delay(80);
    }
    Serial.println("SD: no card mounted on either frequency; using internal flash");
    // Still no card. Do NOT tear the bus down (it may be shared wiring) — just use flash.
    if (LittleFS.begin(true, "/flash", 10, "storage")) {
        storage::setRoot("/flash", false);
        storage::setStatus(util::format("No readable microSD on %s. Card must be FAT32.", host));
    } else storage::setStatus("No storage available.");
}
void setup() {
    Serial.begin(115200);
    hal::begin();
    shell::splash();
    mountStorage();
    softrtc::restore();
    bootApps();
    Serial.printf("m5puter ready, %u bytes free, largest block %u\n", (unsigned)hal::freeHeap(), (unsigned)hal::largestBlock());
}
void loop() { shell::loop(); }
#endif
