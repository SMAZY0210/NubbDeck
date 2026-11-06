// Bluetooth LE keyboard, media keys and mouse wheel ("StreamdeckV2").
//
// Paired devices reconnect by themselves. New devices are only accepted during a pairing
// window (Settings > Pair Bluetooth); outside it, a device that pairs anyway is forgotten and
// disconnected. Keys are sent only once the link is encrypted.
#pragma once
#include <stdint.h>

void bleBegin(bool enabled);
void bleLoop();                       // call from loop()
void bleSetEnabled(bool on);
bool bleEnabled();
bool bleConnected();                  // connected and encrypted, so keys go out
void bleStartPairing(uint32_t ms);
void bleStopPairing();
bool blePairing();
uint32_t blePairingLeftMs();
bool blePairedThisWindow();           // a new device paired since bleStartPairing()
int bleBondCount();
void bleForgetAll();
void bleSetBattery(uint8_t percent);

// mods are HID modifier bits: 1 Ctrl, 2 Shift, 4 Alt, 8 Win (the same as MOD_* in usb_hid.h)
void bleTap(uint8_t mods, uint8_t usage);
void bleHold(uint8_t mods);           // modifiers down with no key (Ctrl for zoom)
void bleRelease();
void bleText(const char *text);
void bleMedia(uint16_t usage);
void bleWheel(int8_t wheel);
void bleClick(uint8_t buttons);       // 1 left, 2 right, 4 middle

// An Arduino key code (ASCII or KEY_*) as a HID usage; adds Shift to mods when needed
bool bleUsageFor(uint16_t code, uint8_t &usage, uint8_t &mods);
