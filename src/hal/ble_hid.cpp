#include "ble_hid.h"
#include "mem_marks.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

static const char *DEVICE_NAME = "StreamdeckV2";
static const uint32_t AUTH_TIMEOUT_MS = 10000;   // drop a link that never encrypts

// One report each: keyboard (ID 1), media keys (ID 2), mouse wheel and buttons (ID 3)
static const uint8_t REPORT_MAP[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,                          // keyboard
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,  // modifiers
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,                                      // reserved byte
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02,  // LEDs (output)
    0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x73, 0x05, 0x07, 0x19, 0x00, 0x29, 0x73, 0x81, 0x00,  // 6 keys, up to F24
    0xC0,
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x02,                          // consumer control
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
    0xC0,
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x03, 0x09, 0x01, 0xA1, 0x00,  // mouse
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x05, 0x81, 0x03,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
    0xC0, 0xC0,
};

static bool started = false, enabled = false;
static NimBLEServer *server;
static NimBLEHIDDevice *hid;
static NimBLECharacteristic *kbIn, *mediaIn, *mouseIn;
static volatile bool linkUp = false, secure = false;
static volatile uint16_t connHandle = 0xFFFF;
static volatile uint32_t connectedAt = 0;
static volatile bool pairing = false, pairedNew = false;
static volatile uint32_t pairingUntil = 0;
static volatile int knownBonds = 0;
static uint8_t heldMods = 0;

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *s, ble_gap_conn_desc *desc) override {
        linkUp = true;
        secure = false;
        connHandle = desc->conn_handle;
        connectedAt = millis();
        Serial.println("ble: device connected, waiting for encryption");
    }

    void onDisconnect(NimBLEServer *s) override {
        memMark("Bluetooth dropped");
        linkUp = false;
        secure = false;
        connHandle = 0xFFFF;
        Serial.println("ble: disconnected");
    }

    void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
        memMark("Bluetooth connected");
        if (!desc->sec_state.encrypted) {
            Serial.println("ble: encryption failed, disconnecting");
            server->disconnect(desc->conn_handle);
            return;
        }
        int bonds = NimBLEDevice::getNumBonds();
        if (bonds > knownBonds && !pairing) {
            // A new device paired outside the pairing window: forget it and drop it
            NimBLEDevice::deleteBond(NimBLEAddress(desc->peer_id_addr));
            Serial.println("ble: rejected a new device (not in pairing mode)");
            server->disconnect(desc->conn_handle);
            return;
        }
        if (bonds > knownBonds) {
            pairedNew = true;
            pairing = false;   // one device per pairing window
            Serial.println("ble: new device paired");
        }
        knownBonds = NimBLEDevice::getNumBonds();
        secure = true;
        Serial.println("ble: connected and encrypted");
    }
};

static void startStack() {
    if (started) return;
    NimBLEDevice::init(DEVICE_NAME);
    NimBLEDevice::setSecurityAuth(true, false, true);   // bond, no PIN, LE Secure Connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());
    server->advertiseOnDisconnect(true);
    hid = new NimBLEHIDDevice(server);
    kbIn = hid->inputReport(1);
    hid->outputReport(1);   // LEDs, ignored
    mediaIn = hid->inputReport(2);
    mouseIn = hid->inputReport(3);
    hid->manufacturer()->setValue("StreamdeckV2");
    hid->pnp(0x02, 0x303A, 0x4002, 0x0100);
    hid->hidInfo(0x00, 0x01);
    hid->reportMap((uint8_t *)REPORT_MAP, sizeof(REPORT_MAP));
    hid->setBatteryLevel(100);
    hid->startServices();
    NimBLEAdvertising *adv = server->getAdvertising();
    adv->setAppearance(HID_KEYBOARD);
    adv->addServiceUUID(hid->hidService()->getUUID());
    adv->setScanResponse(true);
    adv->setName(DEVICE_NAME);
    knownBonds = NimBLEDevice::getNumBonds();
    started = true;
    Serial.printf("ble: ready as %s, %d paired device(s)\n", DEVICE_NAME, knownBonds);
}

void bleSetEnabled(bool on) {
    enabled = on;
    if (on) {
        startStack();
        NimBLEDevice::startAdvertising();
        server->advertiseOnDisconnect(true);
    } else if (started) {
        server->advertiseOnDisconnect(false);
        NimBLEDevice::stopAdvertising();
        if (connHandle != 0xFFFF) server->disconnect(connHandle);
        pairing = false;
    }
    Serial.printf("ble: %s\n", on ? "on" : "off");
}

void bleBegin(bool on) {
    if (on) bleSetEnabled(true);
}

void bleLoop() {
    if (!started) return;
    uint32_t now = millis();
    if (pairing && (int32_t)(now - pairingUntil) >= 0) {
        pairing = false;
        Serial.println("ble: pairing window closed");
    }
    // A link that never encrypts would block the deck's single connection, so drop it
    if (linkUp && !secure && now - connectedAt > AUTH_TIMEOUT_MS && connHandle != 0xFFFF) {
        Serial.println("ble: device never encrypted, disconnecting");
        server->disconnect(connHandle);
        connectedAt = now;
    }
}

bool bleEnabled() { return enabled; }
bool bleConnected() { return started && linkUp && secure; }

