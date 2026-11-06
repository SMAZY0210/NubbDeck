// StreamdeckV2 firmware entry point. The UI itself lives in src/ui/app.cpp.
#include <Arduino.h>
#include <lvgl.h>
#include "app_config.h"
#include "hal/display.h"
#include "hal/input.h"
#include "hal/sd_card.h"
#include "hal/usb_hid.h"
#include "ui/theme.h"
#include "ui/icons.h"
#include "ui/app.h"
#include "ui/touch_test.h"

void setup() {
    hidBegin();   // keyboard, media keys and mouse wheel over USB, next to the serial port
    Serial.begin(115200);
    delay(300);
    Serial.printf("PSRAM: %u KB free\n", ESP.getFreePsram() / 1024);

    lv_display_t *disp = displayBegin();
    sdBegin();
    iconsBegin();
    themeBegin(disp);
    inputBegin();
#if TOUCH_ENABLED && TOUCH_TEST_MODE
    touchTestShow();
#else
    appBegin();
#endif
}

void loop() {
#if TOUCH_ENABLED && TOUCH_TEST_MODE
    if (Serial.available() && Serial.read() == 'c') touchCalibrate();
    touchTestUpdate();
#else
    appUpdate();
#endif
    lv_timer_handler();
    delay(5);
}
