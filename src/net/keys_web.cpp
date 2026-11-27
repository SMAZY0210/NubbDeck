#include "calendar.h"
#include "keys_web.h"
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include "../hal/usb_hid.h"
#include "device_auth.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static WebServer server(80);
static bool routesAdded = false, active = false, mdnsUp = false;
static volatile uint32_t changes = 0;

// Sign-in: one session token at a time, kept only in RAM and wiped when the editor closes
static String sessionToken;
static int failedTries = 0;
static uint32_t lockedUntil = 0;
static const int MAX_TRIES = 5;
static const uint32_t LOCKOUT_MS = 60000;

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>StreamdeckV2 keys</title>
<style>
:root{--bg:#0E1116;--surface:#1A1F27;--line:#2A313B;--ink:#E8EAEE;--muted:#9AA4B1;--accent:#2E9BE8;--ok:#3CCB7F;--bad:#E5575B}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,sans-serif;background:var(--bg);color:var(--ink)}
main{max-width:560px;margin:0 auto;padding:20px 16px 40px;display:flex;flex-direction:column;gap:16px}
h1{font-size:24px;margin:0}p{margin:0;color:var(--muted);line-height:1.45}.k{color:var(--accent);font-size:14px}
.grid{display:grid;grid-template-columns:repeat(7,minmax(0,1fr));gap:6px}
.grid button{height:58px;border-radius:8px;border:2px solid transparent;background:var(--surface);color:var(--ink);font-size:11px;padding:2px;overflow:hidden;text-overflow:ellipsis;cursor:pointer}
.grid button b{display:block;font-size:11px;color:var(--muted);font-weight:500}
.grid button[aria-pressed=true]{border-color:var(--accent)}
.card{background:var(--surface);border-radius:12px;padding:16px;display:flex;flex-direction:column;gap:12px}
label{font-size:14px;color:var(--muted);display:flex;flex-direction:column;gap:6px}
select,input[type=text],input[type=url]{height:44px;border-radius:8px;border:2px solid var(--line);background:var(--bg);color:var(--ink);font-size:16px;padding:0 10px}
.mods{display:flex;gap:8px;flex-wrap:wrap}.mods label{flex-direction:row;align-items:center;gap:6px;color:var(--ink);background:var(--bg);border:2px solid var(--line);border-radius:8px;padding:8px 12px}
.row{display:flex;gap:8px;flex-wrap:wrap}.row button{flex:1;min-width:120px;height:46px;border:0;border-radius:8px;font-size:16px;cursor:pointer}
.save{background:var(--accent);color:var(--bg)}.test{background:var(--line);color:var(--ink)}.reset{background:transparent;color:var(--bad);border:2px solid var(--bad)!important}
#msg{min-height:20px;font-size:14px}[hidden]{display:none!important}
button:focus-visible,select:focus-visible,input:focus-visible{outline:3px solid var(--accent);outline-offset:2px}
</style></head><body><main>
<div class="k">StreamdeckV2</div><h1>Keys</h1>
<p>Pick a key, choose what it does, then save. Top row is keys 1 to 7, bottom row 8 to 14, as on the deck.</p>
<section class="card" id="auth" hidden><strong id="authTitle">Sign in</strong><p id="authHelp"></p>
<form id="authForm" style="display:flex;flex-direction:column;gap:12px">
<label for="pw">Deck password<input type="password" id="pw" autocomplete="current-password" maxlength="64" style="height:44px;border-radius:8px;border:2px solid var(--line);background:var(--bg);color:var(--ink);font-size:16px;padding:0 10px"></label>
<label for="pw2" id="pw2Box" hidden>Type it again<input type="password" id="pw2" autocomplete="new-password" maxlength="64" style="height:44px;border-radius:8px;border:2px solid var(--line);background:var(--bg);color:var(--ink);font-size:16px;padding:0 10px"></label>
<div class="row"><button type="submit" class="save" id="authBtn">Sign in</button></div><div id="authMsg" style="font-size:14px;min-height:20px"></div></form></section>
<div id="editor" hidden style="display:flex;flex-direction:column;gap:16px">
<div class="grid" id="grid" role="group" aria-label="Keys"></div>
<section class="card" aria-live="polite">
<strong id="title">Key 1</strong>
<label for="kind">Action<select id="kind">
<option value="preset">Ready-made action</option><option value="1">Keyboard shortcut</option>
<option value="2">Media key</option><option value="3">Type text</option><option value="4">Play a sound</option><option value="0">Nothing</option></select></label>
<label for="preset" id="presetBox">Ready-made action<select id="preset"></select></label>
<div id="shortcutBox" hidden><div class="mods" role="group" aria-label="Hold these">
<label><input type="checkbox" id="mCtrl">Ctrl</label><label><input type="checkbox" id="mShift">Shift</label>
<label><input type="checkbox" id="mAlt">Alt</label><label><input type="checkbox" id="mWin">Win</label></div>
<label for="key">Then press<select id="key"></select></label></div>
<label for="media" id="mediaBox" hidden>Media key<select id="media"></select></label>
<label for="sound" id="soundBox" hidden>Sound (played on the PC, needs the PC app)<select id="sound"></select></label>
<label for="text" id="textBox" hidden>Text to type (letters, numbers and symbols, up to 40)<input type="text" id="text" maxlength="40" autocomplete="off"></label>
<label for="label">Label on the deck (up to 10 characters)<input type="text" id="label" maxlength="10" autocomplete="off"></label>
<label for="icon">Icon<select id="icon"></select></label>
<div class="row"><button type="button" class="save" id="save">Save key</button><button type="button" class="test" id="test">Try it on the PC</button></div>
<div id="msg"></div>
</section>
<div class="row"><button type="button" class="reset" id="reset">Reset all keys to the original layout</button></div>
<section class="card" id="cal" aria-live="polite"><strong>Calendar</strong>
<p id="calNow">Checking...</p>
<label for="calUrl">Private iCal link (.ics)<input type="url" id="calUrl" placeholder="https://calendar.google.com/calendar/ical/.../basic.ics" autocomplete="off" inputmode="url"></label>
<div class="row"><button type="button" class="save" id="calSave">Save link</button><button type="button" class="test" id="calRemove" hidden>Remove link</button></div>
<div id="calMsg" style="font-size:14px;min-height:20px"></div>
<p style="font-size:14px">Google: Settings, your calendar, Integrate calendar, Secret address in iCal format.<br>Outlook: Settings, Calendar, Shared calendars, Publish a calendar, ICS link.<br>Keep this link private: anyone who has it can read the calendar.</p>
</section>
</div>
<p>This page only works while Settings, Keys or Settings, Calendar is open on the deck.</p>
</main><script>
const W={Ctrl:1,Shift:2,Alt:4,Win:8};
const KEYS=[];for(const c of "abcdefghijklmnopqrstuvwxyz0123456789")KEYS.push([c.toUpperCase(),c.charCodeAt(0)]);
for(let i=1;i<=12;i++)KEYS.push(["F"+i,0xC1+i]);for(let i=13;i<=24;i++)KEYS.push(["F"+i,0xF0+i-13]);
KEYS.push(["Enter",0xB0],["Esc",0xB1],["Backspace",0xB2],["Tab",0xB3],["Space",32],["Up",0xDA],["Down",0xD9],["Left",0xD8],["Right",0xD7],
["Home",0xD2],["End",0xD5],["Page up",0xD3],["Page down",0xD6],["Insert",0xD1],["Delete",0xD4],["Print screen",0xCE]);
for(const c of "-=[];',./`\\")KEYS.push([c,c.charCodeAt(0)]);
const MEDIA=[["Play / pause",0xCD],["Next track",0xB5],["Previous track",0xB6],["Stop",0xB7],["Mute",0xE2],["Volume up",0xE9],["Volume down",0xEA]];
const P=[ // name, label, icon, kind, mods, code
["Copy","Copy","Copy",1,1,99],["Paste","Paste","Paste",1,1,118],["Cut","Cut","Cut",1,1,120],["Undo","Undo","Undo",1,1,122],
["Redo","Redo","Redo",1,1,121],["Select all","All","Tick",1,1,97],["Save","Save","Save",1,1,115],["Find","Find","Eye",1,1,102],
["Screenshot (snip)","Snip","Image",1,10,115],["File Explorer","Files","Folder",1,8,101],["Show desktop","Desktop","Home",1,8,100],
["Lock PC","Lock","Lock",1,8,108],["Task view","Tasks","List",1,8,0xB3],["Task Manager","TaskMgr","List",1,3,0xB1],
["Switch window (Alt+Tab)","Switch","Shuffle",1,4,0xB3],["Close window (Alt+F4)","Close","Cross",1,4,0xC5],
["New browser tab","New tab","Plus",1,1,116],["Close tab","Close tab","Cross",1,1,119],["Reopen closed tab","Reopen","Refresh",1,3,116],
["Refresh page","Refresh","Refresh",1,0,0xC6],["Emoji panel","Emoji","Tick",1,8,46],["Mute mic (Win+Alt+K)","Mic","Mic",1,12,107],
["Settings (Win+I)","Settings","Settings",1,8,105],["Play / pause","Play","Play",2,0,0xCD],["Next track","Next","Next",2,0,0xB5],
["Previous track","Prev","Previous",2,0,0xB6],["Mute sound","Mute","Mute",2,0,0xE2],["Volume up","Vol +","Volume",2,0,0xE9],["Volume down","Vol -","Quiet",2,0,0xEA]];
const $=id=>document.getElementById(id);let keys=[],icons=[],cur=0;
function opt(sel,list){sel.innerHTML="";list.forEach(([n,v])=>{const o=document.createElement("option");o.textContent=n;o.value=v;sel.appendChild(o)})}
function say(t,ok){$("msg").textContent=t;$("msg").style.color=ok===false?"var(--bad)":ok?"var(--ok)":"var(--muted)"}
function grid(){$("grid").innerHTML="";keys.forEach((k,i)=>{const b=document.createElement("button");b.type="button";
b.setAttribute("aria-pressed",i==cur);b.setAttribute("aria-label","Key "+(i+1)+": "+(k.label||"nothing"));
b.innerHTML="<b>"+(i+1)+"</b>";b.append(k.label||"-");b.onclick=()=>{cur=i;show()};$("grid").appendChild(b)})}
function showKind(){const v=$("kind").value;$("presetBox").hidden=v!="preset";$("shortcutBox").hidden=v!="1";$("mediaBox").hidden=v!="2";$("textBox").hidden=v!="3";$("soundBox").hidden=v!="4"}
function show(){const k=keys[cur];$("title").textContent="Key "+(cur+1);grid();
const p=P.findIndex(x=>x[3]==k.kind&&x[4]==k.mods&&x[5]==k.code);
$("kind").value=k.kind==0?"0":p>=0?"preset":String(k.kind);if(p>=0)$("preset").value=p;
for(const m in W)$("m"+m).checked=!!(k.mods&W[m]);$("key").value=k.code;$("media").value=k.code;$("sound").value=k.kind==4?k.code:0;
$("text").value=k.text||"";$("label").value=k.label||"";$("icon").value=k.icon;showKind();say("")}
function read(){const v=$("kind").value,k={label:$("label").value.slice(0,10),icon:+$("icon").value,mods:0,code:0,text:"",kind:0};
if(v=="preset"){const p=P[+$("preset").value];k.kind=p[3];k.mods=p[4];k.code=p[5]}
else if(v=="1"){k.kind=1;for(const m in W)if($("m"+m).checked)k.mods|=W[m];k.code=+$("key").value}
else if(v=="2"){k.kind=2;k.code=+$("media").value}else if(v=="3"){k.kind=3;k.text=$("text").value.slice(0,40)}
else if(v=="4"){k.kind=4;k.code=+$("sound").value}return k}
async function api(path,body){const r=await fetch(path,{method:"POST",headers:{"Content-Type":"application/json"},body:body?JSON.stringify(body):"{}"});
if(r.status==401&&path.indexOf("/api/auth")<0){showAuth(true);throw new Error("Please sign in again")}
if(!r.ok)throw new Error(await r.text()||r.statusText);return r}
let creating=false;
function showAuth(has){creating=!has;$("editor").hidden=true;$("auth").hidden=false;$("pw").value="";$("pw2").value="";$("pw2Box").hidden=has;
$("authTitle").textContent=has?"Sign in":"Create a deck password";$("authBtn").textContent=has?"Sign in":"Create password";
$("pw").autocomplete=has?"current-password":"new-password";$("pw").required=true;$("pw").minLength=has?1:6;$("pw2").required=!has;
$("authHelp").textContent=has?"Enter the deck password you created when you set up the deck.":"This deck doesn't have a password yet. Create one now: you'll need it every time you change the keys. At least 6 characters.";
$("pw").focus()}
function authSay(t){$("authMsg").textContent=t;$("authMsg").style.color="var(--bad)"}
$("authForm").onsubmit=async ev=>{ev.preventDefault();authSay("");
try{if(creating)await api("/api/auth/create",{password:$("pw").value,confirm:$("pw2").value});else await api("/api/auth/login",{password:$("pw").value});
$("auth").hidden=true;$("editor").hidden=false;await load()}catch(e){authSay(e.message)}};
$("kind").onchange=showKind;
$("preset").onchange=()=>{const p=P[+$("preset").value];$("label").value=p[1];$("icon").value=Math.max(0,icons.indexOf(p[2]))};
$("save").onclick=async()=>{try{const k=read();await api("/api/key?i="+cur,k);keys[cur]=k;grid();say("Saved. Key "+(cur+1)+" now does this.",true)}catch(e){say("Couldn't save: "+e.message+". Is Settings, Keys still open on the deck?",false)}};
$("test").onclick=async()=>{try{await api("/api/press?i="+cur);say("Sent the saved action for key "+(cur+1)+" to the PC.")}catch(e){say("Couldn't reach the deck: "+e.message,false)}};
$("reset").onclick=async()=>{if(!window.confirm||confirm("Put all 14 keys back to the original layout?")){try{await api("/api/reset");await load();say("All keys are back to the original layout.",true)}catch(e){say("Couldn't reset: "+e.message,false)}}};
async function load(){const r=await fetch("/api/keys");if(r.status==401){showAuth(true);return}
const d=await r.json();keys=d.keys;icons=d.icons;opt($("sound"),(d.sounds||[]).map((n,i)=>[(i+1)+" "+n,i]));
opt($("icon"),icons.map((n,i)=>[n,i]));opt($("preset"),P.map((p,i)=>[p[0],i]));opt($("key"),KEYS);opt($("media"),MEDIA);show();calLoad()}
function calSay(t,ok){$("calMsg").textContent=t;$("calMsg").style.color=ok?"var(--ok)":"var(--bad)"}
async function calLoad(){try{const r=await fetch("/api/calendar");if(!r.ok)return;const c=await r.json();
$("calNow").textContent=c.linked?"Linked to "+c.host+". "+c.status:"Not linked yet. Paste your calendar's private link: the deck checks it every 10 minutes and shows your next event on Home.";
$("calRemove").hidden=!c.linked;$("calSave").textContent=c.linked?"Replace link":"Save link"}catch(e){}}
$("calSave").onclick=async()=>{try{await api("/api/calendar",{url:$("calUrl").value});$("calUrl").value="";calSay("Saved. Your next event shows on Home in a few seconds.",true);setTimeout(calLoad,4000);calLoad()}catch(e){calSay(e.message)}};
$("calRemove").onclick=async()=>{if(window.confirm&&!confirm("Remove the calendar link from the deck?"))return;try{await api("/api/calendar/remove");calSay("Removed. Home shows the usage cards again.",true);calLoad()}catch(e){calSay(e.message)}};
fetch("/api/auth/status").then(r=>r.json()).then(s=>{if(s.signedIn){$("editor").hidden=false;return load()}showAuth(s.hasPassword)})
.catch(e=>{$("auth").hidden=false;authSay("Couldn't reach the deck: "+e.message)});
</script></body></html>)HTML";

