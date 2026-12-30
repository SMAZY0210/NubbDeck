#include "remote.h"
#include <Preferences.h>
#include <WiFi.h>
// The framework's certificate bundle (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE). Declared here because the
// Arduino core's own esp_crt_bundle.h, found first, hides this one.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <mbedtls/gcm.h>
#include <mqtt_client.h>
#include <sys/time.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

static const int PC_LIVE_S = 25;          // the PC app counts as reachable this long after its last line
static const int64_t SKEW_MS = 60000;     // messages further off the clock than this are dropped

static bool on = false;
static String host, user, pass, devId;
static uint16_t port = 8883;
static uint8_t key[32];
static bool haveKey = false;

static esp_mqtt_client_handle_t client = nullptr;
static volatile RemoteState state = RS_OFF;
static volatile bool relayUp = false;
static volatile uint32_t pcHeardMs = 0;
static int rttMs = -1;
static int64_t lastIn = 0, lastOut = 0;
static QueueHandle_t inbox = nullptr;     // char* lines (heap), from the MQTT task to the loop
static String topicUp, topicDown;

// ---- the clock: replay protection needs real time (set by the internet time at Wi-Fi up) ----
static int64_t nowMs() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}
static bool clockSet() { return time(nullptr) > 1700000000; }

// ---- AES-256-GCM: nonce(12) + ciphertext + tag(16); plain = 8-byte big-endian ms + line ----
static size_t seal(const char *line, const char *aad, uint8_t *out, size_t cap) {
    size_t n = strlen(line);
    if (12 + 8 + n + 16 > cap) return 0;
    int64_t ts = nowMs();
    lastOut = ts > lastOut ? ts : lastOut + 1;
    uint8_t *plain = (uint8_t *)malloc(8 + n);
    if (!plain) return 0;
    for (int i = 0; i < 8; i++) plain[i] = (uint8_t)(lastOut >> (56 - 8 * i));
    memcpy(plain + 8, line, n);
    esp_fill_random(out, 12);
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int r = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (!r) r = mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, 8 + n, out, 12, (const uint8_t *)aad, strlen(aad),
                                          plain, out + 12, 16, out + 12 + 8 + n);
    mbedtls_gcm_free(&g);
    free(plain);
    return r ? 0 : 12 + 8 + n + 16;
}

// The line (malloc'd, the caller frees it), or nullptr if not genuine, replayed or off in time
static char *open(const uint8_t *in, size_t len, const char *aad) {
    if (len < 12 + 8 + 16) return nullptr;
    size_t n = len - 12 - 16;
    uint8_t *plain = (uint8_t *)malloc(n + 1);
    if (!plain) return nullptr;
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int r = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (!r) r = mbedtls_gcm_auth_decrypt(&g, n, in, 12, (const uint8_t *)aad, strlen(aad), in + 12 + n, 16, in + 12, plain);
    mbedtls_gcm_free(&g);
    if (r) { free(plain); return nullptr; }
    int64_t ts = 0;
    for (int i = 0; i < 8; i++) ts = (ts << 8) | plain[i];
    int64_t now = nowMs();
    if (ts <= lastIn || ts < now - SKEW_MS || ts > now + SKEW_MS) { free(plain); return nullptr; }
    lastIn = ts;
    memmove(plain, plain + 8, n - 8);
    plain[n - 8] = 0;
    return (char *)plain;
}

// ---- saved details ----
static bool hexToBytes(const char *hex, uint8_t *out, size_t n) {
    if (strlen(hex) != n * 2) return false;
    for (size_t i = 0; i < n; i++) {
        char b[3] = {hex[2 * i], hex[2 * i + 1], 0};
        char *end;
        out[i] = (uint8_t)strtoul(b, &end, 16);
        if (*end) return false;
    }
    return true;
}

static void load() {
    Preferences p;
    p.begin("remote", true);
    on = p.getBool("on", false);
    host = p.getString("host", "");
    port = p.getUShort("port", 8883);
    user = p.getString("user", "");
    pass = p.getString("pass", "");
    devId = p.getString("id", "");
    haveKey = p.getBytes("key", key, sizeof(key)) == sizeof(key);
    p.end();
    topicUp = "sdv2/" + devId + "/d2p";
    topicDown = "sdv2/" + devId + "/p2d";
}

bool remoteConfigured() { return on && host.length() && user.length() && devId.length() && haveKey; }
const char *remoteHost() { return host.c_str(); }

static void stopClient() {
    if (client) {
        esp_mqtt_client_stop(client);
        esp_mqtt_client_destroy(client);
        client = nullptr;
    }
    relayUp = false;
}

static String b64decode(const char *s) {
    size_t n = 0;
    unsigned char buf[200];
    if (mbedtls_base64_decode(buf, sizeof(buf) - 1, &n, (const unsigned char *)s, strlen(s))) return "";
    buf[n] = 0;
    return String((const char *)buf);
}

