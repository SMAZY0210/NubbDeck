// StreamdeckV2 firmware entry point. The UI itself lives in src/ui/app.cpp.
#include <Arduino.h>
#include <lvgl.h>
#include "app_config.h"
#include "hal/display.h"
#include "hal/input.h"
#include "hal/sd_card.h"
#include "hal/usb_hid.h"
#include "hal/crumbs.h"
#include "hal/tls_mem.h"
#include "hal/mem_marks.h"
#include "ui/theme.h"
#include "ui/icons.h"
#include "ui/app.h"
#include "ui/touch_test.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

void setup() {
    tlsMemBegin();   // before any HTTPS: its big buffers go to PSRAM
    hidBegin();   // keyboard, media keys and mouse wheel over USB, next to the serial port
    Serial.begin(115200);
    delay(300);
    Serial.printf("PSRAM: %u KB free\n", ESP.getFreePsram() / 1024);
    crumbsBegin();
    memMark("start");

    lv_display_t *disp = displayBegin();
    memMark("display, LVGL, touch");
    sdBegin();
    memMark("SD card");
    iconsBegin();
    themeBegin(disp);
    memMark("icons, theme");
    inputBegin();
    memMark("input");
#if TOUCH_ENABLED && TOUCH_TEST_MODE
    touchTestShow();
#else
    appBegin();
#endif
    enableLoopWDT();   // a loop stuck for 5 s resets the deck; the crumbs then say where
}

void loop() {
    static uint32_t passStart = micros();
    uint32_t workStart = micros();
#if TOUCH_ENABLED && TOUCH_TEST_MODE
    if (Serial.available() && Serial.read() == 'c') touchCalibrate();
    touchTestUpdate();
#else
    crumb(CR_LOOP);
    appUpdate();
#endif
    crumb(CR_LVGL);
    lv_timer_handler();
    crumb(CR_LVGL_DONE);
    uint32_t workEnd = micros();
    delay(5);
#if !(TOUCH_ENABLED && TOUCH_TEST_MODE)
    uint32_t end = micros();
    appLoopTime(workEnd - workStart, end - passStart);   // the 5 ms rest counts as idle
    passStart = end;
#endif
}