void bleStartPairing(uint32_t ms) {
    if (!enabled) bleSetEnabled(true);
    knownBonds = NimBLEDevice::getNumBonds();
    pairing = true;
    pairedNew = false;
    pairingUntil = millis() + ms;
    NimBLEDevice::startAdvertising();
    Serial.println("ble: pairing window open");
}

void bleStopPairing() { pairing = false; }
bool blePairing() { return pairing; }
uint32_t blePairingLeftMs() {
    if (!pairing) return 0;
    int32_t left = (int32_t)(pairingUntil - millis());
    return left > 0 ? (uint32_t)left : 0;
}
bool blePairedThisWindow() { return pairedNew; }
int bleBondCount() { return started ? NimBLEDevice::getNumBonds() : 0; }

void bleForgetAll() {
    if (!started) startStack();
    if (connHandle != 0xFFFF) server->disconnect(connHandle);
    NimBLEDevice::deleteAllBonds();
    knownBonds = 0;
    Serial.println("ble: forgot all paired devices");
}

void bleSetBattery(uint8_t percent) {
    if (started) hid->setBatteryLevel(percent);
}

static void sendKeys(uint8_t mods, uint8_t usage) {
    uint8_t r[8] = {mods, 0, usage, 0, 0, 0, 0, 0};
    kbIn->setValue(r, sizeof(r));
    kbIn->notify();
}

void bleTap(uint8_t mods, uint8_t usage) {
    if (!bleConnected()) return;
    if (mods) {   // modifiers first, the way a real keyboard reports them
        sendKeys(mods, 0);
        delay(8);
    }
    sendKeys(mods, usage);
    delay(12);
    sendKeys(heldMods, 0);
}

void bleHold(uint8_t mods) {
    if (!bleConnected()) return;
    heldMods = mods;
    sendKeys(mods, 0);
}

void bleRelease() {
    heldMods = 0;
    if (bleConnected()) sendKeys(0, 0);
}

void bleMedia(uint16_t usage) {
    if (!bleConnected()) return;
    uint8_t r[2] = {(uint8_t)(usage & 0xFF), (uint8_t)(usage >> 8)};
    mediaIn->setValue(r, sizeof(r));
    mediaIn->notify();
    delay(12);
    uint8_t z[2] = {0, 0};
    mediaIn->setValue(z, sizeof(z));
    mediaIn->notify();
}

static void sendMouse(uint8_t buttons, int8_t wheel) {
    uint8_t r[4] = {buttons, 0, 0, (uint8_t)wheel};
    mouseIn->setValue(r, sizeof(r));
    mouseIn->notify();
}

void bleWheel(int8_t wheel) {
    if (!bleConnected()) return;
    sendMouse(0, wheel);
}

void bleClick(uint8_t buttons) {
    if (!bleConnected()) return;
    sendMouse(buttons, 0);
    delay(12);
    sendMouse(0, 0);
}

// US layout: ASCII to HID usage, with Shift where the character needs it
static bool asciiUsage(char c, uint8_t &usage, bool &shift) {
    shift = false;
    if (c >= 'a' && c <= 'z') { usage = 0x04 + (c - 'a'); return true; }
    if (c >= 'A' && c <= 'Z') { usage = 0x04 + (c - 'A'); shift = true; return true; }
    if (c >= '1' && c <= '9') { usage = 0x1E + (c - '1'); return true; }
    if (c == '0') { usage = 0x27; return true; }
    static const char *SHIFTED_DIGITS = "!@#$%^&*()";   // Shift + 1..0
    const char *d = strchr(SHIFTED_DIGITS, c);
    if (c && d) { usage = 0x1E + (d - SHIFTED_DIGITS); shift = true; return true; }
    static const struct { char plain, shifted; uint8_t usage; } SYMBOLS[] = {
        {'-', '_', 0x2D}, {'=', '+', 0x2E}, {'[', '{', 0x2F}, {']', '}', 0x30}, {'\\', '|', 0x31},
        {';', ':', 0x33}, {'\'', '"', 0x34}, {'`', '~', 0x35}, {',', '<', 0x36}, {'.', '>', 0x37}, {'/', '?', 0x38},
    };
    for (auto &s : SYMBOLS) {
        if (c == s.plain) { usage = s.usage; return true; }
        if (c == s.shifted) { usage = s.usage; shift = true; return true; }
    }
    switch (c) {
        case ' ': usage = 0x2C; return true;
        case '\n': usage = 0x28; return true;
        case '\t': usage = 0x2B; return true;
        case '\b': usage = 0x2A; return true;
    }
    return false;
}

bool bleUsageFor(uint16_t code, uint8_t &usage, uint8_t &mods) {
    if (code >= 0x88) {   // KEY_* codes: the HID usage plus 0x88, as in the Arduino keyboard library
        usage = code - 0x88;
        return true;
    }
    bool shift;
    if (!asciiUsage((char)code, usage, shift)) return false;
    if (shift) mods |= 0x02;
    return true;
}

void bleText(const char *text) {
    if (!bleConnected()) return;
    for (const char *p = text; *p; p++) {
        uint8_t usage, mods = 0;
        if (bleUsageFor((uint8_t)*p, usage, mods)) bleTap(mods, usage);
    }
}
