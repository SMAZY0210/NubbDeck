#include "weather.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "app_config.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static SemaphoreHandle_t lock;
static TaskHandle_t task;
static WeatherData data;
static volatile uint32_t version = 0;
static float lat = 0, lon = 0;
static bool fahrenheit = false;
static bool haveLocation = false;

// "2026-11-06T14:00" -> hour 14, or minutes after midnight
static int isoHour(const char *s) { return (s && strlen(s) >= 13) ? atoi(s + 11) : -1; }
static int isoMinutes(const char *s) { return (s && strlen(s) >= 16) ? atoi(s + 11) * 60 + atoi(s + 14) : -1; }

// Day of the week (0 = Sunday) from "2026-11-06"
static int isoWeekday(const char *s) {
    if (!s || strlen(s) < 10) return -1;
    int y = atoi(s), m = atoi(s + 5), d = atoi(s + 8);
    static const int T[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 1 || m > 12) return -1;
    if (m < 3) y--;
    return (y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7;
}

static int8_t pct(JsonVariant v) { return v.isNull() ? -1 : (int8_t)constrain((int)v.as<float>(), 0, 100); }

static bool getJson(const char *url, JsonDocument &doc, const char *what) {
    WiFiClientSecure client;
    // Weather is public data and nothing secret is sent, so the server's certificate isn't checked.
    // This keeps the firmware free of a certificate bundle that would need updating.
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, url)) return false;
    int status = http.GET();
    if (status != 200) {
        Serial.printf("%s: HTTP %d\n", what, status);
        http.end();
        return false;
    }
    DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) {
        Serial.printf("%s: bad reply (%s)\n", what, err.c_str());
        return false;
    }
    return true;
}

static bool fetch() {
    float la, lo;
    bool f;
    xSemaphoreTake(lock, portMAX_DELAY);
    la = lat;
    lo = lon;
    f = fahrenheit;
    xSemaphoreGive(lock);

    char url[512];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
             "&current=temperature_2m,apparent_temperature,weather_code,is_day"
             "&hourly=temperature_2m,weather_code,precipitation_probability,is_day&forecast_hours=%d"
             "&daily=temperature_2m_max,temperature_2m_min,weather_code,precipitation_probability_max,sunrise,sunset"
             "&forecast_days=%d&timezone=auto%s",
             la, lo, FORECAST_N, FORECAST_N, f ? "&temperature_unit=fahrenheit" : "");
    JsonDocument doc;
    if (!getJson(url, doc, "weather")) return false;

    WeatherData d;
    JsonObject cur = doc["current"], hr = doc["hourly"], dy = doc["daily"];
    d.temp = cur["temperature_2m"] | 0.0f;
    d.feels = cur["apparent_temperature"] | d.temp;
    d.code = cur["weather_code"] | 0;
    d.day = (cur["is_day"] | 1) == 1;
    d.hi = dy["temperature_2m_max"][0] | 0.0f;
    d.lo = dy["temperature_2m_min"][0] | 0.0f;
    d.rainToday = pct(dy["precipitation_probability_max"][0]);
    d.sunrise = isoMinutes(dy["sunrise"][0]);
    d.sunset = isoMinutes(dy["sunset"][0]);
    for (int i = 0; i < FORECAST_N; i++) {
        if (hr["time"][i].isNull()) break;
        ForecastHour &h = d.hours[i];
        h.hour = isoHour(hr["time"][i]);
        h.code = hr["weather_code"][i] | 0;
        h.day = (hr["is_day"][i] | 1) == 1;
        h.temp = hr["temperature_2m"][i] | 0.0f;
        h.rain = pct(hr["precipitation_probability"][i]);
    }
    for (int i = 0; i < FORECAST_N; i++) {
        if (dy["time"][i].isNull()) break;
        ForecastDay &e = d.days[i];
        e.wday = isoWeekday(dy["time"][i]);
        e.code = dy["weather_code"][i] | 0;
        e.hi = dy["temperature_2m_max"][i] | 0.0f;
        e.lo = dy["temperature_2m_min"][i] | 0.0f;
        e.rain = pct(dy["precipitation_probability_max"][i]);
    }
    d.fahrenheit = f;
    d.valid = !cur["temperature_2m"].isNull();
    doc.clear();

    // Air quality is a separate service; the forecast still shows if it fails
    snprintf(url, sizeof(url), "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.2f&longitude=%.2f&current=us_aqi", la, lo);
    if (getJson(url, doc, "air") && !doc["current"]["us_aqi"].isNull()) d.aqi = (int16_t)(doc["current"]["us_aqi"].as<float>() + 0.5f);

    time_t now = time(nullptr);
    d.fetchedAt = now > 1700000000 ? now : 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    // Ignore a reply for a location or unit the user has since changed
    bool current = la == lat && lo == lon && f == fahrenheit;
    if (current) data = d;
    xSemaphoreGive(lock);
    if (current) version++;
    Serial.printf("weather: %.1f %s (feels %.1f), code %d, high %.0f, low %.0f, rain %d%%, sun %d-%d, aqi %d, hours from %d, days from %d\n",
                  d.temp, f ? "F" : "C", d.feels, d.code, d.hi, d.lo, d.rainToday, d.sunrise, d.sunset, d.aqi, d.hours[0].hour, d.days[0].wday);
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
    bool same = haveLocation && la == lat && lo == lon && f == fahrenheit;
    lat = la;
    lon = lo;
    fahrenheit = f;
    haveLocation = true;
    if (!same) data = WeatherData();   // keep the last forecast when only the time zone was set again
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

// US AQI bands (EPA)
const char *aqiName(int a) {
    if (a < 0) return "Unknown";
    if (a <= 50) return "Good";
    if (a <= 100) return "Moderate";
    if (a <= 150) return "Unhealthy for some";
    if (a <= 200) return "Unhealthy";
    if (a <= 300) return "Very unhealthy";
    return "Hazardous";
}

uint32_t aqiColor(int a) {
    if (a < 0) return 0x8A9099;
    if (a <= 50) return 0x3FB950;
    if (a <= 100) return 0xE3B341;
    if (a <= 150) return 0xF0883E;
    if (a <= 200) return 0xE5575B;
    if (a <= 300) return 0xA371F7;
    return 0x8E1B3B;
}

// Bytes of the task's stack never used so far (for sizing it; serial 'H')
uint32_t weatherStackSpare() { return task ? (uint32_t)uxTaskGetStackHighWaterMark(task) : 0; }
