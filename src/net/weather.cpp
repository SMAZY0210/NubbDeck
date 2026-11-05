#include "weather.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "app_config.h"

static SemaphoreHandle_t lock;
static TaskHandle_t task;
static WeatherData data;
static volatile uint32_t version = 0;
static float lat = 0, lon = 0;
static bool fahrenheit = false;
static bool haveLocation = false;

static bool fetch() {
    float la, lo;
    bool f;
    xSemaphoreTake(lock, portMAX_DELAY);
    la = lat;
    lo = lon;
    f = fahrenheit;
    xSemaphoreGive(lock);

    char url[320];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
             "&current=temperature_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min"
             "&forecast_days=1&timezone=auto%s",
             la, lo, f ? "&temperature_unit=fahrenheit" : "");
    WiFiClientSecure client;
    // Weather is public data and nothing secret is sent, so the server's certificate isn't checked.
    // This keeps the firmware free of a certificate bundle that would need updating.
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, url)) return false;
    int status = http.GET();
    if (status != 200) {
        Serial.printf("weather: HTTP %d\n", status);
        http.end();
        return false;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) {
        Serial.printf("weather: bad reply (%s)\n", err.c_str());
        return false;
    }
    WeatherData d;
    d.temp = doc["current"]["temperature_2m"] | 0.0f;
    d.code = doc["current"]["weather_code"] | 0;
    d.day = (doc["current"]["is_day"] | 1) == 1;
    d.hi = doc["daily"]["temperature_2m_max"][0] | 0.0f;
    d.lo = doc["daily"]["temperature_2m_min"][0] | 0.0f;
    d.fahrenheit = f;
    d.valid = !doc["current"]["temperature_2m"].isNull();
    xSemaphoreTake(lock, portMAX_DELAY);
    // Ignore a reply for a location or unit the user has since changed
    bool current = la == lat && lo == lon && f == fahrenheit;
    if (current) data = d;
    xSemaphoreGive(lock);
    if (current) version++;
    Serial.printf("weather: %.1f %s, code %d, high %.0f, low %.0f\n", d.temp, f ? "F" : "C", d.code, d.hi, d.lo);
    return d.valid;
}

static void weatherTask(void *) {
    uint32_t wait = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
        if (!haveLocation || WiFi.status() != WL_CONNECTED) {
            wait = 30000;   // check again soon; Wi-Fi connecting also calls weatherRefresh()
            continue;
        }
        wait = fetch() ? WEATHER_REFRESH_MS : 60000;   // retry a failure after a minute
    }
}

void weatherBegin() {
    lock = xSemaphoreCreateMutex();
    // TLS needs a large stack. Core 0, so a slow server never stalls the screen.
    xTaskCreatePinnedToCore(weatherTask, "weather", 12288, nullptr, 1, &task, 0);
}

void weatherSetLocation(float la, float lo, bool f) {
    xSemaphoreTake(lock, portMAX_DELAY);
    lat = la;
    lon = lo;
    fahrenheit = f;
    haveLocation = true;
    data = WeatherData();
    xSemaphoreGive(lock);
    version++;
    weatherRefresh();
}

void weatherRefresh() {
    if (task) xTaskNotifyGive(task);
}

WeatherData weatherGet() {
    xSemaphoreTake(lock, portMAX_DELAY);
    WeatherData d = data;
    xSemaphoreGive(lock);
    return d;
}

uint32_t weatherVersion() { return version; }

// WMO codes: https://open-meteo.com/en/docs (the "WMO Weather interpretation codes" table)
WeatherKind weatherKind(int c, bool day) {
    if (c == 0) return day ? WX_SUNNY : WX_NIGHT;
    if (c <= 2) return day ? WX_PARTLY : WX_CLOUDY;
    if (c == 3) return WX_CLOUDY;
    if (c == 45 || c == 48) return WX_FOG;
    if (c >= 51 && c <= 57) return WX_DRIZZLE;
    if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WX_RAIN;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
    if (c >= 95) return WX_STORM;
    return WX_CLOUDY;
}

const char *weatherName(int c, bool day) {
    if (c == 0) return day ? "Sunny" : "Clear";
    if (c == 1) return "Mostly clear";
    if (c == 2) return "Partly cloudy";
    if (c == 3) return "Cloudy";
    if (c == 45 || c == 48) return "Fog";
    if (c >= 51 && c <= 57) return "Drizzle";
    if (c >= 61 && c <= 67) return c >= 65 ? "Heavy rain" : "Rain";
    if (c >= 71 && c <= 77) return "Snow";
    if (c >= 80 && c <= 82) return "Showers";
    if (c == 85 || c == 86) return "Snow showers";
    if (c >= 95) return "Thunderstorm";
    return "Cloudy";
}
