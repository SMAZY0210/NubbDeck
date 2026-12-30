#include "usb_hid.h"
#include <Arduino.h>
#include <Preferences.h>
#include <lvgl.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "USBHIDConsumerControl.h"
#include "USBHIDMouse.h"
#include "ble_hid.h"
#include "key_icons.h"
#include <LittleFS.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

// Every action goes out over USB and, when a device is paired and connected, Bluetooth too

// Created before setup(): the USB stack starts before then, and each of these adds itself
// to the USB description as it's constructed.
static USBHIDKeyboard keyboard;
static USBHIDConsumerControl media;
static USBHIDMouse mouse;

// Icons a key can show. Order matters: saved key settings store the index, so add new
// ones at the end only.
static const struct { const char *name, *symbol; const uint8_t *img; } ICONS[] = {
    {"None", ""}, {"Copy", LV_SYMBOL_COPY}, {"Paste", LV_SYMBOL_PASTE}, {"Cut", LV_SYMBOL_CUT},
    {"Undo", LV_SYMBOL_LEFT}, {"Redo", LV_SYMBOL_RIGHT}, {"Save", LV_SYMBOL_SAVE}, {"Image", LV_SYMBOL_IMAGE},
    {"Folder", LV_SYMBOL_DIRECTORY}, {"Home", LV_SYMBOL_HOME}, {"Lock", LV_SYMBOL_EYE_CLOSE}, {"Eye", LV_SYMBOL_EYE_OPEN},
    {"Play", LV_SYMBOL_PLAY}, {"Pause", LV_SYMBOL_PAUSE}, {"Previous", LV_SYMBOL_PREV}, {"Next", LV_SYMBOL_NEXT},
    {"Stop", LV_SYMBOL_STOP}, {"Mute", LV_SYMBOL_MUTE}, {"Volume", LV_SYMBOL_VOLUME_MAX}, {"Quiet", LV_SYMBOL_VOLUME_MID},
    {"Mic", LV_SYMBOL_AUDIO}, {"Video", LV_SYMBOL_VIDEO}, {"Tick", LV_SYMBOL_OK}, {"Cross", LV_SYMBOL_CLOSE},
    {"List", LV_SYMBOL_LIST}, {"Settings", LV_SYMBOL_SETTINGS}, {"Keyboard", LV_SYMBOL_KEYBOARD}, {"Refresh", LV_SYMBOL_REFRESH},
    {"Plus", LV_SYMBOL_PLUS}, {"Minus", LV_SYMBOL_MINUS}, {"Edit", LV_SYMBOL_EDIT}, {"Trash", LV_SYMBOL_TRASH},
    {"Upload", LV_SYMBOL_UPLOAD}, {"Download", LV_SYMBOL_DOWNLOAD}, {"Bell", LV_SYMBOL_BELL}, {"Mail", LV_SYMBOL_ENVELOPE},
    {"Call", LV_SYMBOL_CALL}, {"Wi-Fi", LV_SYMBOL_WIFI}, {"Power", LV_SYMBOL_POWER}, {"Bolt", LV_SYMBOL_CHARGE},
    {"File", LV_SYMBOL_FILE}, {"Up", LV_SYMBOL_UP}, {"Down", LV_SYMBOL_DOWN}, {"Shuffle", LV_SYMBOL_SHUFFLE},
    {"Loop", LV_SYMBOL_LOOP}, {"Warning", LV_SYMBOL_WARNING}, {"Location", LV_SYMBOL_GPS}, {"Bluetooth", LV_SYMBOL_BLUETOOTH},
    // Image icons (tools/make_key_icons.py): no symbol in the font fits these
    {"Unlock", "", KEY_ICON_UNLOCK}, {"Padlock", "", KEY_ICON_PADLOCK}, {"Faster", "", KEY_ICON_FASTER}, {"Slower", "", KEY_ICON_SLOWER},
};
static const int ICON_COUNT = sizeof(ICONS) / sizeof(ICONS[0]);
const void *iconImage(int i);   // an image icon's descriptor (built-in or uploaded), or nullptr

static int iconIndex(const char *symbol) {
    for (int i = 0; i < ICON_COUNT; i++) if (strcmp(ICONS[i].symbol, symbol) == 0) return i;
    return 0;
}

