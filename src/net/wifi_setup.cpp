#include "wifi_setup.h"
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include "device_auth.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static const uint32_t CONNECT_TIMEOUT_MS = 20000;

static String savedSsid, savedPass;
static String pendingSsid, pendingPass;
static String pendingDeckPass;   // saved with the Wi-Fi details once the deck has connected
static PortalState state = PORTAL_OFF;
static uint32_t connectStart = 0;

static DNSServer dns;
static WebServer server(80);
static bool serverReady = false;

static void loadCredentials() {
    Preferences p;
    p.begin("wifi", false);
    savedSsid = p.getString("ssid", "");
    savedPass = p.getString("pass", "");
    p.end();
}

static void saveCredentials(const String &ssid, const String &pass) {
    Preferences p;
    p.begin("wifi", false);
    p.putString("ssid", ssid);
    p.putString("pass", pass);
    p.end();
    savedSsid = ssid;
    savedPass = pass;
}

static String esc(const String &s) {
    String o;
    o.reserve(s.length() + 8);
    for (char c : s) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            case '\'': o += "&#39;"; break;
            default: o += c;
        }
    }
    return o;
}

static const char PAGE_HEAD[] PROGMEM = R"(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>StreamdeckV2 Wi-Fi</title>
<style>
body{margin:0;font-family:system-ui,sans-serif;background:#0E1116;color:#E8EAEE}
main{max-width:420px;margin:0 auto;padding:28px 20px;display:flex;flex-direction:column;gap:16px}
h1{font-size:26px;margin:0}p{margin:0;color:#9AA4B1;line-height:1.45}
.k{color:#2E9BE8;font-size:14px}
label.n{display:flex;align-items:center;gap:12px;padding:14px 16px;border-radius:10px;background:#1A1F27;border:2px solid transparent}
label.n:has(input:checked){border-color:#2E9BE8}
.s{margin-left:auto;color:#9AA4B1;font-size:13px}
input[type=text],input[type=password]{width:100%;box-sizing:border-box;height:48px;padding:0 14px;border-radius:10px;border:2px solid #2A313B;background:#0E1116;color:#E8EAEE;font-size:16px}
button{height:52px;border:0;border-radius:10px;background:#2E9BE8;color:#0E1116;font-size:18px}
.f{display:flex;flex-direction:column;gap:6px}.f label{font-size:14px;color:#9AA4B1}
</style></head><body><main><div class="k">StreamdeckV2</div>)";

static void handleRoot() {
    int n = WiFi.scanNetworks();
    String page = FPSTR(PAGE_HEAD);
    page += "<h1>Connect to Wi-Fi</h1><p>The deck uses Wi-Fi for the weather and the clock. It needs a 2.4 GHz network.</p>";
    page += "<form method=\"post\" action=\"/save\"><div class=\"f\" style=\"gap:8px\">";
    // Strongest first, one entry per network name
    String seen = "\n";
    bool first = true;
    for (int pass = 0; pass < n; pass++) {
        int best = -1;
        for (int i = 0; i < n; i++) {
            String s = WiFi.SSID(i);
            if (s.isEmpty() || seen.indexOf("\n" + s + "\n") >= 0) continue;
            if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
        }
        if (best < 0) break;
        String s = WiFi.SSID(best);
        seen += s + "\n";
        int rssi = WiFi.RSSI(best);
        const char *bars = rssi > -60 ? "Strong" : rssi > -75 ? "Good" : "Weak";
        page += "<label class=\"n\"><input type=\"radio\" name=\"net\" value=\"" + esc(s) + "\"" + (first ? " checked" : "") + ">" +
                esc(s) + "<span class=\"s\">" + bars + (WiFi.encryptionType(best) == WIFI_AUTH_OPEN ? ", open" : "") + "</span></label>";
        first = false;
    }
    WiFi.scanDelete();
    if (first) page += "<p>No networks found. Type the name below.</p>";
    page += "</div><div class=\"f\"><label for=\"other\">Or type a network name</label><input id=\"other\" name=\"other\" type=\"text\" autocomplete=\"off\"></div>";
    page += "<div class=\"f\"><label for=\"pass\">Wi-Fi password</label><input id=\"pass\" name=\"pass\" type=\"password\"></div>";
    // The deck password protects the Keys page. Required the first time, optional after that.
    bool has = authHasPassword();
    page += has ? "<h1 style=\"font-size:20px;margin-top:8px\">Change the deck password</h1><p>Leave these empty to keep your current one.</p>"
                : "<h1 style=\"font-size:20px;margin-top:8px\">Create a deck password</h1><p>You'll need it to change what the keys do. At least 6 characters.</p>";
    const char *req = has ? "" : " required minlength=\"6\"";
    page += String("<div class=\"f\"><label for=\"dpass\">Deck password</label><input id=\"dpass\" name=\"dpass\" type=\"password\" autocomplete=\"new-password\" maxlength=\"64\"") + req + "></div>";
    page += String("<div class=\"f\"><label for=\"dpass2\">Type it again</label><input id=\"dpass2\" name=\"dpass2\" type=\"password\" autocomplete=\"new-password\" maxlength=\"64\"") + req + "></div>";
    page += "<button type=\"submit\">Save and connect</button>";
    page += "<p>The setup network closes once the deck connects.</p></form></main></body></html>";
    server.send(200, "text/html", page);
}

static void handleSave() {
    String ssid = server.arg("other");
    ssid.trim();
    if (ssid.isEmpty()) ssid = server.arg("net");
    if (ssid.isEmpty()) {
        server.sendHeader("Location", "/");
        server.send(303);
        return;
    }
    // Check the deck password before touching the radio, so a typo is caught straight away
    String dpass = server.arg("dpass"), dpass2 = server.arg("dpass2");
    if (!authHasPassword() || dpass.length() || dpass2.length()) {
        const char *problem = authPasswordProblem(dpass, dpass2);
        if (problem) {
            String page = FPSTR(PAGE_HEAD);
            page += String("<h1>Check the deck password</h1><p>") + problem + "</p><p><a href=\"/\" style=\"color:#2E9BE8\">Go back and try again</a></p></main></body></html>";
            server.send(400, "text/html", page);
            return;
        }
    }
    pendingDeckPass = dpass;
    pendingSsid = ssid;
    pendingPass = server.arg("pass");
    String page = FPSTR(PAGE_HEAD);
    page += "<h1>Connecting to " + esc(ssid) + "</h1><p>Watch the deck's screen. If the password is wrong, it will say so, and this page will be here to try again.</p></main></body></html>";
    server.send(200, "text/html", page);
    delay(200);   // let the reply go out before the radio changes
    WiFi.disconnect(false);
    WiFi.begin(pendingSsid.c_str(), pendingPass.c_str());
    state = PORTAL_CONNECTING;
    connectStart = millis();
    Serial.printf("wifi: trying %s\n", pendingSsid.c_str());
}

// Phones probe these to detect a sign-in page; send them all to the setup page
static void handleRedirect() {
    server.sendHeader("Location", "http://192.168.4.1/");
    server.send(302);
}

void wifiBegin() {
    WiFi.persistent(false);   // our own NVS copy, written only after a successful connect
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("streamdeck");
    WiFi.setAutoReconnect(true);
    loadCredentials();
    if (!savedSsid.isEmpty()) {
        WiFi.begin(savedSsid.c_str(), savedPass.c_str());
        Serial.printf("wifi: joining %s\n", savedSsid.c_str());
    } else {
        Serial.println("wifi: no network saved");
    }
}

bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }
bool wifiHasSaved() { return !savedSsid.isEmpty(); }
String wifiSsid() { return savedSsid; }
PortalState wifiPortalState() { return state; }
String wifiPortalTarget() { return pendingSsid; }

void wifiStartPortal() {
    if (state != PORTAL_OFF) return;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(WIFI_SETUP_AP);
    delay(100);
    dns.start(53, "*", WiFi.softAPIP());
    if (!serverReady) {
        server.on("/", HTTP_GET, handleRoot);
        server.on("/save", HTTP_POST, handleSave);
        server.onNotFound(handleRedirect);
        serverReady = true;
    }
    server.begin();
    state = PORTAL_WAITING;
    pendingSsid = "";
    Serial.printf("wifi: setup network %s up at %s\n", WIFI_SETUP_AP, WiFi.softAPIP().toString().c_str());
}

void wifiStopPortal() {
    if (state == PORTAL_OFF) return;
    server.stop();
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    state = PORTAL_OFF;
    // Back to the saved network if the phone didn't give a working one
    if (!wifiConnected() && !savedSsid.isEmpty()) WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    Serial.println("wifi: setup network closed");
}

void wifiLoop() {
    if (state == PORTAL_OFF) return;
    dns.processNextRequest();
    server.handleClient();
    if (state == PORTAL_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            saveCredentials(pendingSsid, pendingPass);
            if (pendingDeckPass.length()) authSetPassword(pendingDeckPass);
            pendingDeckPass = "";
            state = PORTAL_DONE;
            Serial.printf("wifi: connected to %s, saved\n", pendingSsid.c_str());
        } else if (millis() - connectStart > CONNECT_TIMEOUT_MS) {
            WiFi.disconnect(false);
            state = PORTAL_FAILED;
            Serial.printf("wifi: could not join %s\n", pendingSsid.c_str());
        }
    }
}
