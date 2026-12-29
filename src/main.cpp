#ifdef ESP_PLATFORM
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include "core/boot.h"
#include "core/shell.h"
#include "net/tlsgate.h"
#include "core/storage.h"
#include "core/util.h"
#include "hal/hal.h"
#include <M5Unified.h>
#if ARDUINO_USB_MODE == 0
#include <USB.h>
#include <USBMSC.h>
#endif
#include <esp_system.h>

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
void remountStorage() { SD.end(); mountStorage(); }

// ---- USB mass storage (SD over USB-C) --------------------------------------
// Only in the OTG-USB build (ARDUINO_USB_MODE=0). TinyUSB costs ~20 KB of static
// RAM, so the default build leaves it out to give audio the memory instead.
#if ARDUINO_USB_MODE == 0
RTC_NOINIT_ATTR uint32_t gUsbFlag;
static const uint32_t kUsbMagic = 0x6D355342;   // "m5SB"
static USBMSC gMsc;

static int32_t mscRead(uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
    uint32_t n = bufsize / 512;
    uint8_t* b = (uint8_t*)buffer;
    for (uint32_t i = 0; i < n; i++)
        if (!SD.readRAW(b + i * 512, lba + i)) return -1;
    return (int32_t)(n * 512);
}
static int32_t mscWrite(uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
    uint32_t n = bufsize / 512;
    for (uint32_t i = 0; i < n; i++)
        if (!SD.writeRAW(buffer + i * 512, lba + i)) return -1;
    return (int32_t)(n * 512);
}
static bool mscStartStop(uint8_t, bool, bool) { return true; }

void enterUsbMassStorage() { gUsbFlag = kUsbMagic; esp_restart(); }

static void usbScreen(const char* title, const char* line, uint32_t accent) {
    auto& d = M5.Display;
    d.fillScreen(0x0000);
    d.fillSmoothRoundRect(100, 30, 40, 40, 10, accent);
    d.setTextColor(0xFFFFFF);
    d.setTextDatum(middle_center);
    d.setTextSize(2); d.drawString(title, 120, 92);
    d.setTextSize(1); d.setTextColor(0x9410); d.drawString(line, 120, 116);
}

static void runUsbMode() {
    gUsbFlag = 0;                                   // clear first, so a crash boots normally
    if (!storage::onCard()) return;                 // nothing to share -> fall through to normal boot
    uint32_t sectors = SD.numSectors();
    if (!sectors) return;
    storage::setBusy(true);
    gMsc.vendorID("m5puter");
    gMsc.productID("microSD");
    gMsc.productRevision("1.0");
    gMsc.onRead(mscRead);
    gMsc.onWrite(mscWrite);
    gMsc.onStartStop(mscStartStop);
    gMsc.mediaPresent(true);
    gMsc.begin(sectors, 512);
    USB.begin();
    pinMode(0, INPUT_PULLUP);
    usbScreen("USB drive", "Edit the card, then hold the side button", 0x5C7F);
    uint32_t held = 0;
    for (;;) {
        if (digitalRead(0) == LOW) { if (!held) held = millis(); else if (millis() - held > 400) { gMsc.end(); delay(50); esp_restart(); } }
        else held = 0;
        delay(30);
    }
}
#else
void enterUsbMassStorage() {}   // USB drive is not in this build (saves ~20 KB RAM)
#endif
void setup() {
    Serial.begin(115200);
    hal::begin();
    shell::splash();
    mountStorage();
#if ARDUINO_USB_MODE == 0
    // USB-drive boot check lives in the OTG build
#endif
    bootApps();
    net::netReserveBoot();                 // hold contiguous TLS space from the clean boot heap
    Serial.printf("m5puter ready, %u bytes free, largest block %u\n", (unsigned)hal::freeHeap(), (unsigned)hal::largestBlock());
}
void loop() { shell::loop(); }
#endif
