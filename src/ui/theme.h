// Colour themes, plus the shared load colour scale.
#pragma once
#include <lvgl.h>

struct ThemeColors {
    const char *name;
    uint32_t bg, surface, ink, muted, accent, ok, warn, high, line;
};

// Body text (14, 20), headings (28, 40) and digit-only clocks (Home, lock screen)
struct ThemeFonts {
    const lv_font_t *f14, *f20, *f28, *f40, *d96, *d120, *d64;
};

void themeBegin(lv_display_t *disp);
const ThemeFonts &themeFonts();
int themeCount();
int themeIndex();
void themeSelect(int index);          // takes effect on the next screen rebuild
const ThemeColors &theme();
const ThemeColors &themeAt(int index);

lv_color_t themeHex(uint32_t rgb);
// Green / amber / red for a load percentage or a temperature in °C
lv_color_t loadColor(float percent);
lv_color_t tempColor(float celsius);
// A screen with the background image (or plain dark colour if it's missing)
lv_obj_t *themeScreen(const char *backgroundName);
