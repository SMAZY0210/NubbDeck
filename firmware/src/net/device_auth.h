// The deck password, which protects the Keys page on the home network.
//
// Created on the phone during Wi-Fi setup (or on the first visit to the Keys page if the
// deck was set up before passwords existed). Stored only as a salted PBKDF2-SHA256 hash.
// Pressing Knob 4 twice on the deck's Keys screen clears it, so physical access resets it.
#pragma once
#include <Arduino.h>

static const size_t PASSWORD_MIN = 6, PASSWORD_MAX = 64;

bool authHasPassword();
bool authSetPassword(const String &pw);   // false if it's too short or too long
bool authCheckPassword(const String &pw);
void authClearPassword();
const char *authPasswordProblem(const String &pw, const String &confirm);   // nullptr if fine
