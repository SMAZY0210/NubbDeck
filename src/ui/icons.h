// Icon and background loader.
//
// Files on the SD card (see sdcard/README.md):
//   /icons/48/<name>.icn   or   /icons/48/<name>.png
//   /icons/32/<name>.icn   or   /icons/32/<name>.png
//   /bg/<name>.icn         480 x 320 background
//
// .icn is a raw RGB565 (+ alpha) file made by tools/png2icon.py. It loads
// instantly. .png also works but is decoded on the device, which is slower.
// Every image is loaded once, kept in PSRAM, and reused.
#pragma once
#include <lvgl.h>

enum IconSize : uint8_t { ICON_32 = 32, ICON_48 = 48 };

void iconsBegin();
// Never returns nullptr: a missing or broken file gives the built-in fallback icon.
const lv_image_dsc_t *iconGet(const char *name, IconSize size = ICON_48);
// Background, darkened by BG_DIM. Returns nullptr if missing (use a plain colour then).
const lv_image_dsc_t *backgroundGet(const char *name);
