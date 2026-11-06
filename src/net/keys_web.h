// The key editor: a web page on the home network, open only while Settings > Keys is on screen.
//
// Phone: http://streamdeck.local (or the deck's IP address). Changes are saved on the deck.
#pragma once
#include <Arduino.h>

bool keysWebStart();        // false if Wi-Fi isn't connected
void keysWebStop();
void keysWebLoop();         // call from loop()
bool keysWebActive();
uint32_t keysWebChanges();  // goes up each time a key is saved or the layout is reset
String keysWebUrl();        // http://<ip>/
void keysWebSignOut();      // ends the current phone session (after the password is cleared)
