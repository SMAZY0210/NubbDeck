#include "robot.h"
#include <Arduino.h>
#include <math.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

static const uint32_t LOVE_COLOR = 0xFF6B8A;
static const uint32_t OPEN_MS = 260, CLOSE_MS = 260;

// Design grid (matches the canvas): eyes centred at x 160 / 320, y 116
static const float EYE_X[2] = {160, 320}, EYE_Y = 116;
static const float BOX_W = 128, BOX_H = 140;   // each eye's clipping box, in grid units

struct Robot {
    RobotExpr expr;
    float s;
    int x0, y0;
    uint32_t color, bg, start, duration;
    lv_obj_t *root;
    lv_obj_t *eyeBox[2];     // clips its contents: shrinking its height closes the eye
    lv_obj_t *eyeArt[2];     // the eye's shapes, centred inside eyeBox
    lv_obj_t *zz[2];
    lv_obj_t *lid[2];      // small sleeping face: closed eyes as curved lines (a sliver of eye is too thin to see)
    uint32_t nextBlink;
    uint32_t pokeAt, wakeAt;   // night sleep: when it last stirred, and when it started waking (0 = not)
};

static const uint32_t DOZE_MS = 3200, POKE_MS = 900, WAKE_MS = 1300;

const char *robotName(RobotExpr e) {
    static const char *NAMES[RB_COUNT] = {"neutral", "happy", "sleepy", "surprised", "wink", "love", "look", "sad", "asleep", "worried", "glance"};
    return e < RB_COUNT ? NAMES[e] : "?";
}

static lv_obj_t *plain(lv_obj_t *parent) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *shape(lv_obj_t *parent, Robot *r, float cx, float cy, float w, float h, float radius, uint32_t color) {
    lv_obj_t *o = plain(parent);
    lv_obj_set_size(o, lroundf(w * r->s), lroundf(h * r->s));
    lv_obj_set_pos(o, lroundf((cx - w / 2) * r->s), lroundf((cy - h / 2) * r->s));
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius >= 999 ? LV_RADIUS_CIRCLE : lroundf(radius * r->s), 0);
    return o;
}

// "^" eye: the top of a thick rounded arc
static void happyEye(lv_obj_t *parent, Robot *r, float cx, float cy) {
    float d = 100;
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
    lv_obj_set_size(a, lroundf(d * r->s), lroundf(d * r->s));
    lv_obj_set_pos(a, lroundf((cx - d / 2) * r->s), lroundf((cy + 26 - d / 2) * r->s));
    lv_obj_set_style_pad_all(a, 0, 0);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_angles(a, 205, 335);
    lv_obj_set_style_arc_width(a, lroundf(22 * r->s), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(r->color), LV_PART_INDICATOR);
}

// A closed eye: the bottom of a circle, 92 wide and 16 deep in grid units
static lv_obj_t *closedEye(Robot *r, int i) {
    const float R = 81;   // to the line's outer edge; the line is 14 thick
    lv_obj_t *a = lv_arc_create(r->root);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_set_size(a, lroundf(2 * R * r->s), lroundf(2 * R * r->s));
    lv_obj_set_pos(a, lroundf((EYE_X[i] - R) * r->s), lroundf((92 - R) * r->s));
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_angles(a, 52, 128);
    lv_obj_set_style_arc_width(a, LV_MAX(3, lroundf(14 * r->s)), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(r->color), LV_PART_INDICATOR);
    lv_obj_add_flag(a, LV_OBJ_FLAG_HIDDEN);
    return a;
}

static void showIf(lv_obj_t *o, bool on) {   // only touches it on a change, so nothing is redrawn for free
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != on) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void heartEye(lv_obj_t *parent, Robot *r, float cx, float cy) {
    // A square turned 45 degrees with a circle on each upper side
    float a = 58, off = a / 2 * 0.7071f;
    float sqY = cy + 12;
    lv_obj_t *sq = shape(parent, r, cx, sqY, a, a, 6, LOVE_COLOR);
    lv_obj_set_style_transform_pivot_x(sq, lroundf(a * r->s / 2), 0);
    lv_obj_set_style_transform_pivot_y(sq, lroundf(a * r->s / 2), 0);
    lv_obj_set_style_transform_rotation(sq, 450, 0);
    shape(parent, r, cx - off, sqY - off, a, a, 999, LOVE_COLOR);
    shape(parent, r, cx + off, sqY - off, a, a, 999, LOVE_COLOR);
}

