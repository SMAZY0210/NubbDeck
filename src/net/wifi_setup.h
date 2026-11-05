// Wi-Fi: joins the saved network, and runs the phone setup page when asked.
//
// Setup: the deck starts an open network called WIFI_SETUP_AP. A phone that joins it is sent
// to a page (http://192.168.4.1) listing nearby networks. The password is only saved on the
// deck once it has connected with it.
#pragma once
#include <Arduino.h>

enum PortalState { PORTAL_OFF, PORTAL_WAITING, PORTAL_CONNECTING, PORTAL_FAILED, PORTAL_DONE };

#define WIFI_SETUP_AP "Streamdeck-Setup"

void wifiBegin();
void wifiLoop();                 // call from loop()
bool wifiConnected();
bool wifiHasSaved();
String wifiSsid();               // saved network name ("" if none)
void wifiStartPortal();
void wifiStopPortal();
PortalState wifiPortalState();
String wifiPortalTarget();       // network the phone asked for, while connecting or after a failure