// The built-in layout (Windows shortcuts). Keys 1-7 are the top row, 8-14 the bottom row.
static const struct { const char *label, *icon; uint8_t kind, mods; uint16_t code; } DEFAULTS[KEY_COUNT] = {
    {"Copy", LV_SYMBOL_COPY, KK_SHORTCUT, MOD_CTRL, 'c'},
    {"Paste", LV_SYMBOL_PASTE, KK_SHORTCUT, MOD_CTRL, 'v'},
    {"Undo", LV_SYMBOL_LEFT, KK_SHORTCUT, MOD_CTRL, 'z'},
    {"Snip", LV_SYMBOL_IMAGE, KK_SHORTCUT, MOD_WIN | MOD_SHIFT, 's'},
    {"Files", LV_SYMBOL_DIRECTORY, KK_SHORTCUT, MOD_WIN, 'e'},
    {"Desktop", LV_SYMBOL_HOME, KK_SHORTCUT, MOD_WIN, 'd'},
    {"Lock", LV_SYMBOL_EYE_CLOSE, KK_SHORTCUT, MOD_WIN, 'l'},
    {"Prev", LV_SYMBOL_PREV, KK_MEDIA, 0, CONSUMER_CONTROL_SCAN_PREVIOUS},
    {"Play", LV_SYMBOL_PLAY, KK_MEDIA, 0, CONSUMER_CONTROL_PLAY_PAUSE},
    {"Next", LV_SYMBOL_NEXT, KK_MEDIA, 0, CONSUMER_CONTROL_SCAN_NEXT},
    {"Mute", LV_SYMBOL_MUTE, KK_MEDIA, 0, CONSUMER_CONTROL_MUTE},
    {"Mic", LV_SYMBOL_AUDIO, KK_SHORTCUT, MOD_WIN | MOD_ALT, 'k'},
    {"Emoji", LV_SYMBOL_OK, KK_SHORTCUT, MOD_WIN, '.'},
    {"Tasks", LV_SYMBOL_LIST, KK_SHORTCUT, MOD_CTRL | MOD_SHIFT, KEY_ESC},
};

static KeyCfg keys[KEY_COUNT];
static const uint8_t KEYS_VERSION = 1;   // bump if KeyCfg changes, so old saved data is ignored

static const char *KNOB_NAMES[3] = {"Volume", "Scroll", "Zoom"};
static const char *KNOB_ICONS[3] = {LV_SYMBOL_VOLUME_MAX, LV_SYMBOL_DOWN, LV_SYMBOL_PLUS};

static void loadDefaults() {
    for (int i = 0; i < KEY_COUNT; i++) {
        KeyCfg &k = keys[i];
        memset(&k, 0, sizeof(k));
        k.kind = DEFAULTS[i].kind;
        k.mods = DEFAULTS[i].mods;
        k.code = DEFAULTS[i].code;
        k.icon = iconIndex(DEFAULTS[i].icon);
        strlcpy(k.label, DEFAULTS[i].label, sizeof(k.label));
    }
}

static void loadKeys() {
    loadDefaults();
    Preferences p;
    p.begin("keys", true);
    if (p.getUChar("version", 0) == KEYS_VERSION && p.getBytesLength("cfg") == sizeof(keys)) {
        p.getBytes("cfg", keys, sizeof(keys));
        for (KeyCfg &k : keys) {   // never trust stored text to be terminated
            k.label[sizeof(k.label) - 1] = 0;
            k.text[sizeof(k.text) - 1] = 0;
            if (k.kind >= KK_KIND_COUNT) k.kind = KK_NONE;
            if (k.icon >= ICON_COUNT && (k.icon < KEY_ICON_USER || k.icon >= KEY_ICON_USER + KEY_ICON_USER_MAX)) k.icon = 0;
        }
    }
    p.end();
}

void hidSaveKeys() {
    Preferences p;
    p.begin("keys", false);
    p.putUChar("version", KEYS_VERSION);
    p.putBytes("cfg", keys, sizeof(keys));
    p.end();
}

void hidResetKeys() {
    loadDefaults();
    hidSaveKeys();
}

void hidBegin() {
    keyboard.begin();
    media.begin();
    mouse.begin();
    loadKeys();
    hidIconsBegin();
}

