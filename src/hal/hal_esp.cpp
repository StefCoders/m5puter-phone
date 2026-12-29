// Cardputer ADV hardware: ESP32-S3FN8, ST7789 screen, TCA8418 keyboard
// controller (I2C 0x34, interrupt on G11), ES8311 audio codec, side button on G0.
#ifdef ESP_PLATFORM
#include "hal.h"
#include <Arduino.h>
#include <M5Unified.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <driver/usb_serial_jtag.h>
#include <esp_sleep.h>
#include <mutex>
#include <time.h>

namespace hal {
static constexpr gpio_num_t kKeyInt = GPIO_NUM_11, kSide = GPIO_NUM_0;
static constexpr uint8_t kTca = 0x34;
static std::recursive_mutex i2cMutex;
static SemaphoreHandle_t keySignal;
static int curBright = -1;

void lockI2c() { i2cMutex.lock(); }
void unlockI2c() { i2cMutex.unlock(); }
static uint8_t tcaRead(uint8_t r) { return M5.In_I2C.readRegister8(kTca, r, 400000); }
static void tcaWrite(uint8_t r, uint8_t v) { M5.In_I2C.writeRegister8(kTca, r, v, 400000); }

static void IRAM_ATTR onKeyInt() {
    BaseType_t w = pdFALSE;
    xSemaphoreGiveFromISR(keySignal, &w);
    portYIELD_FROM_ISR(w);
}
static void attachInputs() {
    attachInterrupt(kKeyInt, onKeyInt, FALLING);
    attachInterrupt(kSide, onKeyInt, FALLING);
}

void begin() {
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    cfg.internal_imu = true;              // BMI270 on the ADV, for the level tool
    cfg.internal_mic = true;              // ES8311 mic input, for the sound meter / recorder
    cfg.internal_rtc = false;
    cfg.output_power = true;            // keep the peripheral rail on
    cfg.led_brightness = 0;
    cfg.fallback_board = m5::board_t::board_M5CardputerADV;
    M5.begin(cfg);
    M5.Speaker.end();
    M5.Display.setRotation(0);            // the library already turns the ADV panel to landscape
    M5.Display.fillScreen(0);

    keySignal = xSemaphoreCreateBinary();
    pinMode(kKeyInt, INPUT_PULLUP);
    pinMode(kSide, INPUT_PULLUP);
    {
        I2cGuard g;
        tcaWrite(0x1D, 0x7F);             // 7 rows and 8 columns form the key matrix
        tcaWrite(0x1E, 0xFF);
        tcaWrite(0x1F, 0x00);
        for (int i = 0; i < 16 && tcaRead(0x04); i++) {}
        tcaWrite(0x02, 0x1F);
        tcaWrite(0x01, 0x01);             // interrupt on key events only
    }
    attachInputs();
}
uint32_t ms() { return ::millis(); }
#include <sys/time.h>
int64_t epoch() { time_t t = time(nullptr); return t > 1735689600 ? t : 0; }
void setEpoch(int64_t t) { struct timeval tv = { (time_t)t, 0 }; settimeofday(&tv, nullptr); }
bool accel(float& x, float& y, float& z) { M5.Imu.update(); auto d = M5.Imu.getImuData(); x = d.accel.x; y = d.accel.y; z = d.accel.z; return M5.Imu.isEnabled(); }
LovyanGFX& screen() { return M5.Display; }
void brightness(uint8_t b) { if (b != curBright) { curBright = b; M5.Display.setBrightness(b); } }
void screenSleep(bool s) { if (s) M5.Display.sleep(); else { M5.Display.wakeup(); M5.Display.setBrightness(0); curBright = 0; } }

// ---- keyboard --------------------------------------------------------------
static const char kPlain[4][15] = {"`1234567890-=\b", "\tqwertyuiop[]\\", "\1\2asdfghjkl;'\n", "\3\4\5zxcvbnm,./ "};
static const char kShift[4][15] = {"~!@#$%^&*()_+\b", "\tQWERTYUIOP{}|", "\1\2ASDFGHJKL:\"\n", "\3\4\5ZXCVBNM<>? "};
static bool fn, shift, ctrl;
static int heldR = -1, heldC = -1;
static uint32_t heldAt, repeatAt;
static bool sideDown = false;
static uint32_t sideAt = 0;

static bool translate(int r, int c, bool text, Key& k) {
    char p = kPlain[r][c];
    k = Key();
    k.fn = fn; k.shift = shift; k.ctrl = ctrl;
    if (p >= 1 && p <= 5) return false;
    if (p == '\b') { k.code = K::Back; return true; }
    if (p == '\t') { k.code = K::Tab; return true; }
    if (p == '\n') { k.code = K::Enter; return true; }
    if (p == '`' && !shift && !(text && fn)) { k.code = K::Esc; return true; }
    if ((!text || fn) && !shift) {
        K a = p == ';' ? K::Up : p == '.' ? K::Down : p == ',' ? K::Left : p == '/' ? K::Right : K::None;
        if (a != K::None) { k.code = a; return true; }
    }
    k.code = K::Char;
    k.ch = shift ? kShift[r][c] : p;
    return true;
}
void waitInput(uint32_t t) { if (digitalRead(kKeyInt) == LOW) { delay(1); return; } xSemaphoreTake(keySignal, pdMS_TO_TICKS(t)); }
bool keyHeld() { return heldR >= 0; }
bool nextKey(Key& out, bool text) {
    bool side = digitalRead(kSide) == LOW;
    if (side != sideDown && ms() - sideAt > 30) {
        sideDown = side; sideAt = ms();
        if (side) { out = Key(); out.code = K::Side; return true; }
    }
    for (int guard = 0; digitalRead(kKeyInt) == LOW && guard < 12; guard++) {
        uint8_t e;
        {
            I2cGuard g;
            e = tcaRead(0x04);
            if (!e) { tcaWrite(0x02, 0x1F); break; }
            if (!(tcaRead(0x03) & 0x0F)) tcaWrite(0x02, 0x1F);     // last event taken: release the line
        }
        bool down = e & 0x80;
        int n = (e & 0x7F) - 1, row = n / 10, col = n % 10;
        if (n < 0 || row > 6 || col > 7) continue;
        int c = row * 2 + (col > 3), r = col % 4;                  // controller wiring to printed layout
        char p = kPlain[r][c];
        if (p == 1) { fn = down; continue; }
        if (p == 2) { shift = down; continue; }
        if (p == 3) { ctrl = down; continue; }
        if (p == 4 || p == 5) continue;
        if (!down) { if (r == heldR && c == heldC) heldR = heldC = -1; continue; }
        heldR = r; heldC = c; heldAt = repeatAt = ms();
        if (translate(r, c, text, out)) return true;
    }
    if (heldR >= 0 && ms() - heldAt > 420 && ms() - repeatAt > 65) {
        repeatAt = ms();
        if (translate(heldR, heldC, text, out) && out.code != K::Enter && out.code != K::Esc && out.code != K::Tab && (text || out.code != K::Char)) {
            out.repeat = true;
            return true;
        }
    }
    return false;
}

// ---- power -----------------------------------------------------------------
int batteryPercent() {
    static float mv = 0;
    int v = M5.Power.getBatteryVoltage();
    if (v < 2500) return -1;
    mv = mv == 0 ? v : mv * 0.8f + v * 0.2f;
    // Typical discharge curve of a single lithium cell under light load.
    static const struct { int mv, p; } k[] = {{3300, 0}, {3500, 5}, {3600, 12}, {3680, 25}, {3740, 40}, {3800, 52}, {3880, 65}, {3970, 78}, {4060, 90}, {4150, 100}};
    if (mv <= k[0].mv) return 0;
    for (int i = 1; i < 10; i++) if (mv < k[i].mv) return k[i - 1].p + (mv - k[i - 1].mv) * (k[i].p - k[i - 1].p) / (k[i].mv - k[i - 1].mv);
    return 100;
}
bool usbHost() { return usb_serial_jtag_is_connected(); }
uint32_t freeHeap() { return ESP.getFreeHeap(); }
uint32_t largestBlock() { return ESP.getMaxAllocHeap(); }
void cpuMhz(int m) { static int cur = 0; if (m != cur) { cur = m; setCpuFrequencyMhz(m); } }
int freeSpiBus() {
    // The display owns one SPI host; the SD card must use the other, or SD init
    // tears down the display bus and the screen freezes on its last frame.
    spi_host_device_t displayHost = SPI3_HOST;
    if (auto* panel = M5.Display.getPanel()) {
        if (auto* bus = panel->getBus()) {
            if (bus->busType() == lgfx::v1::bus_type_t::bus_spi)
                displayHost = ((lgfx::v1::Bus_SPI*)bus)->config().spi_host;
        }
    }
    return displayHost == SPI2_HOST ? HSPI : FSPI;
}

void lightSleep(uint32_t maxMs) {
    if (digitalRead(kKeyInt) == LOW || digitalRead(kSide) == LOW || heldR >= 0) return;
    detachInterrupt(kKeyInt);
    detachInterrupt(kSide);
    gpio_wakeup_enable(kKeyInt, GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable(kSide, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup((uint64_t)maxMs * 1000);
    Serial.flush();
    esp_light_sleep_start();
    gpio_wakeup_disable(kKeyInt);
    gpio_wakeup_disable(kSide);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    attachInputs();
}
void deepSleep() {
    M5.Display.sleep();
    rtc_gpio_pullup_en(kKeyInt); rtc_gpio_pulldown_dis(kKeyInt);
    rtc_gpio_pullup_en(kSide); rtc_gpio_pulldown_dis(kSide);
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    esp_sleep_enable_ext1_wakeup(1ULL << kKeyInt | 1ULL << kSide, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}
}
#endif
