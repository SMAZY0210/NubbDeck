#include "touch_test.h"
#include <Arduino.h>
#include <lvgl.h>
#include "app_config.h"
#include "theme.h"
#include "../hal/display.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static lv_obj_t *lblRaw, *lblPoint, *lblState, *dot;
static uint32_t lastUpdate, lastPrint;
static int stuckCount;
static uint16_t lastX, lastY;

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_align_t align, int x, int y) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, themeHex(THEME_INK), 0);
    lv_obj_align(l, align, x, y);
    return l;
}

void touchTestShow() {
    lv_obj_t *scr = themeScreen(nullptr);

    // Corner targets: tap each and check the dot lands on it
    const lv_align_t corners[] = {LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT, LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_RIGHT};
    for (auto c : corners) {
        lv_obj_t *t = lv_obj_create(scr);
        lv_obj_set_size(t, 24, 24);
        lv_obj_set_style_radius(t, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(t, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(t, themeHex(THEME_MUTED), 0);
        lv_obj_set_style_border_width(t, 2, 0);
        lv_obj_align(t, c, (c == LV_ALIGN_TOP_LEFT || c == LV_ALIGN_BOTTOM_LEFT) ? 20 : -20,
                     (c == LV_ALIGN_TOP_LEFT || c == LV_ALIGN_TOP_RIGHT) ? 20 : -20);
    }

    lblState = label(scr, &lv_font_montserrat_28, LV_ALIGN_CENTER, 0, -50);
    lblRaw = label(scr, &lv_font_montserrat_20, LV_ALIGN_CENTER, 0, 0);
    lblPoint = label(scr, &lv_font_montserrat_20, LV_ALIGN_CENTER, 0, 36);

    dot = lv_obj_create(scr);
    lv_obj_set_size(dot, 16, 16);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, themeHex(THEME_ACCENT), 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);

    lv_screen_load(scr);
    Serial.println("touch test: press the screen. Columns: pressed raw_x raw_y z screen_x screen_y");
}

void touchTestUpdate() {
    if (millis() - lastUpdate < 50) return;
    lastUpdate = millis();

    TouchRaw r = touchReadRaw();
    int16_t sx = -1, sy = -1;
    bool hasPoint = touchReadPoint(sx, sy);

    // Values that never change while "pressed" usually mean a stuck line, not a real touch
    if (r.pressed && r.x == lastX && r.y == lastY) stuckCount++;
    else stuckCount = 0;
    lastX = r.x;
    lastY = r.y;

    if (!touchActive() && !r.pressed) lv_label_set_text(lblState, "NO TOUCH");
    else if (stuckCount > 40) lv_label_set_text(lblState, "STUCK");
    else lv_label_set_text(lblState, r.pressed ? "PRESSED" : "-");
    lv_label_set_text_fmt(lblRaw, "%u  %u  z %u", r.x, r.y, r.z);
    if (hasPoint) {
        lv_label_set_text_fmt(lblPoint, "%d , %d", sx, sy);
        lv_obj_set_pos(dot, sx - 8, sy - 8);
        lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(lblPoint, "");
        lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
    }

    if (millis() - lastPrint > 200) {
        lastPrint = millis();
        Serial.printf("%d %4u %4u %4u %4d %4d\n", r.pressed, r.x, r.y, r.z, sx, sy);
    }
}