// ---- Sign-in ----

static bool signedIn() {
    if (sessionToken.isEmpty()) return false;
    String cookie = server.header("Cookie");
    String want = "sd=" + sessionToken;
    int at = cookie.indexOf(want);
    if (at < 0) return false;
    int end = at + want.length();   // the whole value must match, not just a prefix
    return end == (int)cookie.length() || cookie[end] == ';';
}

// Every editing endpoint goes through this
static bool requireSignIn() {
    if (signedIn()) return true;
    server.send(401, "text/plain", "Please sign in");
    return false;
}

static void startSession() {
    uint8_t raw[16];
    esp_fill_random(raw, sizeof(raw));
    char hex[33];
    for (int i = 0; i < 16; i++) sprintf(hex + i * 2, "%02x", raw[i]);
    sessionToken = hex;
    failedTries = 0;
    // HttpOnly: page scripts can't read it. SameSite=Strict: other sites can't use it.
    server.sendHeader("Set-Cookie", "sd=" + sessionToken + "; Path=/; HttpOnly; SameSite=Strict");
    server.send(200, "application/json", "{\"ok\":true}");
}

static bool readPasswordBody(String &pw, String &confirm) {
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain"))) {
        server.send(400, "text/plain", "bad data");
        return false;
    }
    pw = doc["password"] | "";
    confirm = doc["confirm"] | "";
    return true;
}

