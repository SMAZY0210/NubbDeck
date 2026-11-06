// The deck as a USB keyboard, media keys and mouse wheel (alongside the serial port).
//
// One table, KEY_ACTIONS in usb_hid.cpp, says what each of the 14 keys does. The UI reads its
// labels and icons for the on-screen key map, so the two always agree.
#pragma once
#include <stdint.h>

struct KeyAction {
    const char *label;   // short, fits a 61 px key tile
    const char *icon;    // an LV_SYMBOL_* string
};

void hidBegin();
bool hidReady();                       // the PC has set the deck up as a keyboard
const KeyAction &hidKeyAction(int key);   // key 0..13
void hidKey(int key);                  // tap that key's action
void hidKnobTurn(int knob, int delta); // knobs 0..2 (Knob 4 drives the screen)
void hidKnobPress(int knob);
const char *hidKnobName(int knob);
const char *hidKnobIcon(int knob);
// Test taps that do nothing visible: F13 (no normal keyboard has it), and Ctrl alone
void hidTestF13();
void hidTestCtrl();
