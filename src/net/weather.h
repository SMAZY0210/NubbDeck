// Current weather from Open-Meteo (free, no account or key), fetched in the background.
#pragma once
#include <Arduino.h>

enum WeatherKind : uint8_t { WX_SUNNY, WX_NIGHT, WX_PARTLY, WX_CLOUDY, WX_DRIZZLE, WX_RAIN, WX_STORM, WX_SNOW, WX_FOG, WX_KIND_COUNT };

struct WeatherData {
    bool valid = false;
    float temp = 0, hi = 0, lo = 0;
    int code = 0;          // WMO weather code
    bool day = true;
    bool fahrenheit = false;
};

void weatherBegin();
void weatherSetLocation(float lat, float lon, bool fahrenheit);   // clears the old data and fetches again
void weatherRefresh();                // fetch soon, for example right after Wi-Fi connects
WeatherData weatherGet();
uint32_t weatherVersion();            // goes up every time new data arrives
WeatherKind weatherKind(int code, bool day);
const char *weatherName(int code, bool day);