static void handleStatus() {
    String out = String("{\"hasPassword\":") + (authHasPassword() ? "true" : "false") + ",\"signedIn\":" + (signedIn() ? "true" : "false") + "}";
    server.send(200, "application/json", out);
}

static void handleLogin() {
    if (millis() < lockedUntil) {
        server.send(429, "text/plain", "Too many wrong passwords. Wait a minute and try again.");
        return;
    }
    if (!authHasPassword()) {
        server.send(409, "text/plain", "This deck has no password yet. Reload the page to create one.");
        return;
    }
    String pw, confirm;
    if (!readPasswordBody(pw, confirm)) return;
    if (!authCheckPassword(pw)) {
        if (++failedTries >= MAX_TRIES) {
            lockedUntil = millis() + LOCKOUT_MS;
            failedTries = 0;
            Serial.println("keys: too many wrong passwords, sign-in locked for a minute");
        }
        server.send(401, "text/plain", "That password isn't right.");
        return;
    }
    Serial.println("keys: signed in");
    startSession();
}

static void handleCreate() {
    // Only when there's no password yet. Changing one goes through Wi-Fi setup or a reset on the deck.
    if (authHasPassword()) {
        server.send(409, "text/plain", "This deck already has a password. Sign in with it instead.");
        return;
    }
    String pw, confirm;
    if (!readPasswordBody(pw, confirm)) return;
    const char *problem = authPasswordProblem(pw, confirm);
    if (problem) {
        server.send(400, "text/plain", problem);
        return;
    }
    if (!authSetPassword(pw)) {
        server.send(500, "text/plain", "Couldn't save the password. Try again.");
        return;
    }
    startSession();
}

