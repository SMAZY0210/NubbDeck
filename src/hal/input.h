// Keys and knobs. A background task scans them and queues events for the UI.
#pragma once
#include <Arduino.h>

enum InputType : uint8_t {
    INPUT_KEY_DOWN,    // index = key 0..13 (SW1..SW14)
    INPUT_KEY_UP,
    INPUT_KNOB_TURN,   // index = knob 0..3, delta = detents, positive is clockwise
    INPUT_KNOB_DOWN,
    INPUT_KNOB_UP,
    INPUT_KNOB_PRESS,  // released before the hold time
    INPUT_KNOB_HOLD,   // still down after the hold time; no PRESS follows
};

struct InputEvent {
    InputType type;
    uint8_t index;
    int8_t delta;
};

void inputBegin();
bool inputPoll(InputEvent &e);          // false when the queue is empty
void inputInject(const InputEvent &e);  // for testing the UI without touching the hardware
