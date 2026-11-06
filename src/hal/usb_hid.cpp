#include "usb_hid.h"
#include <Arduino.h>
#include <lvgl.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "USBHIDConsumerControl.h"
#include "USBHIDMouse.h"

// Created before setup(): the USB stack starts before then, and each of these adds itself
// to the USB description as it's constructed.
static USBHIDKeyboard keyboard;
static USBHIDConsumerControl media;
static USBHIDMouse mouse;

enum Kind : uint8_t { K_SHORTCUT, K_MEDIA };

struct Action {
    KeyAction ui;
    Kind kind;
    uint8_t mods[3];   // modifier keys held for a shortcut (0 = none)
    uint16_t code;     // the key for a shortcut, or the media usage code
};

// Windows shortcuts. Keys 1-7 are the top row, 8-14 the bottom row.
static const Action KEY_ACTIONS[14] = {
    {{"Copy", LV_SYMBOL_COPY}, K_SHORTCUT, {KEY_LEFT_CTRL}, 'c'},
    {{"Paste", LV_SYMBOL_PASTE}, K_SHORTCUT, {KEY_LEFT_CTRL}, 'v'},
    {{"Undo", LV_SYMBOL_LEFT}, K_SHORTCUT, {KEY_LEFT_CTRL}, 'z'},
    {{"Snip", LV_SYMBOL_IMAGE}, K_SHORTCUT, {KEY_LEFT_GUI, KEY_LEFT_SHIFT}, 's'},
    {{"Files", LV_SYMBOL_DIRECTORY}, K_SHORTCUT, {KEY_LEFT_GUI}, 'e'},
    {{"Desktop", LV_SYMBOL_HOME}, K_SHORTCUT, {KEY_LEFT_GUI}, 'd'},
    {{"Lock", LV_SYMBOL_EYE_CLOSE}, K_SHORTCUT, {KEY_LEFT_GUI}, 'l'},
    {{"Prev", LV_SYMBOL_PREV}, K_MEDIA, {}, CONSUMER_CONTROL_SCAN_PREVIOUS},
    {{"Play", LV_SYMBOL_PLAY}, K_MEDIA, {}, CONSUMER_CONTROL_PLAY_PAUSE},
    {{"Next", LV_SYMBOL_NEXT}, K_MEDIA, {}, CONSUMER_CONTROL_SCAN_NEXT},
    {{"Mute", LV_SYMBOL_MUTE}, K_MEDIA, {}, CONSUMER_CONTROL_MUTE},
    {{"Mic", LV_SYMBOL_AUDIO}, K_SHORTCUT, {KEY_LEFT_GUI, KEY_LEFT_ALT}, 'k'},
    {{"Emoji", LV_SYMBOL_OK}, K_SHORTCUT, {KEY_LEFT_GUI}, '.'},
    {{"Tasks", LV_SYMBOL_LIST}, K_SHORTCUT, {KEY_LEFT_CTRL, KEY_LEFT_SHIFT}, KEY_ESC},
};

static const char *KNOB_NAMES[3] = {"Volume", "Scroll", "Zoom"};
static const char *KNOB_ICONS[3] = {LV_SYMBOL_VOLUME_MAX, LV_SYMBOL_DOWN, LV_SYMBOL_PLUS};

void hidBegin() {
    keyboard.begin();
    media.begin();
    mouse.begin();
}

bool hidReady() { return (bool)USB; }   // started, and the PC has set the device up

const KeyAction &hidKeyAction(int key) { return KEY_ACTIONS[key].ui; }
const char *hidKnobName(int k) { return KNOB_NAMES[k]; }
const char *hidKnobIcon(int k) { return KNOB_ICONS[k]; }

static void tapMedia(uint16_t code) {
    media.press(code);
    delay(8);
    media.release();
}

// The library's press() turns a modifier into "key 0" and sends nothing, so a modifier on its
// own (Ctrl held for zoom) never reached the PC. pressRaw() with the HID modifier code (0xE0+)
// sends it straight away, the way a real keyboard reports Ctrl going down before C.
static void pressModifier(uint8_t m) {
    if (m >= KEY_LEFT_CTRL && m <= 0x87) keyboard.pressRaw(0xE0 + (m - KEY_LEFT_CTRL));
}

static void tapShortcut(const Action &a) {
    for (uint8_t m : a.mods) {
        if (m) pressModifier(m);
    }
    keyboard.press((uint8_t)a.code);
    delay(8);
    keyboard.releaseAll();
}

void hidKey(int key) {
    if (key < 0 || key >= 14) return;
    const Action &a = KEY_ACTIONS[key];
    if (a.kind == K_MEDIA) tapMedia(a.code);
    else tapShortcut(a);
    Serial.printf("hid: key %d -> %s%s\n", key + 1, a.ui.label, hidReady() ? "" : " (PC not connected)");
}

void hidKnobTurn(int k, int delta) {
    if (delta == 0) return;
    switch (k) {
        case 0:   // PC volume, one step per click
            for (int i = 0; i < abs(delta); i++) tapMedia(delta > 0 ? CONSUMER_CONTROL_VOLUME_INCREMENT : CONSUMER_CONTROL_VOLUME_DECREMENT);
            break;
        case 1:   // scroll whatever is under the mouse; clockwise scrolls down
            mouse.move(0, 0, (int8_t)constrain(-delta, -127, 127));
            break;
        case 2:   // zoom: Ctrl + wheel
            pressModifier(KEY_LEFT_CTRL);
            delay(4);
            mouse.move(0, 0, (int8_t)constrain(delta, -127, 127));
            delay(4);
            keyboard.releaseAll();
            break;
    }
}

void hidTestF13() {
    size_t a = keyboard.press(KEY_F13);
    delay(30);
    keyboard.releaseAll();
    Serial.printf("hid: test F13 sent (press returned %u, usb ready %d)\n", (unsigned)a, hidReady());
}

void hidTestCtrl() {
    pressModifier(KEY_LEFT_CTRL);
    size_t a = 1;
    delay(30);
    keyboard.releaseAll();
    Serial.printf("hid: test Ctrl sent (press returned %u)\n", (unsigned)a);
}

void hidKnobPress(int k) {
    switch (k) {
        case 0: tapMedia(CONSUMER_CONTROL_MUTE); break;
        case 1: mouse.click(MOUSE_MIDDLE); break;
        case 2: {   // reset zoom: Ctrl+0
            pressModifier(KEY_LEFT_CTRL);
            keyboard.press('0');
            delay(8);
            keyboard.releaseAll();
            break;
        }
    }
    Serial.printf("hid: knob %d press\n", k + 1);
}