bool hidReady() { return (bool)USB; }   // started, and the PC has set the device up

const KeyCfg &hidKeyConfig(int key) { return keys[constrain(key, 0, KEY_COUNT - 1)]; }
void hidSetKeyConfig(int key, const KeyCfg &cfg) {
    if (key < 0 || key >= KEY_COUNT) return;
    keys[key] = cfg;
    keys[key].label[sizeof(cfg.label) - 1] = 0;
    keys[key].text[sizeof(cfg.text) - 1] = 0;
    if (keys[key].kind >= KK_KIND_COUNT) keys[key].kind = KK_NONE;
    if (keys[key].icon >= ICON_COUNT && (keys[key].icon < KEY_ICON_USER || keys[key].icon >= KEY_ICON_USER + KEY_ICON_USER_MAX)) keys[key].icon = 0;
}

static KeyCfg overrideKeys[KEY_COUNT];
static bool overrideSet[KEY_COUNT];

void hidSetKeyOverride(int key, const KeyCfg &cfg) {
    if (key < 0 || key >= KEY_COUNT) return;
    overrideKeys[key] = cfg;
    if (cfg.icon >= ICON_COUNT && (cfg.icon < KEY_ICON_USER || cfg.icon >= KEY_ICON_USER + KEY_ICON_USER_MAX)) overrideKeys[key].icon = 0;
    overrideSet[key] = true;
}

void hidClearKeyOverrides() {
    for (int i = 0; i < KEY_COUNT; i++) overrideSet[i] = false;
}

int hidIconByName(const char *name) {
    for (int i = 0; i < ICON_COUNT; i++) if (!strcasecmp(ICONS[i].name, name)) return i;
    if ((name[0] == 'u' || name[0] == 'U') && isdigit((unsigned char)name[1])) {   // "u3": an uploaded icon
        int slot = atoi(name + 1);
        if (slot >= 0 && slot < KEY_ICON_USER_MAX) return KEY_ICON_USER + slot;
    }
    return -1;
}

// What a key does now: the app's key if one is set, else the saved one
static const KeyCfg &activeKey(int key) { return overrideSet[key] ? overrideKeys[key] : keys[key]; }

KeyAction hidKeyAction(int key) {
    const KeyCfg &k = activeKey(key);
    return {k.label, k.icon < ICON_COUNT ? ICONS[k.icon].symbol : "", iconImage(k.icon)};
}

int hidIconCount() { return ICON_COUNT; }
const char *hidIconName(int i) {
    if (i >= KEY_ICON_USER && i < KEY_ICON_USER + KEY_ICON_USER_MAX) {
        static char names[KEY_ICON_USER_MAX][5];
        snprintf(names[i - KEY_ICON_USER], 5, "u%d", i - KEY_ICON_USER);
        return names[i - KEY_ICON_USER];
    }
    return ICONS[constrain(i, 0, ICON_COUNT - 1)].name;
}

// ---- Image icons: the built-in ones, and those uploaded from the PC app (in flash) ----
static lv_image_dsc_t builtinDsc[ICON_COUNT];
static lv_image_dsc_t userDsc[KEY_ICON_USER_MAX];
static uint8_t *userPx[KEY_ICON_USER_MAX];
static char userNames[KEY_ICON_USER_MAX][24];
static bool fsReady = false;

static void a8(lv_image_dsc_t &d, const uint8_t *px) {
    memset(&d, 0, sizeof(d));
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_A8;
    d.header.w = KEY_ICON_SIZE;
    d.header.h = KEY_ICON_SIZE;
    d.header.stride = KEY_ICON_SIZE;
    d.data_size = KEY_ICON_PX;
    d.data = px;
}

const void *iconImage(int i) {
    if (i >= 0 && i < ICON_COUNT && ICONS[i].img) {
        if (!builtinDsc[i].data) a8(builtinDsc[i], ICONS[i].img);
        return &builtinDsc[i];
    }
    if (i >= KEY_ICON_USER && i < KEY_ICON_USER + KEY_ICON_USER_MAX && userPx[i - KEY_ICON_USER]) return &userDsc[i - KEY_ICON_USER];
    return nullptr;
}

static String iconPath(int slot) { return "/icons/" + String(slot) + ".a8"; }

