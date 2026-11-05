// LVGL 9.2 configuration for the StreamdeckV2. Anything not set here uses LVGL's default.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

// Memory: our own allocator (src/hal/lv_mem_psram.cpp) puts large blocks in PSRAM
#define LV_USE_STDLIB_MALLOC  LV_STDLIB_CUSTOM
#define LV_USE_STDLIB_STRING  LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

// LVGL only runs in the UI task, so no OS locking inside LVGL
#define LV_USE_OS LV_OS_NONE

#define LV_DEF_REFR_PERIOD 20      // ms between screen refreshes
#define LV_DPI_DEF 160

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

// Fonts: text is only used for numbers, units and the clock
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

// Widgets we use
#define LV_USE_IMAGE 1
#define LV_USE_LABEL 1
#define LV_USE_ARC 1
#define LV_USE_BAR 1
#define LV_USE_CHART 1
#define LV_USE_QRCODE 1           // Wi-Fi setup screen

// PNG decoding for icons that weren't converted to .icn
#define LV_USE_LODEPNG 1

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1

#endif