// ---- Calendar ----

static void handleCalendarGet() {
    if (!requireSignIn()) return;
    static CalData d;
    calGet(d);
    JsonDocument doc;
    doc["linked"] = calLinked();
    doc["host"] = calHost();   // never the secret part of the link
    char status[96];
    time_t now = time(nullptr);
    int upcoming = 0;
    for (int i = 0; i < d.count; i++) if (d.ev[i].end > now) upcoming++;
    if (d.state == CAL_LOADING) snprintf(status, sizeof(status), "Loading...");
    else if (d.state == CAL_ERROR) snprintf(status, sizeof(status), "Problem: %s.", d.error);
    else if (d.error[0]) snprintf(status, sizeof(status), "%d coming up today or tomorrow. Last check: %s.", upcoming, d.error);
    else snprintf(status, sizeof(status), "%d coming up today or tomorrow.", upcoming);
    doc["status"] = status;
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

static void handleCalendarSet() {
    if (!requireSignIn()) return;
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain"))) {
        server.send(400, "text/plain", "bad data");
        return;
    }
    String problem;
    if (!calSetUrl(String(doc["url"] | ""), problem)) {
        server.send(400, "text/plain", problem);
        return;
    }
    changes++;
    server.send(200, "application/json", "{\"ok\":true}");
}