static void buildEye(Robot *r, int i) {
    // Contents are drawn in the eye box's own coordinates: its centre is (BOX_W/2, BOX_H/2)
    lv_obj_t *art = r->eyeArt[i];
    float cx = BOX_W / 2, cy = BOX_H / 2;
    switch (r->expr) {
        case RB_HAPPY:
            happyEye(art, r, cx, cy);
            break;
        case RB_WINK:
            if (i == 1) happyEye(art, r, cx, cy);
            else shape(art, r, cx, cy, 96, 120, 32, r->color);
            break;
        case RB_SLEEPY:
            shape(art, r, cx, cy + 30, 100, 50, 22, r->color);
            break;
        case RB_SURPRISED:
            shape(art, r, cx, cy, 116, 116, 999, r->color);
            break;
        case RB_LOVE:
            heartEye(art, r, cx, cy);
            break;
        case RB_WORRIED:
            shape(art, r, cx, cy + 6, 92, 104, 30, r->color);
            break;
        case RB_SAD: {
            shape(art, r, cx, cy + 4, 96, 116, 32, r->color);
            // A background-coloured bar across the top, sloping down towards the nose
            lv_obj_t *cut = shape(art, r, cx, cy - 66, 150, 60, 0, r->bg);
            lv_obj_set_style_transform_pivot_x(cut, lroundf(75 * r->s), 0);
            lv_obj_set_style_transform_pivot_y(cut, lroundf(30 * r->s), 0);
            lv_obj_set_style_transform_rotation(cut, i == 0 ? 160 : -160, 0);
            break;
        }
        default:   // neutral, look
            shape(art, r, cx, cy, 96, 120, 32, r->color);
            break;
    }
}

