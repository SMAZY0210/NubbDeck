// Countries and cities for Settings > Region. A city sets both the weather location and the timezone.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct City {
    const char *name;
    float lat, lon;
    const char *tz;   // POSIX TZ string, including daylight saving rules
};

struct Country {
    const char *name;
    const City *cities;
    uint8_t count;
};

int regionCountryCount();
const Country &regionCountry(int i);
// Finds a city by country and city name; false if either is missing
bool regionFind(const char *country, const char *city, int &ci, int &cityIndex);
// "UTC+6", "UTC-3:30" and so on, from the city's standard (non-daylight) offset
void regionOffsetText(const char *tz, char *buf, size_t n);