static void handleCalendarRemove() {
    if (!requireSignIn()) return;
    calClear();
    changes++;
    server.send(200, "application/json", "{\"ok\":true}");
}

// ---- Keys ----

static void sendJsonKeys() {
    if (!requireSignIn()) return;
    JsonDocument doc;
    JsonArray arr = doc["keys"].to<JsonArray>();
    for (int i = 0; i < KEY_COUNT; i++) {
        const KeyCfg &k = hidKeyConfig(i);
        JsonObject o = arr.add<JsonObject>();
        o["kind"] = k.kind;
        o["mods"] = k.mods;
        o["code"] = k.code;
        o["icon"] = k.icon;
        o["label"] = k.label;
        o["text"] = k.text;
    }
    JsonArray icons = doc["icons"].to<JsonArray>();
    for (int i = 0; i < hidIconCount(); i++) icons.add(hidIconName(i));
    JsonArray sounds = doc["sounds"].to<JsonArray>();
    for (int i = 0; i < 12; i++) sounds.add(appSoundName(i));
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
}

static int keyArg() {
    if (!server.hasArg("i")) return -1;
    int i = server.arg("i").toInt();
    return (i >= 0 && i < KEY_COUNT) ? i : -1;
}

static void handleSaveKey() {
    if (!requireSignIn()) return;
    int i = keyArg();
    if (i < 0) {
        server.send(400, "text/plain", "unknown key");
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain"))) {
        server.send(400, "text/plain", "bad data");
        return;
    }
    KeyCfg k = {};
    k.kind = doc["kind"] | 0;
    k.mods = (doc["mods"] | 0) & 0x0F;
    k.code = doc["code"] | 0;
    k.icon = doc["icon"] | 0;
    strlcpy(k.label, doc["label"] | "", sizeof(k.label));
    strlcpy(k.text, doc["text"] | "", sizeof(k.text));
    hidSetKeyConfig(i, k);
    hidSaveKeys();
    changes++;
    Serial.printf("keys: key %d saved as \"%s\" (kind %u, mods %u, code %u)\n", i + 1, k.label, k.kind, k.mods, k.code);
    server.send(200, "application/json", "{\"ok\":true}");
}

