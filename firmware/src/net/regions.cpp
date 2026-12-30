#include "regions.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Shared daylight-saving rules
#define TZ_CET   "CET-1CEST,M3.5.0,M10.5.0/3"
#define TZ_EET   "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define TZ_UK    "GMT0BST,M3.5.0/1,M10.5.0"
#define TZ_US_E  "EST5EDT,M3.2.0,M11.1.0"
#define TZ_US_C  "CST6CDT,M3.2.0,M11.1.0"
#define TZ_US_M  "MST7MDT,M3.2.0,M11.1.0"
#define TZ_US_P  "PST8PDT,M3.2.0,M11.1.0"
#define TZ_AU_E  "AEST-10AEDT,M10.1.0,M4.1.0/3"

#define CITIES(id, ...) static const City id[] = {__VA_ARGS__};
#define COUNTRY(name, id) {name, id, sizeof(id) / sizeof(id[0])}

CITIES(ar, {"Buenos Aires", -34.60f, -58.38f, "<-03>3"}, {"Cordoba", -31.42f, -64.18f, "<-03>3"})
CITIES(au, {"Sydney", -33.87f, 151.21f, TZ_AU_E}, {"Melbourne", -37.81f, 144.96f, TZ_AU_E},
           {"Brisbane", -27.47f, 153.03f, "AEST-10"}, {"Adelaide", -34.93f, 138.60f, "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
           {"Perth", -31.95f, 115.86f, "AWST-8"})
CITIES(at, {"Vienna", 48.21f, 16.37f, TZ_CET})
CITIES(bd, {"Dhaka", 23.81f, 90.41f, "<+06>-6"}, {"Chattogram", 22.36f, 91.78f, "<+06>-6"},
           {"Khulna", 22.85f, 89.54f, "<+06>-6"}, {"Rajshahi", 24.37f, 88.60f, "<+06>-6"},
           {"Sylhet", 24.89f, 91.87f, "<+06>-6"})
CITIES(be, {"Brussels", 50.85f, 4.35f, TZ_CET})
CITIES(br, {"Sao Paulo", -23.55f, -46.63f, "<-03>3"}, {"Rio de Janeiro", -22.91f, -43.17f, "<-03>3"},
           {"Brasilia", -15.79f, -47.88f, "<-03>3"})
CITIES(ca, {"Toronto", 43.65f, -79.38f, TZ_US_E}, {"Montreal", 45.50f, -73.57f, TZ_US_E},
           {"Calgary", 51.05f, -114.07f, TZ_US_M}, {"Vancouver", 49.28f, -123.12f, TZ_US_P})
CITIES(cn, {"Beijing", 39.90f, 116.41f, "CST-8"}, {"Shanghai", 31.23f, 121.47f, "CST-8"},
           {"Shenzhen", 22.54f, 114.06f, "CST-8"})
CITIES(eg, {"Cairo", 30.04f, 31.24f, "EET-2EEST,M4.5.5/0,M10.5.4/24"})
CITIES(fr, {"Paris", 48.86f, 2.35f, TZ_CET}, {"Lyon", 45.76f, 4.84f, TZ_CET})
CITIES(de, {"Berlin", 52.52f, 13.40f, TZ_CET}, {"Hamburg", 53.55f, 9.99f, TZ_CET}, {"Munich", 48.14f, 11.58f, TZ_CET})
CITIES(gr, {"Athens", 37.98f, 23.73f, TZ_EET})
CITIES(hk, {"Hong Kong", 22.32f, 114.17f, "HKT-8"})
CITIES(in, {"Delhi", 28.61f, 77.21f, "IST-5:30"}, {"Mumbai", 19.08f, 72.88f, "IST-5:30"},
           {"Bengaluru", 12.97f, 77.59f, "IST-5:30"}, {"Kolkata", 22.57f, 88.36f, "IST-5:30"},
           {"Chennai", 13.08f, 80.27f, "IST-5:30"})
CITIES(id, {"Jakarta", -6.21f, 106.85f, "WIB-7"}, {"Bali", -8.65f, 115.22f, "WITA-8"})
CITIES(ie, {"Dublin", 53.35f, -6.26f, "GMT0IST,M3.5.0/1,M10.5.0"})
CITIES(it, {"Rome", 41.90f, 12.50f, TZ_CET}, {"Milan", 45.46f, 9.19f, TZ_CET})
CITIES(jp, {"Tokyo", 35.68f, 139.69f, "JST-9"}, {"Osaka", 34.69f, 135.50f, "JST-9"})
CITIES(ke, {"Nairobi", -1.29f, 36.82f, "EAT-3"})
CITIES(my, {"Kuala Lumpur", 3.14f, 101.69f, "<+08>-8"})
CITIES(mx, {"Mexico City", 19.43f, -99.13f, "CST6"})
CITIES(np, {"Kathmandu", 27.72f, 85.32f, "<+0545>-5:45"})
CITIES(nl, {"Amsterdam", 52.37f, 4.90f, TZ_CET})
CITIES(nz, {"Auckland", -36.85f, 174.76f, "NZST-12NZDT,M9.5.0,M4.1.0/3"})
CITIES(ng, {"Lagos", 6.52f, 3.38f, "WAT-1"})
CITIES(no, {"Oslo", 59.91f, 10.75f, TZ_CET})
CITIES(pk, {"Karachi", 24.86f, 67.01f, "PKT-5"}, {"Lahore", 31.55f, 74.34f, "PKT-5"}, {"Islamabad", 33.68f, 73.05f, "PKT-5"})
CITIES(ph, {"Manila", 14.60f, 120.98f, "PST-8"})
CITIES(pl, {"Warsaw", 52.23f, 21.01f, TZ_CET})
CITIES(pt, {"Lisbon", 38.72f, -9.14f, "WET0WEST,M3.5.0/1,M10.5.0"})
CITIES(qa, {"Doha", 25.29f, 51.53f, "<+03>-3"})
CITIES(ru, {"Moscow", 55.76f, 37.62f, "MSK-3"})
CITIES(sa, {"Riyadh", 24.71f, 46.68f, "<+03>-3"}, {"Jeddah", 21.49f, 39.19f, "<+03>-3"})
CITIES(sg, {"Singapore", 1.35f, 103.82f, "<+08>-8"})
CITIES(za, {"Johannesburg", -26.20f, 28.05f, "SAST-2"}, {"Cape Town", -33.92f, 18.42f, "SAST-2"})
CITIES(kr, {"Seoul", 37.57f, 126.98f, "KST-9"})
CITIES(es, {"Madrid", 40.42f, -3.70f, TZ_CET}, {"Barcelona", 41.39f, 2.17f, TZ_CET})
CITIES(lk, {"Colombo", 6.93f, 79.86f, "<+0530>-5:30"})
CITIES(se, {"Stockholm", 59.33f, 18.07f, TZ_CET})
CITIES(ch, {"Zurich", 47.38f, 8.54f, TZ_CET})
CITIES(tw, {"Taipei", 25.03f, 121.57f, "CST-8"})
CITIES(th, {"Bangkok", 13.76f, 100.50f, "<+07>-7"})
CITIES(tr, {"Istanbul", 41.01f, 28.98f, "<+03>-3"}, {"Ankara", 39.93f, 32.86f, "<+03>-3"})
CITIES(ae, {"Dubai", 25.20f, 55.27f, "<+04>-4"}, {"Abu Dhabi", 24.45f, 54.38f, "<+04>-4"})
CITIES(gb, {"London", 51.51f, -0.13f, TZ_UK}, {"Manchester", 53.48f, -2.24f, TZ_UK}, {"Edinburgh", 55.95f, -3.19f, TZ_UK})
CITIES(us, {"New York", 40.71f, -74.01f, TZ_US_E}, {"Chicago", 41.88f, -87.63f, TZ_US_C},
           {"Denver", 39.74f, -104.99f, TZ_US_M}, {"Phoenix", 33.45f, -112.07f, "MST7"},
           {"Los Angeles", 34.05f, -118.24f, TZ_US_P}, {"Seattle", 47.61f, -122.33f, TZ_US_P},
           {"Anchorage", 61.22f, -149.90f, "AKST9AKDT,M3.2.0,M11.1.0"}, {"Honolulu", 21.31f, -157.86f, "HST10"})
CITIES(vn, {"Ho Chi Minh City", 10.82f, 106.63f, "<+07>-7"}, {"Hanoi", 21.03f, 105.85f, "<+07>-7"})

// Alphabetical, as the list shows them
static const Country COUNTRIES[] = {
    COUNTRY("Argentina", ar), COUNTRY("Australia", au), COUNTRY("Austria", at), COUNTRY("Bangladesh", bd),
    COUNTRY("Belgium", be), COUNTRY("Brazil", br), COUNTRY("Canada", ca), COUNTRY("China", cn),
    COUNTRY("Egypt", eg), COUNTRY("France", fr), COUNTRY("Germany", de), COUNTRY("Greece", gr),
    COUNTRY("Hong Kong", hk), COUNTRY("India", in), COUNTRY("Indonesia", id), COUNTRY("Ireland", ie),
    COUNTRY("Italy", it), COUNTRY("Japan", jp), COUNTRY("Kenya", ke), COUNTRY("Malaysia", my),
    COUNTRY("Mexico", mx), COUNTRY("Nepal", np), COUNTRY("Netherlands", nl), COUNTRY("New Zealand", nz),
    COUNTRY("Nigeria", ng), COUNTRY("Norway", no), COUNTRY("Pakistan", pk), COUNTRY("Philippines", ph),
    COUNTRY("Poland", pl), COUNTRY("Portugal", pt), COUNTRY("Qatar", qa), COUNTRY("Russia", ru),
    COUNTRY("Saudi Arabia", sa), COUNTRY("Singapore", sg), COUNTRY("South Africa", za), COUNTRY("South Korea", kr),
    COUNTRY("Spain", es), COUNTRY("Sri Lanka", lk), COUNTRY("Sweden", se), COUNTRY("Switzerland", ch),
    COUNTRY("Taiwan", tw), COUNTRY("Thailand", th), COUNTRY("Turkey", tr), COUNTRY("United Arab Emirates", ae),
    COUNTRY("United Kingdom", gb), COUNTRY("United States", us), COUNTRY("Vietnam", vn),
};

int regionCountryCount() { return sizeof(COUNTRIES) / sizeof(COUNTRIES[0]); }
const Country &regionCountry(int i) { return COUNTRIES[i]; }

bool regionFind(const char *country, const char *city, int &ci, int &cityIndex) {
    for (int c = 0; c < regionCountryCount(); c++) {
        if (strcmp(COUNTRIES[c].name, country) != 0) continue;
        for (int i = 0; i < COUNTRIES[c].count; i++) {
            if (strcmp(COUNTRIES[c].cities[i].name, city) == 0) {
                ci = c;
                cityIndex = i;
                return true;
            }
        }
    }
    return false;
}

void regionOffsetText(const char *tz, char *buf, size_t n) {
    // Skip the zone name: letters, or anything in <...>
    const char *p = tz;
    if (*p == '<') {
        while (*p && *p != '>') p++;
        if (*p) p++;
    } else {
        while (isalpha((unsigned char)*p)) p++;
    }
    // POSIX offsets are west-positive, so flip the sign
    int sign = -1;
    if (*p == '+') p++;
    else if (*p == '-') { sign = 1; p++; }
    int h = atoi(p), m = 0;
    while (isdigit((unsigned char)*p)) p++;
    if (*p == ':') m = atoi(p + 1);
    if (h == 0 && m == 0) snprintf(buf, n, "UTC");
    else if (m) snprintf(buf, n, "UTC%c%d:%02d", sign > 0 ? '+' : '-', h, m);
    else snprintf(buf, n, "UTC%c%d", sign > 0 ? '+' : '-', h);
}