void hidIconsBegin() {
    // The "spiffs" partition (3.4 MB) holds LittleFS; it's formatted the first time
    fsReady = LittleFS.begin(true, "/littlefs", 4, "spiffs");
    if (!fsReady) {
        Serial.println("icons: flash storage didn't mount");
        return;
    }
    if (!LittleFS.exists("/icons")) LittleFS.mkdir("/icons");
    int n = 0;
    for (int s = 0; s < KEY_ICON_USER_MAX; s++) {
        File f = LittleFS.open(iconPath(s), "r");
        if (!f) continue;
        uint8_t *px = (uint8_t *)ps_malloc(KEY_ICON_PX);
        if (px && f.read(px, KEY_ICON_PX) == KEY_ICON_PX) {
            userPx[s] = px;
            a8(userDsc[s], px);
            size_t len = f.readBytes(userNames[s], sizeof(userNames[s]) - 1);
            userNames[s][len] = 0;
            n++;
        } else if (px) {
            free(px);
        }
        f.close();
    }
    Serial.printf("icons: %d uploaded, %u KB free in flash storage\n", n, (unsigned)((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024));
}

bool hidIconPut(int slot, const uint8_t *px, const char *name) {
    if (!fsReady || slot < 0 || slot >= KEY_ICON_USER_MAX) return false;
    File f = LittleFS.open(iconPath(slot), "w");
    if (!f) return false;
    char nm[24] = {0};
    strlcpy(nm, name ? name : "", sizeof(nm));
    bool ok = f.write(px, KEY_ICON_PX) == KEY_ICON_PX && f.write((const uint8_t *)nm, strlen(nm)) == strlen(nm);
    f.close();
    if (!ok) return false;
    if (!userPx[slot]) userPx[slot] = (uint8_t *)ps_malloc(KEY_ICON_PX);
    if (!userPx[slot]) return false;
    memcpy(userPx[slot], px, KEY_ICON_PX);
    a8(userDsc[slot], userPx[slot]);
    strlcpy(userNames[slot], nm, sizeof(userNames[slot]));
    lv_image_cache_drop(&userDsc[slot]);   // the same descriptor, new pixels
    return true;
}

void hidIconDelete(int slot) {
    if (slot < 0 || slot >= KEY_ICON_USER_MAX) return;
    if (fsReady) LittleFS.remove(iconPath(slot));
    if (userPx[slot]) {
        lv_image_cache_drop(&userDsc[slot]);
        free(userPx[slot]);
        userPx[slot] = nullptr;
    }
    userNames[slot][0] = 0;
}

const char *hidIconUserName(int slot) {
    return (slot >= 0 && slot < KEY_ICON_USER_MAX && userPx[slot]) ? userNames[slot] : nullptr;
}
const char *hidIconSymbol(int i) { return ICONS[constrain(i, 0, ICON_COUNT - 1)].symbol; }
const char *hidKnobName(int k) { return KNOB_NAMES[k]; }
const char *hidKnobIcon(int k) { return KNOB_ICONS[k]; }

// The library's press() turns a modifier into "key 0" and sends nothing, so a modifier on its
// own (Ctrl held for zoom) never reached the PC. pressRaw() with the HID modifier code (0xE0+)
// sends it straight away, the way a real keyboard reports Ctrl going down before C.
static void pressModifier(uint8_t m) {
    if (m >= KEY_LEFT_CTRL && m <= 0x87) keyboard.pressRaw(0xE0 + (m - KEY_LEFT_CTRL));
}

static void pressMods(uint8_t bits) {
    if (bits & MOD_CTRL) pressModifier(KEY_LEFT_CTRL);
    if (bits & MOD_SHIFT) pressModifier(KEY_LEFT_SHIFT);
    if (bits & MOD_ALT) pressModifier(KEY_LEFT_ALT);
    if (bits & MOD_WIN) pressModifier(KEY_LEFT_GUI);
}

// Bluetooth is the backup: it sends only while USB isn't set up. A PC on USB that is also paired
// over Bluetooth would otherwise get every key twice (Paste pasting twice, volume moving 2 steps).
static bool viaBle() { return !hidReady(); }

static bool (*remoteActive)() = nullptr;
static void (*remoteSend)(const char *) = nullptr;
void hidSetRemote(bool (*active)(), void (*send)(const char *)) {
    remoteActive = active;
    remoteSend = send;
}
// USB isn't set up but the PC app is reachable over the internet: it presses the keys instead
static bool viaRemote() { return !hidReady() && remoteActive && remoteSend && remoteActive(); }

static void tapMedia(uint16_t code) {
    media.press(code);
    delay(8);
    media.release();
    if (viaBle()) bleMedia(code);
}

static void bleShortcut(uint8_t mods, uint16_t code) {
    if (!viaBle()) return;
    uint8_t usage = 0;
    if (code && !bleUsageFor(code, usage, mods)) return;
    bleTap(mods, usage);
}

void hidMediaKey(int which) {
    uint16_t code = which == 0 ? CONSUMER_CONTROL_SCAN_PREVIOUS : which == 2 ? CONSUMER_CONTROL_SCAN_NEXT : CONSUMER_CONTROL_PLAY_PAUSE;
    if (viaRemote()) {
        char line[48];
        snprintf(line, sizeof(line), "!rkey kind=2 mods=0 code=%u | \n", code);
        remoteSend(line);
        return;
    }
    tapMedia(code);
}

static void runCfg(const KeyCfg &k, int key);

void hidKey(int key) {
    if (key < 0 || key >= KEY_COUNT) return;
    runCfg(activeKey(key), key);
}

void hidRunConfig(const KeyCfg &k) { runCfg(k, -1); }

bool hidConnected() { return hidReady() || bleConnected() || viaRemote(); }

// Typed text: a backslash then n types Enter, then t Tab, and two backslashes type one
// (the text boxes are one line, so Enter can't be typed into them)
static const uint32_t TEXT_PAUSE_BEFORE_MS = 150, TEXT_PAUSE_AFTER_MS = 60;

static void expandText(const char *in, char *out, size_t n) {
    size_t o = 0;
    for (const char *p = in; *p && o + 1 < n; p++) {
        if (p[0] == '\\' && (p[1] == 'n' || p[1] == 't' || p[1] == '\\')) {
            out[o++] = p[1] == 'n' ? '\n' : p[1] == 't' ? '\t' : '\\';
            p++;
        } else {
            out[o++] = *p;
        }
    }
    out[o] = 0;
}

static void (*soundPlay)(int) = nullptr;
void hidSetSoundHandler(void (*play)(int sound)) { soundPlay = play; }

static void runCfg(const KeyCfg &k, int key) {
    if (k.kind == KK_SOUND) {   // the soundboard: the PC app plays it (over the cable or the internet)
        if (soundPlay) soundPlay(k.code);
        Serial.printf("hid: key %d -> sound %u\n", key + 1, k.code + 1);
        return;
    }
    if (viaRemote() && k.kind != KK_NONE) {
        char line[96];
        snprintf(line, sizeof(line), "!rkey kind=%u mods=%u code=%u | %s\n", k.kind, k.mods, k.code, k.kind == KK_TEXT ? k.text : "");
        remoteSend(line);
        Serial.printf("hid: key %d -> %s (through the PC app, over the internet)\n", key + 1, k.label[0] ? k.label : "(no label)");
        return;
    }
    switch (k.kind) {
        case KK_SHORTCUT:
            pressMods(k.mods);
            if (k.code) keyboard.press((uint8_t)k.code);
            delay(8);
            keyboard.releaseAll();
            bleShortcut(k.mods, k.code);   // MOD_* bits are the HID modifier bits
            break;
        case KK_MEDIA:
            tapMedia(k.code);
            break;
        case KK_TEXT: {
            // Enter and Tab go on their own, with a pause before (the app catches up with the
            // text typed so far) and a short one after (a form or a chat box has moved on)
            char t[sizeof(k.text)], run[sizeof(k.text)];
            expandText(k.text, t, sizeof(t));
            size_t r = 0;
            for (const char *p = t;; p++) {
                bool brk = *p == '\n' || *p == '\t';
                if (brk || !*p) {
                    run[r] = 0;
                    if (r) {
                        keyboard.print(run);
                        if (viaBle()) bleText(run);
                    }
                    r = 0;
                    if (!*p) break;
                    delay(TEXT_PAUSE_BEFORE_MS);
                    char one[2] = {*p, 0};
                    keyboard.print(one);
                    if (viaBle()) bleText(one);
                    delay(TEXT_PAUSE_AFTER_MS);
                } else {
                    run[r++] = *p;
                }
            }
            break;
        }
        default:
            break;
    }
    const char *to = hidReady() ? "" : bleConnected() ? " (Bluetooth)" : " (nothing connected)";
    if (key >= 0) Serial.printf("hid: key %d -> %s%s\n", key + 1, k.label[0] ? k.label : "(no label)", to);
    else Serial.printf("hid: scheduled -> %s%s\n", k.label[0] ? k.label : "(no label)", to);
}

KnobTurnFn hidKnobDefaultTurn(int k) { return k == 0 ? KT_VOLUME : k == 1 ? KT_SCROLL : KT_ZOOM; }
KnobPressFn hidKnobDefaultPress(int k) { return k == 0 ? KPF_MUTE : k == 1 ? KPF_MIDDLE : KPF_ZOOMRESET; }

void hidKnobTurn(int k, int delta) { hidKnobAction(hidKnobDefaultTurn(k), delta); }
void hidKnobPress(int k) {
    hidKnobPressAction(hidKnobDefaultPress(k));
    Serial.printf("hid: knob %d press\n", k + 1);
}

void hidKnobAction(KnobTurnFn fn, int delta) {
    if (delta == 0) return;
    if (viaRemote() && fn != KT_PC) {
        static const char *NAMES[] = {"volume", "scroll", "zoom", "tracks"};
        char line[48];
        snprintf(line, sizeof(line), "!rknob fn=%s d=%d\n", NAMES[fn], delta);
        remoteSend(line);
        return;
    }
    switch (fn) {
        case KT_TRACKS:   // one track per click: clockwise is next
            for (int i = 0; i < abs(delta); i++) tapMedia(delta > 0 ? CONSUMER_CONTROL_SCAN_NEXT : CONSUMER_CONTROL_SCAN_PREVIOUS);
            break;
        case KT_PC:
            break;
        case KT_VOLUME:   // PC volume, one step per click
            for (int i = 0; i < abs(delta); i++) tapMedia(delta > 0 ? CONSUMER_CONTROL_VOLUME_INCREMENT : CONSUMER_CONTROL_VOLUME_DECREMENT);
            break;
        case KT_SCROLL:   // scroll whatever is under the mouse; clockwise scrolls down
            mouse.move(0, 0, (int8_t)constrain(-delta, -127, 127));
            if (viaBle()) bleWheel((int8_t)constrain(-delta, -127, 127));
            break;
        case KT_ZOOM:   // zoom: Ctrl + wheel
            pressModifier(KEY_LEFT_CTRL);
            delay(4);
            mouse.move(0, 0, (int8_t)constrain(delta, -127, 127));
            delay(4);
            keyboard.releaseAll();
            if (viaBle()) {
                bleHold(MOD_CTRL);
                delay(8);
                bleWheel((int8_t)constrain(delta, -127, 127));
                delay(8);
                bleRelease();
            }
            break;
    }
}

void hidKnobPressAction(KnobPressFn fn) {
    if (viaRemote() && fn != KPF_NONE && fn != KPF_PC) {
        static const char *NAMES[] = {"mute", "middle", "zoomreset", "play"};
        char line[48];
        snprintf(line, sizeof(line), "!rknobpress fn=%s\n", NAMES[fn]);
        remoteSend(line);
        return;
    }
    switch (fn) {
        case KPF_MUTE: tapMedia(CONSUMER_CONTROL_MUTE); break;
        case KPF_PLAY: tapMedia(CONSUMER_CONTROL_PLAY_PAUSE); break;
        case KPF_NONE:
        case KPF_PC: break;
        case KPF_MIDDLE:
            mouse.click(MOUSE_MIDDLE);
            if (viaBle()) bleClick(4);
            break;
        case KPF_ZOOMRESET: {   // reset zoom: Ctrl+0
            pressModifier(KEY_LEFT_CTRL);
            keyboard.press('0');
            delay(8);
            keyboard.releaseAll();
            bleShortcut(MOD_CTRL, '0');
            break;
        }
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
    delay(30);
    keyboard.releaseAll();
    Serial.println("hid: test Ctrl sent");
}
