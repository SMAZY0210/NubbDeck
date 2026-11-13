// From anywhere: the deck reaches the PC app over the internet when it isn't plugged in, through
// an MQTT relay (HiveMQ Cloud, say). The lines are the same '@' / '!' lines as over USB.
//
// The relay details and a 256-bit key come from the PC app over USB ('@remote ...'); nothing is
// typed on the deck. Every message is AES-256-GCM encrypted with that key and carries the
// sender's clock (ms), so the relay can't read, forge or replay anything. See
// companion/streamdeck_companion/remote.py for the other end (same format).
#pragma once
#include <Arduino.h>

enum RemoteState : uint8_t {
    RS_OFF,          // not set up, or turned off
    RS_WAITING,      // set up, but not needed (USB is in) or no Wi-Fi / clock yet
    RS_CONNECTING,   // connecting to the relay
    RS_RELAY_UP,     // relay connected, the PC app not heard from yet (or not lately)
    RS_CONNECTED,    // the PC app is answering through the relay
    RS_ERROR,        // the relay refused (address, username or password)
};

void remoteBegin();                       // loads the saved details
// '@remote ...' from the PC app over USB: "on=1 port= id= key= host=<b64> user=<b64> pass=<b64>" or "on=0"
void remoteConfigure(const char *fields);
// Call from the loop. wanted: the PC isn't on USB and Wi-Fi is up (the relay is used only then)
void remoteLoop(bool wanted);
bool remoteSend(const char *line);        // an '!' line to the PC app; false when not connected
bool remotePoll(char *out, size_t n);     // the next '@' line from the PC app, if any
void remoteHeardPc();                     // a line came from the PC app through the relay
RemoteState remoteState();
bool remoteConfigured();
const char *remoteHost();
uint32_t remotePcAgoS();                  // seconds since the PC app was last heard (UINT32_MAX: never)
void remoteSetRtt(int ms);                // round trip, measured by the PC app
int remoteRtt();                          // -1: unknown
