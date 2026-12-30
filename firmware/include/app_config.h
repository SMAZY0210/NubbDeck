// User settings. Wi-Fi and server settings get added in step 5.
#pragma once

// Screen
#define SCREEN_W 480
#define SCREEN_H 320
#define SCREEN_ROTATION 1        // landscape, screen soldered the normal way round (3 = upside down)
#define LCD_SPI_HZ 40000000      // drop to 27000000 if you see noise
#define SD_SPI_HZ 20000000

// Touch (XPT2046 through LovyanGFX)
#define TOUCH_ENABLED 1
#define TOUCH_SPI_HZ 1000000          // the XPT2046 tops out around 2 MHz
#define TOUCH_TEST_MODE 0            // 1 = boot into the touch test screen
#define TOUCH_FORCE_CALIBRATION 0     // 1 = calibrate on every boot
#define TOUCH_CAL_INSET 0             // >0 = calibration crosses this many pixels in from the edges; 0 = LovyanGFX's corner arrows
#define TOUCH_RAW_DIAG 0             // 1 = print unfiltered XPT2046 values over serial (bring-up only)

// Knobs
#define KNOB_HOLD_MS 500          // press longer than this counts as a hold
#define ENC_STEPS_PER_DETENT 4    // quadrature steps between clicks on an EC11
#define ENC_DIRECTION 1           // -1 if clockwise goes the wrong way
#define KNOB4_CLICKS_PER_STEP 2   // Knob 4 clicks needed to move one page, row or list item
#define KNOB4_CLICK_RESET_MS 600  // a pause this long throws away a half-finished step
#define KNOB4_DIRECTION 1         // 1 or -1: which way Knob 4 moves rows, lists and views (pages: see mainTurn)

// UI
#define CLOCK_AFTER_DEFAULT_MIN 5 // idle minutes before the clock shows (changeable in Settings)
#define HUD_MS 1500               // how long the knob readout stays up
#define PAGE_SWITCH_MS 1000       // how long the page switcher stays up

// Weather and region
#define WEATHER_REFRESH_MS (15UL * 60UL * 1000UL)   // Open-Meteo updates about every 15 minutes
#define REGION_DEFAULT_COUNTRY "Bangladesh"
#define REGION_DEFAULT_CITY "Dhaka"

// LVGL draw buffers: two strips of this many lines, in internal DMA-capable RAM
#define LV_BUF_LINES 20

// Theme: dark, one accent
#define THEME_ACCENT  0x2E9BE8
#define THEME_BG      0x0E1116
#define THEME_SURFACE 0x1A1F27
#define THEME_INK     0xE8EAEE
#define THEME_MUTED   0x7D8794

// Background image is darkened at load time (0 = black, 255 = untouched)
#define BG_DIM 90

// Load colours (also used for temperatures)
#define LOAD_OK    0x3CCB7F
#define LOAD_WARN  0xF2B544
#define LOAD_HIGH  0xE5575B
