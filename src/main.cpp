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
    // SD cards in SPI mode need pull-ups on MISO (and CS); the board's may be weak.
    pinMode(kMiso, INPUT_PULLUP);
    pinMode(kMosi, INPUT_PULLUP);

    auto tryBus = [](SPIClass& bus, const char* host) -> bool {
        bus.begin(kSck, kMiso, kMosi, kCs);
        for (uint32_t freq : {20000000u, 10000000u, 4000000u, 1000000u}) {
            if (SD.begin(kCs, bus, freq, "/sd", 10)) {
                storage::setRoot("/sd", true);
                uint64_t gb = (SD.cardSize() / (1024 * 1024) + 512) / 1024;
                const char* t = SD.cardType() == CARD_SDHC ? "SDHC" : SD.cardType() == CARD_MMC ? "MMC" : "SD";
                storage::setStatus(util::format("microSD (%s, %llu GB, %s)", t, (unsigned long long)gb, host));
                return true;
            }
            SD.end();
            delay(30);
        }
        bus.end();
        return false;
    };
    // The display is on one SPI host; the card is on the other. Try each.
    static SPIClass busA(FSPI), busB(HSPI);
    if (tryBus(busA, "FSPI") || tryBus(busB, "HSPI")) return;

    if (LittleFS.begin(true, "/flash", 10, "storage")) {
        storage::setRoot("/flash", false);
        storage::setStatus("No readable microSD. Reseat the card; it must be FAT32.");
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
