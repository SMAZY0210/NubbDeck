#include "crumbs.h"
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_system.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

static const uint32_t MAGIC = 0xC0FFEE42;
static const int N = 24;
RTC_NOINIT_ATTR static uint32_t magic;
RTC_NOINIT_ATTR static uint32_t pos;
RTC_NOINIT_ATTR static uint8_t ring[N];
RTC_NOINIT_ATTR static uint32_t at[N];
// Set by the watchdog itself, so a real hang can be told from a reset that only looks like one
// (flashing restarts the chip in a way that also reads as a watchdog reset).
static const uint32_t WDT_MAGIC = 0x57D0F1ED;
RTC_NOINIT_ATTR static uint32_t wdtFired;

// Weak hook in ESP-IDF, called from the task watchdog's interrupt just before it resets the chip
extern "C" void IRAM_ATTR esp_task_wdt_isr_user_handler(void) { wdtFired = WDT_MAGIC; }

static char report[480];
RTC_NOINIT_ATTR static uint32_t usbState[5];   // [4] = magic

void crumbsUsb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    usbState[0] = a; usbState[1] = b; usbState[2] = c; usbState[3] = d; usbState[4] = 0x05BD1A61;
}

static const char *NAMES[] = {"?", "loop", "serial", "wifi", "keysweb", "ble", "input", "timers", "robot tick", "refresh",
                              "stats", "lvgl", "lvgl done", "rebuild", "rebuild done", "overlay", "toast", "alert", "calendar",
                              "weather ui", "night", "robot face", "battery", "ble change", "world", "event", "net time", "net log",
                              "portal", "keys saved", "touch", "remote"};

void crumb(uint8_t id) {
    uint32_t p = pos;
    ring[p % N] = id;
    at[p % N] = millis();
    pos = p + 1;
}

static const char *reasonName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_SW: return "restart";
        case ESP_RST_PANIC: return "crash";
        case ESP_RST_INT_WDT: return "interrupt watchdog";
        case ESP_RST_TASK_WDT: return "loop watchdog (hang)";
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_BROWNOUT: return "brownout";
        default: return "other";
    }
}

void crumbsBegin() {
    esp_reset_reason_t r = esp_reset_reason();
    bool realHang = wdtFired == WDT_MAGIC;
    wdtFired = 0;
    const char *why = reasonName(r);
    if (r == ESP_RST_TASK_WDT && !realHang) why = "reset from outside (flashing, most likely), not a hang";
    else if (realHang) why = "loop watchdog (hang)";
    size_t n = snprintf(report, sizeof(report), "crumbs: last reset: %s", why);
    if (magic == MAGIC && r != ESP_RST_POWERON && pos > 0) {
        n += snprintf(report + n, sizeof(report) - n, "; last steps before it (oldest first):");
        uint32_t count = pos < (uint32_t)N ? pos : N;
        for (uint32_t i = pos - count; i < pos && n < sizeof(report) - 24; i++) {
            uint8_t id = ring[i % N];
            n += snprintf(report + n, sizeof(report) - n, " %s@%u", id < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[id] : "?", (unsigned)at[i % N]);
        }
    }
    if (usbState[4] == 0x05BD1A61)
        n += snprintf(report + n, sizeof(report) - n, "; usb before: connected=%u room=%u mounted=%u stuck=%u",
                      (unsigned)usbState[0], (unsigned)usbState[1], (unsigned)usbState[2], (unsigned)usbState[3]);
    usbState[4] = 0;
    magic = MAGIC;
    pos = 0;
    crumbsPrint();
}

void crumbsPrint() { Serial.println(report); }
