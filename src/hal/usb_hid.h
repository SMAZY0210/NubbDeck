// The deck as a USB keyboard, media keys and mouse wheel (alongside the serial port).
//
// Each of the 14 keys has a saved action (KeyCfg), edited from a phone (src/net/keys_web.cpp)
// and kept in flash. The UI reads each key's label and icon for the on-screen key map.
#pragma once
#include <stdint.h>

// KK_SOUND: plays one of the soundboard's 12 sounds (code = 0-11) through the PC app
enum KeyKind : uint8_t { KK_NONE, KK_SHORTCUT, KK_MEDIA, KK_TEXT, KK_SOUND, KK_KIND_COUNT };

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
    const char *icon;    // an LV_SYMBOL_* string ("" when the icon is an image)
    const void *img;     // an lv_image_dsc_t (24x24 alpha mask, tint it), or nullptr
};

// Icons people upload from the PC app: kept in flash, any key can use them. A key's icon index
// is KEY_ICON_USER + slot for these (their name is "u<slot>", e.g. "u3").
static const int KEY_ICON_USER = 100, KEY_ICON_USER_MAX = 24, KEY_ICON_PX = 24 * 24;

static const int KEY_COUNT = 14;

void hidBegin();                       // also loads the saved key actions
bool hidReady();                       // the PC has set the deck up as a keyboard
// Away from the PC (From anywhere): while USB isn't set up and active() says the PC app is
// reachable over the internet, keys and the knobs' own actions go to it as '!rkey'/'!rknob' lines
void hidSetRemote(bool (*active)(), void (*send)(const char *line));
void hidMediaKey(int which);
void hidSetSoundHandler(void (*play)(int sound));   // what a Sound key does (the app plays it through the PC)
const char *appSoundName(int i);       // the soundboard's names (app.cpp), for the phone page           // 0 previous, 1 play/pause, 2 next (when the PC app isn't there)
KeyAction hidKeyAction(int key);       // key 0..13
void hidKey(int key);                  // run that key's action
void hidRunConfig(const KeyCfg &k);    // run an action that isn't one of the keys (scheduled keys)
bool hidConnected();                   // something will receive keys: USB, Bluetooth, or the PC app over the internet
void hidKnobTurn(int knob, int delta); // knobs 0..2 (Knob 4 drives the screen), their built-in jobs
void hidKnobPress(int knob);

// What a knob does, when the PC app sets it (companion/PROTOCOL.md, phase 4). KT_PC / KPF_PC:
// the PC app handles it (app or mic volume); the deck only reports the turn or press.
enum KnobTurnFn : uint8_t { KT_VOLUME, KT_SCROLL, KT_ZOOM, KT_TRACKS, KT_PC, KT_COUNT };
enum KnobPressFn : uint8_t { KPF_MUTE, KPF_MIDDLE, KPF_ZOOMRESET, KPF_PLAY, KPF_NONE, KPF_PC };
void hidKnobAction(KnobTurnFn fn, int delta);
void hidKnobPressAction(KnobPressFn fn);
KnobTurnFn hidKnobDefaultTurn(int knob);
KnobPressFn hidKnobDefaultPress(int knob);
const char *hidKnobName(int knob);
const char *hidKnobIcon(int knob);

// Keys for the app in front (from the PC app, companion/PROTOCOL.md phase 5). They replace
// some keys until cleared; the saved actions stay as they are underneath.
void hidSetKeyOverride(int key, const KeyCfg &cfg);
void hidClearKeyOverrides();
int hidIconByName(const char *name);   // -1 if there's no such icon

// Saved key actions
const KeyCfg &hidKeyConfig(int key);
void hidSetKeyConfig(int key, const KeyCfg &cfg);   // in memory; call hidSaveKeys() to keep it
void hidSaveKeys();
void hidResetKeys();                   // back to the built-in layout, and saved
int hidIconCount();                   // the built-in icons (uploaded ones aren't counted)
void hidIconsBegin();                  // mounts the flash storage and loads the uploaded icons
bool hidIconPut(int slot, const uint8_t *px, const char *name);   // px: 24x24 alpha mask
void hidIconDelete(int slot);
const char *hidIconUserName(int slot); // nullptr when the slot is empty
const char *hidIconName(int i);
const char *hidIconSymbol(int i);

// Test taps that do nothing visible: F13 (no normal keyboard has it), and Ctrl alone
void hidTestF13();
void hidTestCtrl();
