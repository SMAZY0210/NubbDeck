// The deck as a USB keyboard, media keys and mouse wheel (alongside the serial port).
//
// Each of the 14 keys has a saved action (KeyCfg), edited from a phone (src/net/keys_web.cpp)
// and kept in flash. The UI reads each key's label and icon for the on-screen key map.
#pragma once
#include <stdint.h>

enum KeyKind : uint8_t { KK_NONE, KK_SHORTCUT, KK_MEDIA, KK_TEXT, KK_KIND_COUNT };

// Modifier bits for a shortcut
enum : uint8_t { MOD_CTRL = 1, MOD_SHIFT = 2, MOD_ALT = 4, MOD_WIN = 8 };

struct KeyCfg {
    uint8_t kind;      // KeyKind
    uint8_t mods;      // MOD_* bits, for a shortcut
    uint16_t code;     // shortcut: an Arduino key code (ASCII or KEY_*); media: a consumer usage code
    uint8_t icon;      // index into the icon list (hidIconCount)
    char label[11];    // shown on the key tile
    char text[41];     // typed, for KK_TEXT
};

struct KeyAction {
    const char *label;   // short, fits a 61 px key tile
    const char *icon;    // an LV_SYMBOL_* string
};

static const int KEY_COUNT = 14;

void hidBegin();                       // also loads the saved key actions
bool hidReady();                       // the PC has set the deck up as a keyboard
KeyAction hidKeyAction(int key);       // key 0..13
void hidKey(int key);                  // run that key's action
void hidKnobTurn(int knob, int delta); // knobs 0..2 (Knob 4 drives the screen)
void hidKnobPress(int knob);
const char *hidKnobName(int knob);
const char *hidKnobIcon(int knob);

// Saved key actions
const KeyCfg &hidKeyConfig(int key);
void hidSetKeyConfig(int key, const KeyCfg &cfg);   // in memory; call hidSaveKeys() to keep it
void hidSaveKeys();
void hidResetKeys();                   // back to the built-in layout, and saved
int hidIconCount();
const char *hidIconName(int i);
const char *hidIconSymbol(int i);

// Test taps that do nothing visible: F13 (no normal keyboard has it), and Ctrl alone
void hidTestF13();
void hidTestCtrl();