void remoteConfigure(const char *fields) {
    // "on=1 port=8883 id=<16 hex> key=<64 hex> host=<b64> user=<b64> pass=<b64>", or "on=0"
    char copy[600];
    strlcpy(copy, fields, sizeof(copy));
    bool newOn = false;
    String h, u, pw, id;
    uint8_t k[32];
    bool gotKey = false;
    uint16_t pt = 8883;
    char *save = nullptr;
    for (char *kv = strtok_r(copy, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
        char *eq = strchr(kv, '=');
        if (!eq) continue;
        *eq = 0;
        const char *v = eq + 1;
        if (!strcmp(kv, "on")) newOn = atoi(v) == 1;
        else if (!strcmp(kv, "port")) pt = (uint16_t)atoi(v);
        else if (!strcmp(kv, "id")) id = v;
        else if (!strcmp(kv, "key")) gotKey = hexToBytes(v, k, sizeof(k));
        else if (!strcmp(kv, "host")) h = b64decode(v);
        else if (!strcmp(kv, "user")) u = b64decode(v);
        else if (!strcmp(kv, "pass")) pw = b64decode(v);
    }
    Preferences p;
    p.begin("remote", false);
    p.putBool("on", newOn);
    if (newOn) {
        if (!h.length() || !u.length() || !id.length() || !gotKey) {
            p.end();
            Serial.println("remote: incomplete details, ignored");
            return;
        }
        p.putString("host", h);
        p.putUShort("port", pt);
        p.putString("user", u);
        p.putString("pass", pw);
        p.putString("id", id);
        p.putBytes("key", k, sizeof(k));
    }
    p.end();
    stopClient();
    lastIn = lastOut = 0;
    load();
    state = remoteConfigured() ? RS_WAITING : RS_OFF;
    Serial.printf("remote: %s%s\n", newOn ? "on, relay " : "off", newOn ? host.c_str() : "");
}

void remoteBegin() {
    inbox = xQueueCreate(24, sizeof(char *));
    load();
    state = remoteConfigured() ? RS_WAITING : RS_OFF;
}

// ---- MQTT ----
static void onEvent(void *, esp_event_base_t, int32_t id, void *data) {
    esp_mqtt_event_handle_t e = (esp_mqtt_event_handle_t)data;
    switch ((esp_mqtt_event_id_t)id) {
        case MQTT_EVENT_CONNECTED:
            relayUp = true;
            state = RS_RELAY_UP;
            esp_mqtt_client_subscribe(client, topicDown.c_str(), 0);
            Serial.println("remote: relay connected");
            break;
        case MQTT_EVENT_DISCONNECTED:
            relayUp = false;
            if (state != RS_ERROR) state = RS_CONNECTING;
            break;
        case MQTT_EVENT_ERROR:
            if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
                state = RS_ERROR;
                Serial.printf("remote: relay refused (code %d)\n", e->error_handle->connect_return_code);
            }
            break;
        case MQTT_EVENT_DATA: {
            if (e->total_data_len != e->data_len) break;   // our messages are small: no fragments
            char *line = open((const uint8_t *)e->data, e->data_len, "p2d");
            if (!line) break;                               // not from our PC app, or replayed
            if (!inbox || xQueueSend(inbox, &line, 0) != pdTRUE) free(line);
            break;
        }
        default:
            break;
    }
}

static void startClient() {
    char cid[40];
    snprintf(cid, sizeof(cid), "sdv2-deck-%s", devId.c_str());
    esp_mqtt_client_config_t cfg = {};
    cfg.host = host.c_str();
    cfg.port = port;
    cfg.transport = MQTT_TRANSPORT_OVER_SSL;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.username = user.c_str();
    cfg.password = pass.c_str();
    cfg.client_id = cid;
    cfg.keepalive = 30;
    cfg.buffer_size = 2048;
    cfg.task_stack = 6144;
    cfg.reconnect_timeout_ms = 10000;
    client = esp_mqtt_client_init(&cfg);
    if (!client) return;
    esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onEvent, nullptr);
    esp_mqtt_client_start(client);
    state = RS_CONNECTING;
    Serial.printf("remote: connecting to %s:%u\n", host.c_str(), port);
}

void remoteLoop(bool wanted) {
    if (!remoteConfigured()) {
        if (client) stopClient();
        state = RS_OFF;
        return;
    }
    bool go = wanted && WiFi.status() == WL_CONNECTED && clockSet();
    if (go && !client) startClient();
    else if (!go && client) {
        stopClient();
        Serial.println("remote: relay closed (not needed)");
    }
    if (!client) state = RS_WAITING;
    else if (relayUp) state = pcHeardMs && millis() - pcHeardMs < PC_LIVE_S * 1000UL ? RS_CONNECTED : RS_RELAY_UP;
}

bool remoteSend(const char *line) {
    if (!client || !relayUp) return false;
    uint8_t buf[1100];
    size_t n = seal(line, "d2p", buf, sizeof(buf));
    if (!n) return false;
    return esp_mqtt_client_publish(client, topicUp.c_str(), (const char *)buf, n, 0, 0) >= 0;
}

bool remotePoll(char *out, size_t n) {
    char *line = nullptr;
    if (!inbox || xQueueReceive(inbox, &line, 0) != pdTRUE) return false;
    strlcpy(out, line, n);
    free(line);
    return true;
}

void remoteHeardPc() {
    pcHeardMs = millis();
    if (!pcHeardMs) pcHeardMs = 1;
}
RemoteState remoteState() { return state; }
uint32_t remotePcAgoS() { return pcHeardMs ? (millis() - pcHeardMs) / 1000 : UINT32_MAX; }
void remoteSetRtt(int ms) { rttMs = ms; }
int remoteRtt() { return rttMs; }