Robot *robotCreate(lv_obj_t *parent, RobotExpr e, int x, int y, float scale, uint32_t eyeColor, uint32_t bg, uint32_t durationMs) {
    Robot *r = new Robot();
    r->expr = e;
    r->s = scale;
    r->x0 = x;
    r->y0 = y;
    r->color = eyeColor;
    r->bg = bg;
    r->start = millis();
    r->duration = durationMs;
    r->nextBlink = r->start + 1800 + random(1500);
    r->root = plain(parent);
    lv_obj_set_pos(r->root, x, y);
    lv_obj_set_size(r->root, lroundf(480 * scale), lroundf(240 * scale));
    lv_obj_add_flag(r->root, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    if (e == RB_HAPPY) {   // rosy cheeks
        for (int i = 0; i < 2; i++) {
            lv_obj_t *c = shape(r->root, r, i ? 364 : 116, 170, 40, 20, 999, LOVE_COLOR);
            lv_obj_set_style_bg_opa(c, LV_OPA_50, 0);
        }
    }
    if (e == RB_WORRIED) {   // brows rising towards the middle, and a drop of sweat
        for (int i = 0; i < 2; i++) {
            lv_obj_t *b = shape(r->root, r, i ? 324 : 156, 46, 92, 12, 999, eyeColor);
            lv_obj_set_style_transform_pivot_x(b, lroundf(46 * scale), 0);
            lv_obj_set_style_transform_pivot_y(b, lroundf(6 * scale), 0);
            lv_obj_set_style_transform_rotation(b, i ? 105 : -105, 0);
        }
        shape(r->root, r, 412, 96, 18, 26, 999, 0x2E9BE8);
    }
    if (e == RB_SURPRISED) {   // small "o" mouth
        lv_obj_t *m = shape(r->root, r, 240, 212, 32, 40, 999, bg);
        lv_obj_set_style_border_color(m, lv_color_hex(eyeColor), 0);
        lv_obj_set_style_border_width(m, lroundf(7 * scale), 0);
    }
    for (int i = 0; i < 2; i++) {
        r->eyeBox[i] = plain(r->root);
        r->eyeArt[i] = plain(r->eyeBox[i]);
        lv_obj_set_size(r->eyeArt[i], lroundf(BOX_W * scale), lroundf(BOX_H * scale));
        lv_obj_add_flag(r->eyeArt[i], LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        buildEye(r, i);
        r->zz[i] = r->lid[i] = nullptr;
    }
    if (e == RB_ASLEEP && scale <= 0.5f) {
        for (int i = 0; i < 2; i++) r->lid[i] = closedEye(r, i);
    }
    if ((e == RB_SLEEPY && scale > 0.5f) || e == RB_ASLEEP) {
        for (int i = 0; i < 2; i++) {
            lv_obj_t *z = lv_label_create(r->root);
            lv_label_set_text(z, "z");
            lv_obj_set_style_text_font(z, scale <= 0.5f ? &lv_font_montserrat_14 : i ? &lv_font_montserrat_20 : &lv_font_montserrat_28, 0);
            lv_obj_set_style_text_color(z, lv_color_hex(eyeColor), 0);
            r->zz[i] = z;
        }
    }
    robotTick(r, r->start);
    return r;
}

static float ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }

static float since(uint32_t now, uint32_t at) {
    int32_t d = (int32_t)(now - at);
    return d > 0 ? (float)d : 0;
}

// Night sleep. The eye is the plain round-rect, with a lid coming down from the top:
// the clipping box keeps its bottom edge fixed and only its height changes.
static void asleepTick(Robot *r, uint32_t now, float t) {
    const float s = r->s, SLEEP_OPEN = 0.16f;
    float o;   // how open: 1 = wide, SLEEP_OPEN = a thin sliver
    if (t < DOZE_MS) {
        o = 1 - (1 - SLEEP_OPEN) * ease(t / DOZE_MS);
        static const float BLINKS[2] = {900, 1900};   // two slow, heavy blinks while dozing off
        for (float at : BLINKS) {
            if (t >= at && t < at + 420) o *= 1 - 0.85f * sinf((t - at) / 420 * 3.1416f);
        }
    } else {
        o = SLEEP_OPEN + 0.03f * sinf(t / 1400.0f);   // slow breathing
    }
    bool waking = r->wakeAt != 0;
    float dx = 0, dy = 0;
    if (waking) {
        float wt = since(now, r->wakeAt);
        o = fmaxf(o, SLEEP_OPEN + (1 - SLEEP_OPEN) * ease(wt / 420));
        dy = -6 * ease(wt / 420);
        if (wt > 420) dx = 34 * sinf((wt - 420) / 880 * 6.2832f);   // a quick look around
    }
    for (int i = 0; i < 2; i++) {
        float oi = o;
        if (!waking && i == 1 && r->pokeAt) {   // one eye peeks when a key or knob is used
            float pt = since(now, r->pokeAt);
            if (pt < POKE_MS) oi = fmaxf(oi, SLEEP_OPEN + 0.33f * sinf(pt / POKE_MS * 3.1416f));
        }
        if (r->lid[i]) {
            bool shut = !waking && oi <= SLEEP_OPEN + 0.05f;
            showIf(r->lid[i], shut);
            showIf(r->eyeBox[i], !shut);
            if (shut) continue;
        }
        float h = BOX_H * oi;
        int bw = lroundf(BOX_W * s), bh = LV_MAX(1, lroundf(h * s));
        lv_obj_set_size(r->eyeBox[i], bw, bh);
        lv_obj_set_pos(r->eyeBox[i], lroundf((EYE_X[i] - BOX_W / 2 + dx) * s), lroundf((EYE_Y + BOX_H / 2 - h + dy) * s));
        lv_obj_set_y(r->eyeArt[i], -lroundf((BOX_H - h) * s));
    }
    // "z"s only once it's properly asleep, and gone as it wakes
    float zf = waking ? 1 - ease(since(now, r->wakeAt) / 300) : ease((t - DOZE_MS) / 800);
    for (int i = 0; i < 2; i++) {
        if (!r->zz[i]) continue;
        float p = fmodf(t / 2600.0f + i * 0.5f, 1.0f);
        lv_obj_set_pos(r->zz[i], lroundf((392 + 26 * i + 10 * p) * s), lroundf((84 - 44 * p) * s));
        lv_obj_set_style_text_opa(r->zz[i], (lv_opa_t)(255 * zf * (p < 0.2f ? p / 0.2f : 1 - (p - 0.2f) / 0.8f)), 0);
    }
}

void robotPoke(Robot *r) {
    if (r && !r->wakeAt) r->pokeAt = millis();
}

void robotWake(Robot *r) {
    if (r && !r->wakeAt) r->wakeAt = millis();
}

bool robotWaking(Robot *r) { return r && r->wakeAt; }

void robotTick(Robot *r, uint32_t now) {
    if (!r) return;
    // Signed, so a "now" taken just before the face was created counts as time 0, not as ~49 days
    int32_t elapsed = (int32_t)(now - r->start);
    float t = (float)LV_MAX(elapsed, 0);
    float s = r->s;
    if (r->expr == RB_ASLEEP) {
        asleepTick(r, now, t);
        return;
    }

    // Eyes open on arrival and close at the end
    float open = ease(t / OPEN_MS);
    if (r->duration) open = fminf(open, ease((float)(r->duration - (int32_t)t) / CLOSE_MS));

    // Blinks, for the expressions with round-rect eyes
    bool blinks = r->expr == RB_NEUTRAL || r->expr == RB_LOOK || r->expr == RB_SAD || r->expr == RB_SURPRISED || r->expr == RB_WINK ||
                  r->expr == RB_WORRIED || r->expr == RB_GLANCE;
    float blink = 1;
    if (blinks && now >= r->nextBlink) {
        float bt = (float)(now - r->nextBlink);
        if (bt < 160) blink = fabsf(bt - 80) / 80;   // shut and open again in 160 ms
        else r->nextBlink = now + 2200 + random(2200);
    }

    // Motion per expression (grid units)
    float dx = 5 * sinf(t / 1700.0f), dy = 3 * sinf(t / 1300.0f), scale = 1;
    switch (r->expr) {
        case RB_LOOK: dx = 46 * sinf(t * 6.2832f / 3200.0f); break;
        case RB_HAPPY: dy = -10 * fabsf(sinf(t * 6.2832f / 760.0f)); break;
        case RB_SLEEPY: dy = 6 * sinf(t / 1400.0f); dx = 0; break;
        case RB_LOVE: scale = 1 + 0.08f * sinf(t * 6.2832f / 620.0f); break;
        case RB_SURPRISED: scale = t < 420 ? 1 + 0.16f * sinf(t / 420.0f * 3.1416f) : 1; break;
        case RB_SAD: dy = 6 + 2 * sinf(t / 1600.0f); break;
        case RB_WORRIED: dx = 2.5f * sinf(t / 70.0f); dy = 0; break;   // a nervous tremble
        case RB_GLANCE: dx = 40 * ease(t / 300) + 3 * sinf(t / 900.0f); dy = 0; break;
        default: break;
    }

    for (int i = 0; i < 2; i++) {
        float o = open * ((r->expr == RB_WINK && i == 1) ? 1 : blink);
        float h = BOX_H * o;
        int bw = lroundf(BOX_W * s), bh = LV_MAX(1, lroundf(h * s));
        lv_obj_set_size(r->eyeBox[i], bw, bh);
        lv_obj_set_pos(r->eyeBox[i], lroundf((EYE_X[i] - BOX_W / 2 + dx) * s), lroundf((EYE_Y - h / 2 + dy) * s));
        lv_obj_set_y(r->eyeArt[i], -lroundf((BOX_H - h) / 2 * s));
        if (scale != 1) {
            lv_obj_set_style_transform_pivot_x(r->eyeBox[i], bw / 2, 0);
            lv_obj_set_style_transform_pivot_y(r->eyeBox[i], bh / 2, 0);
            lv_obj_set_style_transform_scale(r->eyeBox[i], lroundf(256 * scale), 0);
        }
    }

    // Sleepy "z"s drift up and fade, one after the other
    for (int i = 0; i < 2; i++) {
        if (!r->zz[i]) continue;
        float p = fmodf(t / 2200.0f + i * 0.5f, 1.0f);
        lv_obj_set_pos(r->zz[i], lroundf((392 + 26 * i + 10 * p) * s), lroundf((64 - 40 * p) * s));
        lv_obj_set_style_text_opa(r->zz[i], (lv_opa_t)(255 * open * (p < 0.2f ? p / 0.2f : 1 - (p - 0.2f) / 0.8f)), 0);
    }
}

void robotDebug(Robot *r, uint32_t now) {
    if (!r) {
        Serial.println("robot: none on screen");
        return;
    }
    lv_obj_update_layout(r->root);
    lv_area_t a;
    lv_obj_get_coords(r->root, &a);
    Serial.printf("robot: %s t=%u/%u root=(%d,%d)-(%d,%d) parent=%p hidden=%d children=%u\n", robotName(r->expr),
                  (unsigned)(now - r->start), (unsigned)r->duration, (int)a.x1, (int)a.y1, (int)a.x2, (int)a.y2,
                  (void *)lv_obj_get_parent(r->root), lv_obj_has_flag(r->root, LV_OBJ_FLAG_HIDDEN), (unsigned)lv_obj_get_child_count(r->root));
    for (int i = 0; i < 2; i++) {
        lv_area_t b, c;
        lv_obj_get_coords(r->eyeBox[i], &b);
        lv_obj_get_coords(r->eyeArt[i], &c);
        lv_obj_t *first = lv_obj_get_child(r->eyeArt[i], 0);
        lv_area_t d = {0, 0, 0, 0};
        if (first) lv_obj_get_coords(first, &d);
        Serial.printf("robot:   eye%d box=(%d,%d)-(%d,%d) art=(%d,%d)-(%d,%d) shape=(%d,%d)-(%d,%d) shapes=%u color=%06x\n", i,
                      (int)b.x1, (int)b.y1, (int)b.x2, (int)b.y2, (int)c.x1, (int)c.y1, (int)c.x2, (int)c.y2,
                      (int)d.x1, (int)d.y1, (int)d.x2, (int)d.y2, (unsigned)lv_obj_get_child_count(r->eyeArt[i]), (unsigned)r->color);
    }
}

bool robotDone(Robot *r, uint32_t now) {
    if (r && r->expr == RB_ASLEEP) return r->wakeAt && since(now, r->wakeAt) >= WAKE_MS;
    // Signed for the same reason as in robotTick: the caller's "now" can predate the face
    return r && r->duration && (int32_t)(now - r->start) >= (int32_t)r->duration;
}

void robotDelete(Robot *r) {
    if (!r) return;
    if (r->root) lv_obj_delete(r->root);
    delete r;
}