static void handlePress() {
    if (!requireSignIn()) return;
    int i = keyArg();
    if (i < 0) {
        server.send(400, "text/plain", "unknown key");
        return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
    hidKey(i);
}

static void handleReset() {
    if (!requireSignIn()) return;
    hidResetKeys();
    changes++;
    Serial.println("keys: reset to the original layout");
    server.send(200, "application/json", "{\"ok\":true}");
}

bool keysWebStart() {
    if (active) return true;
    if (WiFi.status() != WL_CONNECTED) return false;
    if (!routesAdded) {
        server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE); });
        server.on("/api/keys", HTTP_GET, sendJsonKeys);
        server.on("/api/key", HTTP_POST, handleSaveKey);
        server.on("/api/press", HTTP_POST, handlePress);
        server.on("/api/reset", HTTP_POST, handleReset);
        server.on("/api/auth/status", HTTP_GET, handleStatus);
        server.on("/api/auth/login", HTTP_POST, handleLogin);
        server.on("/api/auth/create", HTTP_POST, handleCreate);
        server.on("/api/calendar", HTTP_GET, handleCalendarGet);
        server.on("/api/calendar", HTTP_POST, handleCalendarSet);
        server.on("/api/calendar/remove", HTTP_POST, handleCalendarRemove);
        static const char *HEADERS[] = {"Cookie"};
        server.collectHeaders(HEADERS, 1);
        server.onNotFound([] { server.send(404, "text/plain", "not found"); });
        routesAdded = true;
    }
    if (!mdnsUp && MDNS.begin("streamdeck")) {
        MDNS.addService("http", "tcp", 80);
        mdnsUp = true;
    }
    server.begin();
    active = true;
    Serial.printf("keys: editor open at %s and http://streamdeck.local/\n", keysWebUrl().c_str());
    return true;
}

void keysWebStop() {
    if (!active) return;
    server.stop();
    active = false;
    sessionToken = "";   // closing the screen signs everyone out
    Serial.println("keys: editor closed");
}

void keysWebLoop() {
    if (active) server.handleClient();
}

bool keysWebActive() { return active; }
uint32_t keysWebChanges() { return changes; }
String keysWebUrl() { return "http://" + WiFi.localIP().toString() + "/"; }
void keysWebSignOut() { sessionToken = ""; }
