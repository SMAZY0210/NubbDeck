// ILI9488 panel + XPT2046 touch (LovyanGFX) and the LVGL display/input port.
#pragma once
#include <lvgl.h>

struct TouchRaw {
    bool pressed;
    uint16_t x, y;   // raw 12-bit ADC values from the XPT2046 (0..4095)
    uint16_t z;      // pressure; near 0 when nothing touches the screen
};

lv_display_t *displayBegin();   // panel + LVGL init (+ touch if TOUCH_ENABLED)
void displayShot();              // sends what the screen shows over USB (test command 'S', see tools/screenshot.py)
void displaySleep(bool sleep);  // panel sleep; the backlight is hard-wired on

bool touchActive();             // touch enabled and calibrated
TouchRaw touchReadRaw();        // for the touch test screen
bool touchReadPoint(int16_t &x, int16_t &y);   // calibrated screen position
void touchCalibrate();          // full-screen 4-corner calibration, saved to flash
void touchRawDiag();            // prints unfiltered XPT2046 values (needs TOUCH_RAW_DIAG)
