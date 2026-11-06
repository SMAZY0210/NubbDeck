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

static char report[400];

static const char *NAMES[] = {"?", "loop", "serial", "wifi", "keysweb", "ble", "input", "timers", "robot tick", "refresh",
                              "stats", "lvgl", "lvgl done", "rebuild", "rebuild done", "overlay", "toast", "alert", "calendar",
                              "weather ui", "night", "robot face", "battery", "ble change", "world", "event", "net time", "net log",
                              "portal", "keys saved"};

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
    size_t n = snprintf(report, sizeof(report), "crumbs: last reset: %s", reasonName(r));
    if (magic == MAGIC && r != ESP_RST_POWERON && pos > 0) {
        n += snprintf(report + n, sizeof(report) - n, "; last steps before it (oldest first):");
        uint32_t count = pos < (uint32_t)N ? pos : N;
        for (uint32_t i = pos - count; i < pos && n < sizeof(report) - 24; i++) {
            uint8_t id = ring[i % N];
            n += snprintf(report + n, sizeof(report) - n, " %s@%u", id < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[id] : "?", (unsigned)at[i % N]);
        }
    }
    magic = MAGIC;
    pos = 0;
    crumbsPrint();
}

void crumbsPrint() { Serial.println(report); }
