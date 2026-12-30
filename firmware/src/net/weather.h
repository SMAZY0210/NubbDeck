// Current weather and a short forecast from Open-Meteo (free, no account or key), fetched in
// the background. Air quality comes from Open-Meteo's separate air-quality service.
#pragma once
#include <Arduino.h>

enum WeatherKind : uint8_t { WX_SUNNY, WX_NIGHT, WX_PARTLY, WX_CLOUDY, WX_DRIZZLE, WX_RAIN, WX_STORM, WX_SNOW, WX_FOG, WX_KIND_COUNT };

static const int FORECAST_N = 6;

struct ForecastHour {
    int8_t hour = -1;      // local hour, 0-23; -1 = no data
    int16_t code = 0;
    bool day = true;
    float temp = 0;
    int8_t rain = -1;      // chance of rain, %; -1 = unknown
};

struct ForecastDay {
    int8_t wday = -1;      // 0 = Sunday; -1 = no data
    int16_t code = 0;
    float hi = 0, lo = 0;
    int8_t rain = -1;
};

struct WeatherData {
    bool valid = false;
    float temp = 0, hi = 0, lo = 0, feels = 0;
    int code = 0;          // WMO weather code
    bool day = true;
    bool fahrenheit = false;
    int8_t rainToday = -1;
    int16_t sunrise = -1, sunset = -1;   // minutes after local midnight; -1 = unknown
    int16_t aqi = -1;                    // US AQI; -1 = unknown
    ForecastHour hours[FORECAST_N];      // [0] is the current hour
    ForecastDay days[FORECAST_N];        // [0] is today
    time_t fetchedAt = 0;                // when this arrived (0 if the clock wasn't set yet)
};

void weatherBegin();
void weatherSetLocation(float lat, float lon, bool fahrenheit);   // clears the old data and fetches again
void weatherRefresh();                // fetch soon, for example right after Wi-Fi connects
uint32_t weatherStackSpare();   // stack bytes never used so far (serial 'H')
WeatherData weatherGet();
uint32_t weatherVersion();            // goes up every time new data arrives
WeatherKind weatherKind(int code, bool day);
const char *weatherName(int code, bool day);
const char *aqiName(int aqi);          // "Good", "Moderate", ...
uint32_t aqiColor(int aqi);
