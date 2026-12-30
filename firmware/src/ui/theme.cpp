#include "theme.h"
#include "app_config.h"
#include "icons.h"

#include "fonts/theme_fonts.h"

// Same order as THEMES below and as tools/build_fonts.py
static const ThemeFonts FONTS[] = {
#include "fonts/theme_fonts.inc"
};

static const ThemeColors THEMES[] = {
    {"Clean",       0x0E1116, 0x1A1F27, 0xE8EAEE, 0x7D8794, 0x2E9BE8, 0x3CCB7F, 0xF2B544, 0xE5575B, 0x2A313B},
    {"Flight deck", 0x0A0D10, 0x161B20, 0xE6EDF0, 0x8A97A0, 0xFFB000, 0x4FD08A, 0xFFB000, 0xFF5A4F, 0x2A333B},
    {"Retro LED",   0x050505, 0x151010, 0xFF7A68, 0xC27A6E, 0xFF5A47, 0x7BD66F, 0xFFB000, 0xFF3B30, 0x33201D},
    {"Sci-fi HUD",  0x060B18, 0x0F1A2E, 0xD6F4FF, 0x7FA3B8, 0x22D3EE, 0x34E0A1, 0xFFC857, 0xFF5C7A, 0x1E3048},
    {"Terminal",    0x000000, 0x0B140D, 0xB6F5C2, 0x6FA37B, 0x39FF88, 0x39FF88, 0xFFD166, 0xFF6B6B, 0x1C2E20},
    {"Racing dash", 0x141416, 0x222226, 0xF5F5F5, 0xA0A0A8, 0xFF3B30, 0x4CD964, 0xFFCC00, 0xFF3B30, 0x38383E},
    {"Pixel",       0x12101F, 0x201C36, 0xF4F1FF, 0x9A93C4, 0xFFD23F, 0x5CE1A5, 0xFFD23F, 0xFF6B8A, 0x332D52},
    // Frosted glass has no fonts of its own: it uses Clean's. Solid colours for what isn't glass (pop-ups).
    {"Frosted glass", 0x0E1222, 0x1B2036, 0xFFFFFF, 0xC3C8D6, 0x9CCBFF, 0x7CF0B2, 0xFFD27A, 0xFF9AA0, 0x59617A},
};
static const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]), GLASS = THEME_COUNT - 1;
static const int FONT_COUNT = sizeof(FONTS) / sizeof(FONTS[0]);
static_assert(FONT_COUNT == GLASS, "re-run tools/build_fonts.py after changing the theme list");
static int current = 0, fontChoice = -1;
static ThemeColors glassColors = THEMES[GLASS];

const ThemeFonts &themeFonts() { return FONTS[fontChoice >= 0 ? fontChoice : current == GLASS ? 0 : current]; }
int themeFontCount() { return FONT_COUNT; }
void themeFontSelect(int index) { fontChoice = index >= 0 && index < FONT_COUNT ? index : -1; }

int themeCount() { return THEME_COUNT; }
int themeIndex() { return current; }
bool themeIsGlass() { return current == GLASS; }
void themeGlassAccent(uint32_t rgb) { glassColors.accent = rgb; }
const ThemeColors &theme() { return current == GLASS ? glassColors : THEMES[current]; }
const ThemeColors &themeAt(int i) { return THEMES[i]; }

void themeSelect(int index) {
    if (index >= 0 && index < THEME_COUNT) current = index;
}

lv_color_t themeHex(uint32_t rgb) { return lv_color_hex(rgb); }

void themeBegin(lv_display_t *disp) {
    lv_theme_t *th = lv_theme_default_init(disp, lv_color_hex(THEME_ACCENT), lv_color_hex(THEME_ACCENT),
                                           true, &lv_font_montserrat_14);
    lv_display_set_theme(disp, th);
}

lv_color_t loadColor(float p) {
    return lv_color_hex(p < 60 ? theme().ok : p < 85 ? theme().warn : theme().high);
}

lv_color_t tempColor(float c) {
    return lv_color_hex(c < 65 ? theme().ok : c < 80 ? theme().warn : theme().high);
}

lv_obj_t *themeScreen(const char *backgroundName) {
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(theme().bg), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    const lv_image_dsc_t *bg = backgroundName ? backgroundGet(backgroundName) : nullptr;
    if (bg) {
        // Already darkened by BG_DIM when loaded, so no overlay has to be blended every frame
        lv_obj_t *img = lv_image_create(scr);
        lv_image_set_src(img, bg);
        lv_obj_center(img);
    }
    return scr;
}
