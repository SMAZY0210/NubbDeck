// Animated robot face: two eyes (and a few extras) built from LVGL shapes.
//
// Every face opens its eyes when it appears and closes them when it goes. On top of that,
// each expression has its own motion: blinking, a drifting gaze, a bounce, a pulse, floating
// "z"s and so on. Call robotTick() often (every frame or two) to animate it.
#pragma once
#include <lvgl.h>
#include <stdint.h>

enum RobotExpr : uint8_t {
    RB_NEUTRAL, RB_HAPPY, RB_SLEEPY, RB_SURPRISED, RB_WINK, RB_LOVE, RB_LOOK, RB_SAD,
    RB_ASLEEP,   // night sleep: dozes off, then sleeps until robotWake()
    RB_WORRIED,  // brows up, a drop of sweat (low battery)
    RB_GLANCE,   // looking right, towards the knobs
    RB_COUNT
};

struct Robot;

// The face is laid out on a 480 x 240 grid; scale shrinks it (0.3 for a small face in a card).
// durationMs = 0 keeps it up until robotDelete(); otherwise the eyes close at the end.
// bg is the colour behind the face (used to cut shapes for some expressions).
Robot *robotCreate(lv_obj_t *parent, RobotExpr e, int x, int y, float scale,
                   uint32_t eyeColor, uint32_t bg, uint32_t durationMs);
void robotTick(Robot *r, uint32_t now);
bool robotDone(Robot *r, uint32_t now);     // true once a timed face has finished closing
void robotDelete(Robot *r);                // removes its objects too
const char *robotName(RobotExpr e);
void robotDebug(Robot *r, uint32_t now);   // prints where the eyes really are, over serial

// Night sleep (RB_ASLEEP)
void robotPoke(Robot *r);     // stirs: one eye peeks open for a moment
void robotWake(Robot *r);     // wakes up: eyes open and look around, then robotDone() turns true
bool robotWaking(Robot *r);
