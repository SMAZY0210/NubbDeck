// Hang finder: the main loop drops numbered "crumbs" as it goes, into memory that survives a
// reset. A watchdog resets the deck if the loop stops for 5 s; on the next start the last
// crumbs say where it was stuck. Serial 'R' prints the report again.
#pragma once
#include <stdint.h>

void crumb(uint8_t id);
void crumbsBegin();     // after Serial: reads the last run's crumbs, then starts afresh
void crumbsPrint();
void crumbsUsb(uint32_t a, uint32_t b, uint32_t c, uint32_t d);   // USB send state, kept across a restart

// Where the crumbs are dropped
enum : uint8_t {
    CR_LOOP = 1, CR_SERIAL, CR_WIFI, CR_KEYSWEB, CR_BLE, CR_INPUT, CR_TIMERS, CR_ROBOT_TICK, CR_REFRESH, CR_STATS,
    CR_LVGL, CR_LVGL_DONE, CR_REBUILD, CR_REBUILD_DONE, CR_OVERLAY, CR_TOAST, CR_ALERT, CR_CAL, CR_WEATHER_UI, CR_NIGHT,
    CR_ROBOT_FACE, CR_BATTERY, CR_BLE_CHANGE, CR_WORLD, CR_EVENT, CR_NET_TIME, CR_NET_LOG, CR_PORTAL, CR_KEYS_SAVED, CR_TOUCH, CR_REMOTE,
};
