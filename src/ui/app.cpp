#include "app.h"
#include <Arduino.h>
#include <initializer_list>
#include <lvgl.h>
#include <Preferences.h>
#include <WiFi.h>
#include <sys/time.h>
#include <time.h>
#include <lwip/apps/sntp.h>
#include <lwip/tcpip.h>
#include "app_config.h"
#include "pins.h"
#include "theme.h"
#include "glass.h"
#include "layout.h"
#include "weather_icons.h"
#include "robot.h"
#include "../hal/input.h"
#include "../hal/usb_hid.h"
#include "../hal/ble_hid.h"
#include "../hal/display.h"
#include "../hal/crumbs.h"
#include "../hal/mem_marks.h"
#include "../net/remote.h"
#include <mbedtls/base64.h>
#include <LittleFS.h>
#include "../net/regions.h"
#include "../net/weather.h"
#include "../net/wifi_setup.h"
#include "../net/keys_web.h"
#include "../net/device_auth.h"
#include "../net/calendar.h"
#include "remind_icons.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

// The current theme's fonts (see tools/build_fonts.py)
#define F14 (themeFonts().f14)
#define F20 (themeFonts().f20)
#define F28 (themeFonts().f28)
#define F40 (themeFonts().f40)
#define D96 (themeFonts().d96)    // Home clock (80 px nominal)
#define D120 (themeFonts().d120)  // lock screen clock
#define D64 (themeFonts().d64)    // lock screen, two clocks side by side

#define DEG "\xC2\xB0"            // degree sign, UTF-8
static const uint32_t SUN_COLOR = 0xF2B544, WATER_COLOR = 0x2E9BE8;

// ---- State ----

enum Page { PAGE_HOME, PAGE_MONITOR, PAGE_SOUNDS, PAGE_TIMER, PAGE_SETTINGS, PAGE_COUNT };
enum Mode { MODE_NONE, MODE_HIGHLIGHT, MODE_FOCUS, MODE_LIST, MODE_WIFI, MODE_KEYS, MODE_PAIR, MODE_FORECAST, MODE_REMOTE,
            MODE_NOTES, MODE_NOTE, MODE_ABOUT };   // the notification hub (list, one opened) and Settings, About
enum ListKind { LIST_THEME, LIST_CLOCK, LIST_COUNTRY, LIST_CITY, LIST_UNIT, LIST_FOCUS, LIST_BREAK, LIST_ROBOT, LIST_BLE, LIST_SLEEP,
                LIST_TIMER, LIST_COUNTDOWN, LIST_WORLD, LIST_WORLD_COUNT, LIST_LOCKCLK, LIST_LOCKLAYOUT, LIST_SCHED, LIST_REMIND, LIST_FONT, LIST_WALL, LIST_OPACITY, LIST_FOG };

static const uint8_t KNOB_MAIN = 3;   // Knob 4 drives the display

static Page page = PAGE_HOME;
static Mode mode = MODE_NONE;
static ListKind listKind = LIST_THEME;
static int sel = 0;
static int listSel = 0;
static int listCountry = 0;     // country whose cities the city list shows
static bool locked = false;
// Home: one Knob 4 press locks, two quick presses open the forecast. The first press waits
// this long for a second one before locking.
static const uint32_t DOUBLE_PRESS_MS = 350;
static uint32_t pendingLockAt = 0;   // 0 = no press waiting
static bool forecastDays = false;    // forecast view: false = next hours, true = next days
static bool controlsUp = false;
static uint32_t lastInput = 0;
static int clockAfterMin = CLOCK_AFTER_DEFAULT_MIN;
static int regionCountryIdx = 0, regionCityIdx = 0;
static bool useFahrenheit = false;
static bool bluetoothOn = true;
static bool wasBleConnected = false;
static const uint32_t PAIR_WINDOW_MS = 120000;
static int pairNotice = 0;   // 0 normal, 1 "press again to forget", 2 "forgot them"
static bool wasConnected = false;
static uint32_t shownWeather = 0;
static uint32_t shownCal = 0;
static bool keysForCalendar = false;   // the phone-page screen was opened from Settings > Calendar
static PortalState shownPortal = PORTAL_OFF;
static uint32_t portalDoneAt = 0;
static uint32_t shownKeyChanges = 0;
static int lastSavedKey = -1;           // -1 none yet, -2 all reset, else the key just saved
static KeyCfg keysBefore[KEY_COUNT];    // to tell which key the phone changed

static const int CLOCK_CHOICES[] = {1, 2, 5, 10, 15, 30, 0};   // 0 = never
static const int CLOCK_CHOICE_COUNT = sizeof(CLOCK_CHOICES) / sizeof(CLOCK_CHOICES[0]);

static const char *PAGE_NAMES[PAGE_COUNT] = {"Home", "Monitor", "Sounds", "Timer", "Settings"};
static const char *PAGE_ICONS[PAGE_COUNT] = {LV_SYMBOL_HOME, LV_SYMBOL_LIST, LV_SYMBOL_AUDIO, LV_SYMBOL_BELL, LV_SYMBOL_SETTINGS};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// Which page sits in each left-to-right slot of the page switcher and status dots: always
// Home, Monitor, Sounds, Timer, Settings.
static int pageInSlot(int slot) { return slot; }

// ---- Timer (Pomodoro) ----
enum TimerPhase { PH_FOCUS, PH_SHORT, PH_LONG };
static const uint32_t TOMATO = 0xE5575B;
static const int FOCUS_CHOICES[] = {15, 20, 25, 30, 45, 50, 60};
static const int BREAK_CHOICES[] = {3, 5, 10, 15};
static const int LONG_BREAK_MIN = 15, SESSIONS_PER_ROUND = 4;
static int focusMin = 25, breakMin = 5;
static TimerPhase phase = PH_FOCUS;
static bool timerRunning = false;
static uint32_t pomodoroEnd = 0;     // millis() when the running phase ends
static uint32_t timerLeft = 0;    // ms left while paused; 0 = this phase hasn't started
static int sessionsDone = 0;      // focus sessions finished in this round of four
static bool timerAlert = false;   // the "Focus done" card is up, waiting for Knob 4

static uint32_t phaseMs(TimerPhase p) {
    int min = p == PH_FOCUS ? focusMin : p == PH_SHORT ? breakMin : LONG_BREAK_MIN;
    return (uint32_t)min * 60000UL;
}

static uint32_t timerRemaining() {
    if (timerRunning) {
        int32_t left = (int32_t)(pomodoroEnd - millis());
        return left > 0 ? (uint32_t)left : 0;
    }
    return timerLeft ? timerLeft : phaseMs(phase);
}

static bool timerActive() { return timerRunning || timerLeft > 0; }

static void timerText(char *buf, size_t n) {
    uint32_t s = (timerRemaining() + 999) / 1000;
    snprintf(buf, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

static const char *phaseName(TimerPhase p) { return p == PH_FOCUS ? "Focus" : p == PH_SHORT ? "Short break" : "Long break"; }

// ---- More timers: picked from the menu on the Timer card's title ----
enum TimerKind { TK_POMODORO, TK_STOPWATCH, TK_COUNTDOWN, TK_WORLD, TK_COUNT };
static const char *TK_NAMES[TK_COUNT] = {"Pomodoro", "Stopwatch", "Countdown", "World clocks"};
static const char *TK_ICONS[TK_COUNT] = {LV_SYMBOL_BELL, LV_SYMBOL_PLAY, LV_SYMBOL_DOWN, LV_SYMBOL_GPS};
static int timerKind = TK_POMODORO;
static uint32_t alertShownMs = 0;     // the finish card comes up by itself: presses this soon after it aren't for it
static const uint32_t ALERT_GUARD_MS = 700;
static lv_obj_t *alertBtn = nullptr;  // its "Press to start" button
static bool touchPress = false;       // mainPress() came from a tap
static bool alertCloseOnly = false;   // the alert card (countdown, low battery) just closes on Knob 4

// Stopwatch
static bool swRunning = false;
static uint32_t swStart = 0, swAccum = 0, swLastLap = 0;   // swLastLap: elapsed time at the last lap
static const int SW_LAPS_SHOWN = 3;
static uint32_t swLaps[SW_LAPS_SHOWN];   // newest first
static int swLapCount = 0;

static uint32_t swElapsed() { return swAccum + (swRunning ? millis() - swStart : 0); }

static void swStartPause() {
    if (swRunning) swAccum += millis() - swStart;
    else swStart = millis();
    swRunning = !swRunning;
}

static void swLap() {
    if (!swRunning) return;
    uint32_t e = swElapsed();
    for (int i = SW_LAPS_SHOWN - 1; i > 0; i--) swLaps[i] = swLaps[i - 1];
    swLaps[0] = e - swLastLap;
    swLastLap = e;
    swLapCount++;
}

static void swReset() {
    swRunning = false;
    swAccum = swLastLap = 0;
    swLapCount = 0;
}

// "12:34" and ".5", or "1:02:03" past an hour
static void swText(char *big, size_t n, char *tenth, size_t m, uint32_t ms) {
    uint32_t s = ms / 1000;
    if (s >= 3600) snprintf(big, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    else snprintf(big, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    if (tenth) snprintf(tenth, m, ".%u", (unsigned)(ms / 100 % 10));
}

// Countdown
static const int CD_CHOICES[] = {1, 3, 5, 10, 15, 30};
static int cdMin = 10;
static bool cdRunning = false;
static uint32_t cdEnd = 0, cdLeft = 0;   // cdLeft: ms left while paused; 0 = not started

static uint32_t cdRemaining() {
    if (cdRunning) {
        int32_t l = (int32_t)(cdEnd - millis());
        return l > 0 ? (uint32_t)l : 0;
    }
    return cdLeft ? cdLeft : (uint32_t)cdMin * 60000UL;
}

static bool cdActive() { return cdRunning || cdLeft > 0; }

static void cdStartPause() {
    if (cdRunning) {
        cdLeft = cdRemaining();
        if (!cdLeft) cdLeft = 1;
        cdRunning = false;
    } else {
        cdEnd = millis() + cdRemaining();
        cdRunning = true;
    }
}

static void cdReset() {
    cdRunning = false;
    cdLeft = 0;
}

static void msText(char *buf, size_t n, uint32_t ms) {   // rounded up, so it never shows 0:00 early
    uint32_t s = (ms + 999) / 1000;
    if (s >= 3600) snprintf(buf, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    else snprintf(buf, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

// World clocks: as many as the user picks (up to WORLD_MAX) besides the deck's own city
static const int WORLD_MAX = 8;
struct WorldClock { int country = -1, city = -1; };
static WorldClock world[WORLD_MAX];
static int worldCount = 3;
static int worldSlot = 0;           // the slot being changed in Settings

// Lock screen: one clock, or two (the deck's city and a second one), in one of two layouts
static int lockClocks = 1;
static WorldClock lock2;
enum { LAYOUT_SIDE, LAYOUT_STACK };
static int lockLayout = LAYOUT_SIDE;

// What the country and city lists are choosing
enum PickTarget { PICK_REGION, PICK_WORLD, PICK_LOCK2 };
static PickTarget pickTarget = PICK_REGION;
static WorldClock *pickSlot() { return pickTarget == PICK_WORLD ? &world[worldSlot] : pickTarget == PICK_LOCK2 ? &lock2 : nullptr; }
static const char *clockCity(const WorldClock &w) { return w.country >= 0 ? regionCountry(w.country).cities[w.city].name : ""; }

// The small timer pill on other pages and the lock screen: Pomodoro first, then countdown, then stopwatch
enum { PILL_NONE, PILL_POMO, PILL_CD, PILL_SW };

// ---- Robot face on the lock screen ----
static const uint32_t ROBOT_SHOW_MS = 9000, ROBOT_SHOW_SHORT_MS = 6000;
static const char *ROBOT_CHOICES[] = {"Very often", "Often", "Sometimes", "Rarely", "Off"};
static const char *ROBOT_CHOICE_HINTS[] = {"a few times a minute", "about every 2 min", "about every 5 min", "about every 15 min", ""};
// Random gap after a face closes, between these two (0 = never)
static const uint32_t ROBOT_GAP_MIN_MS[] = {6000, 84000, 210000, 630000, 0};
static const uint32_t ROBOT_GAP_MAX_MS[] = {20000, 156000, 390000, 1170000, 0};
static const int ROBOT_VERY_OFTEN = 0;
static int robotFreq = 2;   // Sometimes

// Night sleep: during these hours the locked screen shows the robot asleep instead of the clock
static const struct { const char *name; int8_t from, to; } SLEEP_CHOICES[] = {
    {"Off", -1, -1}, {"10 PM - 6 AM", 22, 6}, {"11 PM - 6 AM", 23, 6}, {"11 PM - 7 AM", 23, 7}, {"12 AM - 8 AM", 0, 8},
};
static int sleepChoice = 2;
static bool forceNight = false;   // serial 'n', for testing in the daytime
static bool sleepShown = false;   // the lock screen is showing the sleeping robot
static lv_obj_t *wSleepLine, *wSleepAmPm, *wSleepDate, *wSleepInfo, *wSleepBatt;   // the night screen
static uint32_t sleepInfoKey = 0;   // what the info line shows now; redrawn when this changes
static lv_obj_t *wLock2Time, *wLock2AmPm, *wLock2Day, *wLock1Time, *wLock1AmPm;   // two clocks on the lock screen
static uint32_t robotShowMs();
static void startSound(int i);
static Robot *lockRobot = nullptr, *alertRobot = nullptr;
static bool robotShowing = false;
static RobotExpr robotExpr = RB_NEUTRAL;
static uint32_t nextRobotAt = 0;   // 0 = none scheduled
static int robotTest = -1;         // serial 'b' steps through every expression

// Keys and Knobs 1-3 act as a USB keyboard; their actions live in hal/usb_hid.cpp.
// Sounds are placeholders until the PC app exists.
static const int SOUND_COUNT = 12;
// Names and lengths come from the PC app's sounds (companion/PROTOCOL.md, phase 3); these until then
static char SOUND_NAMES[14][16] = {"Airhorn", "Laugh", "Drums", "Bell", "Win", "Fail", "Intro", "Crowd", "Boo", "Ding", "Rimshot", "Outro", "", ""};
const char *appSoundName(int i) { return (i >= 0 && i < 12) ? SOUND_NAMES[i] : ""; }
static float SOUND_SECONDS[14] = {3, 2, 2, 1, 4, 3, 8, 5, 2, 1, 1, 8, 0, 0};
static bool soundsFromPc = false;      // names and lengths came from the PC
static char soundNote[64] = "";        // a short message on the Sounds page ("No file on the PC for Bell")
static uint32_t soundNoteUntil = 0;

static int playing = -1;
static uint32_t playStart = 0;

// Sound pictures: one per sound, from the PC app (110 x 90 RGB565, little-endian, row by row).
// Kept in LittleFS (/sp<i>.bin: 12-byte id, then the pixels) and in PSRAM while the deck runs.
static const int SPIC_W = 110, SPIC_H = 90, SPIC_BYTES = SPIC_W * SPIC_H * 2, SPIC_CHUNK = 675;
static uint8_t *sndPic[12];
static char sndPicId[12][12];
static char sndPicWant[12][12];        // the id the PC says each sound's picture has ("0": none, "": not told)
static lv_image_dsc_t sndPicDsc[12];
static uint8_t *spIn = nullptr;        // a picture arriving
static int spInSlot = -1, spInChunks = 0;
static char spInId[12] = "";
static uint64_t spInGot = 0;
static uint32_t spAskedAt = 0;

// PC stats, from the companion app (companion/PROTOCOL.md). -1 = the PC can't read it.
struct Stats {
    float cpu = 0, gpu = 0, ram = 0, cpuTemp = -1, gpuTemp = -1, down = 0, up = 0;
    float ramUsed = -1, ramTotal = -1, cpuMhz = -1, gpuMhz = -1, cpuW = -1, gpuW = -1, vramUsed = -1, vramTotal = -1;
    char cpuName[48] = "", gpuName[48] = "", cpuShort[24] = "", gpuShort[24] = "";
    float ramMts = -1;        // the RAM's speed, MT/s
    char ramType[12] = "";    // "DDR5"
    // A game drawing on the PC (PresentMon, through the PC app); gameFps < 0: none
    float gameFps = -1, gameFt = -1, gameLow = -1, gameAvg = -1, gameHz = -1;
    char gameName[44] = "";
};
static Stats stats;
static uint32_t pcLastMs = 0;   // when the last line from the PC app arrived (0 = never)

// Knobs 1-3 as the PC app set them; the built-in jobs when it isn't connected
static KnobTurnFn pcKnobTurn[3] = {KT_VOLUME, KT_SCROLL, KT_ZOOM};
static KnobPressFn pcKnobPress[3] = {KPF_MUTE, KPF_MIDDLE, KPF_ZOOMRESET};
static char pcKnobLabel[3][24] = {"", "", ""};
static bool pcKnobsSet = false;

// Keys for the app in front: the set's name while one is on ("" = the usual keys)
static char keysProfile[24] = "";
static bool keysProfileIncoming = false;
static char keysProfileNext[24] = "";

// Now playing on the PC (companion/PROTOCOL.md, phase 2)
struct Music {
    bool known = false, playing = false;
    int pos = 0, dur = 0;            // seconds, pos as of `at`
    uint32_t at = 0;                 // millis() when the last 'm' line arrived
    char coverId[12] = "0";          // the cover the PC says goes with this track ("0": none)
    char app[24] = "", title[64] = "", artist[48] = "", album[48] = "";
};
static Music music;
static bool musicDirty = false;      // the shown track changed: redraw what shows it
static bool musicOnSoundsOn = true, musicOnLockOn = true;   // where the PC app wants it shown
static uint32_t musicPlayedMs = 0;   // the last time the PC said the music was playing
static bool micKnown = false, micMuted = false;   // the PC's default microphone ('mic=' in the stats line)
static int heldNotes = 0;            // notifications the PC app holds while a game is in front
static bool notifyOn = true, notifyNight = false;   // from the PC app ('@nopt'), kept in flash
static int calRemindMin = 10;        // calendar reminders this many minutes before (0: off)

// The notification hub: the latest notifications, newest first, kept in flash (/notes.bin) so
// they're still there after a restart. Home shows the newest two; the hub lists them all.
struct NoteItem {
    char kind[4];      // "app", "dl", "cal", "ok", "warn"
    char app[32];
    char title[64];
    char body[96];
    uint32_t at;       // when it came (seconds since 1970; 0 if the clock wasn't set)
    uint8_t unread;
};
static const int NOTES_MAX = 20;
static NoteItem *notes = nullptr;    // in PSRAM
static int noteCount = 0, noteSel = 0;
enum { NC_NO, NC_PICKED, NC_SURE };
static int noteClr = NC_NO;         // the list's Clear all button: highlighted, asking once more
static uint32_t noteOpenAt = 0;     // a double press opens one without clearing it
static char pcVersion[16] = "";      // the PC app's version ('@pcinfo')
static int notesUnread();
static void notesSave();
static void noteAgo(char *b, size_t n, uint32_t at);
static uint32_t noteTone(const char *kind);
static lv_obj_t *noteBadge(lv_obj_t *parent, int x, int y, int size, const char *kind, const char *app);
static const char *buildId();

// Scheduled keys: the deck presses them at set times on its own clock. The PC app edits the list
// ('@sk' lines, then '@ske'); the deck keeps it in flash and runs it with the PC app closed.
struct SchedKey {
    uint8_t on, h, m, days, cd, kind, mods;   // days: bit 0 Monday .. bit 6 Sunday; cd: 5 s countdown first
    int8_t key;                               // one of the deck's keys (0-13), or -1: the action below
    uint16_t code;
    char name[24];
    char text[41];
};
static const int SCHED_MAX = 8;
static SchedKey sched[SCHED_MAX];
static int schedCount = 0;
static SchedKey schedIn[SCHED_MAX];   // a list arriving from the PC app
static SchedKey schedTry;             // "Try now" from the PC app
static int schedPending = -1;         // counting down to this one (-1: none)
static uint32_t schedRunAt = 0;
static lv_obj_t *schedCard = nullptr, *schedCountLabel = nullptr, *schedRing = nullptr;

// Reminders (stretch, drink water, ...): every so often between two times of day, or once a day at a
// set time, each with a note. The PC app edits the list ('@rm' lines, then '@rme'); the deck keeps it
// in flash and runs it on its own clock.
struct Remind {
    uint8_t on, icon, daily, days;   // icon: a RemindIcon; daily: once a day at `from`; days: bit 0 Monday
    uint16_t every, from, to;        // minutes; from and to are minutes of the day
    char name[24];
    char note[101];
};
static const int REMIND_MAX = 8, REMIND_TRY = REMIND_MAX;   // the extra one is "Try it" from the PC app
static const int REMIND_SNOOZE_MIN = 10;
static const uint32_t REMIND_WAIT_MS = 120000;   // no answer for this long: it goes to the notifications
static Remind *reminds = nullptr, *remindIn = nullptr;   // in PSRAM: the list, and one arriving
static int remindCount = 0;
static struct {
    uint32_t day, pausedDay;         // which day the counts are for, and which day is paused (dayStamp)
    uint32_t next[REMIND_MAX];       // when each is due (seconds since 1970)
    uint16_t done[REMIND_MAX];       // Done presses today
} remindSt;
static int remindUp = -1;            // the one waiting for an answer (-1: none)
static bool remindBig = false;       // as the big card (else the small one, during a game)
static int remindSel = 0;            // the big card's highlighted button: Done, In 10 min, Skip
static uint32_t remindShownMs = 0, remindDueAt = 0;
static lv_obj_t *remindCard = nullptr, *remindBtn[3];
static void remindAct(int what);
static void remindMark();
static void remindToggle(int row);
static bool remindPaused();
static void remindWhen(const Remind &e, char *b, size_t n);
static void remindAt(char *b, size_t n, uint32_t at);
static void remindNextText(char *b, size_t n);
static lv_obj_t *remindIconAt(lv_obj_t *parent, int icon, int size, uint32_t color, int x, int y);
static lv_obj_t *frontCard = nullptr;   // "Switched to ..." (a newer one may replace it)
static void schedDaysText(char *b, size_t n, int d);
static void schedNextText(char *b, size_t n);
static const int COVER_PX = 120;
static uint8_t *coverPixels = nullptr, *coverIncoming = nullptr;   // RGB565, in PSRAM
static lv_image_dsc_t coverDsc;
static char coverShown[12] = "";     // id of the cover in coverPixels ("" = none)
static char coverInId[12] = "";
static int coverInChunks = 0;
static uint64_t coverInGot = 0;      // one bit per chunk received
static uint32_t coverAskedAt = 0;
static bool pcConnected() { return pcLastMs && millis() - pcLastMs < 4000; }

// ---- From anywhere: the PC app on USB, else through the internet relay (net/remote.cpp) ----
static uint32_t pcUsbMs = 0;          // the last '@' line that came over USB
static bool lineFromRemote = false;   // the line being handled came through the relay
static bool usbPcAlive() { return pcUsbMs && millis() - pcUsbMs < 4000; }
// The relay carries the PC app's lines: not on USB, and the relay is connected
static bool remoteLinkActive() {
    RemoteState r = remoteState();
    return !usbPcAlive() && (r == RS_RELAY_UP || r == RS_CONNECTED);
}
static void pcSendLine(const char *line) {
    Serial.print(line);
    if (remoteLinkActive()) {
        char b[600];
        strlcpy(b, line, sizeof(b));
        size_t n = strlen(b);
        while (n && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = 0;
        remoteSend(b);
    }
}
static void pcPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void pcPrintf(const char *fmt, ...) {
    char b[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    pcSendLine(b);
}
static const int HISTORY = 60;
static uint8_t cpuHistory[HISTORY], gpuHistory[HISTORY];
static uint16_t fpsHistory[HISTORY];   // the game's frame rate, one point a second

static float batteryVolts = 0;

// Widgets that get refreshed without rebuilding the page
static lv_obj_t *scr;
static bool clockSecs = false, clockAmLow = false;   // the clock block: with seconds; AM/PM on the date's line
static lv_obj_t *wClock, *wClockAmPm, *wDate, *wStatusClock, *wStatusWifi, *wBattery;
static lv_obj_t *wCpuVal, *wGpuVal, *wRamVal, *wCpuSub, *wGpuSub, *wRamBar, *wCpuBar, *wGpuBar;
static lv_obj_t *wCpuArc, *wGpuArc, *wNetDown, *wNetUp, *wRamText;
static lv_obj_t *wCpuPow, *wGpuClk, *wGpuPow, *wGpuVramVal, *wRamArc, *wRamName, *wRamSpeed, *wRamFree, *wGameCardLow, *wGameCardFt;
static lv_obj_t *wGameFps, *wGameFpsUnit, *wGameName, *wGameArc, *wGameHz, *wGameFt, *wGameLow, *wGameAvg, *wGameGpu, *wFpsChart;
static lv_chart_series_t *wFpsSeries;
static lv_obj_t *wChart;
static lv_chart_series_t *wCpuSeries, *wGpuSeries;
static lv_obj_t *wPlayName, *wPlayBar, *wPlayTime;
static lv_obj_t *wWifiStatus, *wKeysStatus, *wPairStatus, *wStatusBt, *wStatusPc, *wStatusMic, *wStatusNotes;
static lv_obj_t *wMusicBar, *wMusicPos, *wStatusKeys;
static lv_obj_t *wCpuName, *wGpuName, *wGpuVram, *wCpuExtra, *wGpuExtra, *wLegendCpu, *wLegendGpu, *wLegendCpuBox, *wLegendGpuBox, *wFocusName;
static lv_obj_t *wTimerPill, *wTimerPillText, *wTimerTime, *wTimerBar, *wTimerTenth, *wTimerSide;
static int lockPillY = 0;
static lv_obj_t *alertLayer;

static lv_obj_t *overlay;          // knob readout or page switcher
static Robot *overlayRobot = nullptr;   // the robot glancing at the knob in the readout
static int overlayKnob = -1;            // which knob the readout is showing (-1: not a readout)
static lv_obj_t *wKnobAction;
static lv_obj_t *toastLayer = nullptr;  // "Bluetooth connected", along the top
static Robot *toastRobot = nullptr;
static uint32_t toastUntil = 0;
static const uint32_t TOAST_MS = 3500;
// Low battery: the worried robot comes up once at 10%, and again only after charging past 20%
static const int LOW_BATT_PCT = 10, LOW_BATT_REARM_PCT = 20;
static bool lowBattArmed = true;
static int fakeBattPct = -1;   // serial 'L', for testing without draining the cell
static uint32_t overlayUntil = 0;
static lv_obj_t *controlsLayer;

// ---- Widget helpers ----

static lv_color_t col(uint32_t c) { return lv_color_hex(c); }

// Frosted glass: this page's background is the wallpaper, and its cards are painted into that picture
static bool glassy = false;
static int fontChoice = -1;           // Settings, Font: -1 the theme's own
static char wallChoice[12] = "soft";  // Settings, Wallpaper: a glassId()
static int cardOpacity = 40;          // Settings, Card opacity: 0 to 100 in tens, for the Frosted glass theme
static int cardFog = 100;             // Settings, Fog: 0 (sharp) to 100 in tens, how blurred the wallpaper is behind them

// A small shape on the glass (pills): dark and see-through, with a light edge
static void seeThrough(lv_obj_t *o) {
    if (!glassy) return;
    lv_obj_set_style_bg_color(o, col(theme().bg), 0);
    lv_obj_set_style_bg_opa(o, 130, 0);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, 61, 0);
    lv_obj_set_style_border_width(o, 1, 0);
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius = 8) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, col(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    // On glass, tracks, dots and buttons are a little white instead of a solid colour
    if (themeIsGlass() && parent != lv_layer_top() && (color == theme().line || color == theme().bg)) {
        lv_obj_set_style_bg_color(o, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(o, color == theme().line ? 56 : 28, 0);
    }
    return o;
}

static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, bool highlighted = false) {
    lv_obj_t *o = box(parent, x, y, w, h, theme().surface);
    if (glassy && parent == scr) {   // pop-ups are on lv_layer_top() and stay solid
        glassPane(x, y, w, h, h <= 50 ? 10 : 14, highlighted);
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
        return o;
    }
    if (highlighted) {
        lv_obj_set_style_border_color(o, col(theme().accent), 0);
        lv_obj_set_style_border_width(o, 3, 0);
    }
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_align_t align, int x, int y, const char *s) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col(color), 0);
    lv_label_set_text(l, s);
    lv_obj_align(l, align, x, y);
    return l;
}

// One line, cut with "..." when too long. LVGL only cuts a label whose height is fixed: with
// its height left to the text, a long line wraps onto a second one over whatever is below.
static void oneLine(lv_obj_t *l) {
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
}

static int textWidth(const lv_font_t *f, const char *s) { return lv_text_get_width(s, strlen(s), f, 0); }

// The first of the texts that fits in w on one line (the last one, cut, when none does)
static void setFitted(lv_obj_t *l, int w, std::initializer_list<const char *> texts) {
    const lv_font_t *f = lv_obj_get_style_text_font(l, LV_PART_MAIN);
    const char *pick = nullptr;
    for (const char *t : texts) {
        pick = t;
        if (textWidth(f, t) <= w) break;
    }
    lv_label_set_text(l, pick ? pick : "");
}

// Items the highlighter moves between on Monitor
enum { MON_CPU, MON_GPU, MON_RAM, MON_NET, MON_FPS, MON_COUNT };

// ---- Touch targets: what a tap on each part of the screen does. Built with the screen and
// cleared with it, so they always match what's drawn. ----
enum TouchKind : uint8_t {
    TT_SEL,        // highlight item idx and press Knob 4 (a page's stops, Settings rows)
    TT_LIST,       // pick row idx of the open list
    TT_SOUND,      // play sound idx
    TT_PRESS,      // press Knob 4
    TT_BACK,       // hold Knob 4 (back)
    TT_FORECAST,   // Home's weather: open the forecast
    TT_MEDIA,      // music button idx: 0 previous, 1 play/pause, 2 next (also on the lock screen)
    TT_SONG,       // Home's song line: open Sounds
    TT_NOTES,      // open the notification hub (Home's card, the bell in the status bar)
    TT_NOTE,       // open notification idx in the hub
    TT_NOTES_CLEAR,
    TT_NOTE_DEL,   // clear the one that's open
};
struct TouchTarget { lv_obj_t *obj; int16_t x, y, w, h; TouchKind kind; int16_t idx; };
static const int TOUCH_TARGETS_MAX = 40;
static TouchTarget touchTargets[TOUCH_TARGETS_MAX];
static int touchTargetCount = 0;
static int touchFirst = -1;   // first row a finger scrolled a list to (-1: follow the highlight)

static void tapTarget(lv_obj_t *o, TouchKind k, int idx = 0) {
    if (o && touchTargetCount < TOUCH_TARGETS_MAX) touchTargets[touchTargetCount++] = {o, 0, 0, 0, 0, k, (int16_t)idx};
}
static void tapArea(int x, int y, int w, int h, TouchKind k, int idx = 0) {
    if (touchTargetCount < TOUCH_TARGETS_MAX) touchTargets[touchTargetCount++] = {nullptr, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, k, (int16_t)idx};
}

// ---- Stops: what Knob 4's highlighter moves between on a page made of blocks, in the blocks'
// reading order. `sel` is an index into this list (on Settings: a row). ----
enum StopKind : uint8_t {
    ST_MON,        // a part's detail view (MON_*)
    ST_SOUND,      // a sound tile
    ST_TIMER,      // the Timer card's title (0) or control idx
    ST_TPAGE,      // the small timer block: open the Timer page
    ST_NOTES,      // open the notification hub
    ST_FORECAST,   // open the forecast
};
struct Stop { StopKind kind; uint8_t idx; };
static const int STOPS_MAX = 40;
static Stop stops[STOPS_MAX];
static int stopCount = 0;
static int focusItem = MON_CPU;   // the part MODE_FOCUS shows

static int stopIndex(StopKind k, int idx = 0) {
    for (int i = 0; i < stopCount; i++) if (stops[i].kind == k && stops[i].idx == idx) return i;
    return -1;
}
static bool stopOn(StopKind k, int idx = 0) { return mode == MODE_HIGHLIGHT && sel >= 0 && sel == stopIndex(k, idx); }
static void tapStop(lv_obj_t *o, StopKind k, int idx = 0) {
    int i = stopIndex(k, idx);
    if (i >= 0) tapTarget(o, TT_SEL, i);
}

// The page on screen has this block (and is showing its blocks, not a list or a detail view)
static bool shows(int kind) { return !locked && layoutHas(page, kind) && (mode == MODE_NONE || mode == MODE_HIGHLIGHT); }

static lv_obj_t *bar(lv_obj_t *parent, int x, int y, int w, int h, int value, lv_color_t color) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_bar_set_range(b, 0, 100);
    lv_bar_set_value(b, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, themeIsGlass() ? lv_color_white() : col(theme().line), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, themeIsGlass() ? 56 : LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, h / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, color, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, h / 2, LV_PART_INDICATOR);
    return b;
}

static lv_obj_t *arc(lv_obj_t *parent, int x, int y, int size, int width, int value, lv_color_t color) {
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
    lv_obj_set_pos(a, x, y);
    lv_obj_set_size(a, size, size);
    lv_obj_set_style_pad_all(a, 0, 0);
    lv_arc_set_range(a, 0, 100);
    lv_arc_set_bg_angles(a, 135, 45);
    lv_arc_set_rotation(a, 0);
    lv_arc_set_value(a, value);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, themeIsGlass() ? lv_color_white() : col(theme().line), LV_PART_MAIN);
    if (themeIsGlass()) lv_obj_set_style_arc_opa(a, 56, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, color, LV_PART_INDICATOR);
    return a;
}

// One tinted layer of a weather icon (A8 image)
static lv_obj_t *tinted(lv_obj_t *parent, const lv_image_dsc_t *img, uint32_t color, int x, int y) {
    if (!img) return nullptr;
    lv_obj_t *o = lv_image_create(parent);
    lv_image_set_src(o, img);
    lv_obj_set_style_image_recolor(o, col(color), 0);
    lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_pos(o, x, y);
    return o;
}

static void weatherIconAt(lv_obj_t *parent, WeatherKind k, int size, int x, int y) {
    const wx_icon_t &ic = WX_ICONS[k];
    uint32_t acc = (k == WX_SUNNY || k == WX_PARTLY || k == WX_STORM) ? SUN_COLOR : WATER_COLOR;
    tinted(parent, size >= 56 ? ic.main56 : size >= 40 ? ic.main40 : ic.main32, theme().ink, x, y);
    tinted(parent, size >= 56 ? ic.acc56 : size >= 40 ? ic.acc40 : ic.acc32, acc, x, y);
}

static void weatherIcon(lv_obj_t *parent, WeatherKind k, bool large, int x, int y) { weatherIconAt(parent, k, large ? 56 : 40, x, y); }

static void setArc(lv_obj_t *a, int value, lv_color_t color) {
    if (!a) return;
    lv_arc_set_value(a, value);
    lv_obj_set_style_arc_color(a, color, LV_PART_INDICATOR);
}

static void setText(lv_obj_t *l, lv_color_t color, const char *fmt, float v) {
    if (!l) return;
    if (v < 0) {   // not known: no PC app, or the PC can't read this one
        lv_label_set_text(l, "--");
        lv_obj_set_style_text_color(l, col(theme().muted), 0);
        return;
    }
    lv_label_set_text_fmt(l, fmt, (int)lroundf(v));
    lv_obj_set_style_text_color(l, color, 0);
}

// ---- Region, time and battery ----

static const City &city() { return regionCountry(regionCountryIdx).cities[regionCityIdx]; }

// Internet time. The SNTP client keeps the clock in UTC and resyncs by itself, so it is started
// once and never restarted; a region change only switches the time zone. It is started on
// lwIP's own thread: calling sntp_init/sntp_stop from the main loop (as configTzTime does) races
// that thread over lwIP's timer list and could leave the loop spinning there for good.
static void sntpStartOnLwip(void *) {
    if (sntp_enabled()) return;
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, (char *)"pool.ntp.org");
    sntp_setservername(1, (char *)"time.google.com");
    sntp_init();
}

static void startInternetTime() {
    static bool asked = false;
    if (asked) return;
    asked = tcpip_callback(sntpStartOnLwip, nullptr) == ERR_OK;
}

// Sets the process time zone without leaking: newlib's setenv keeps a new copy (and drops the
// old one) whenever a value is longer than the one before, and the world clocks switch zones
// often. So TZ is set once to a long placeholder and later zones are written into that space.
static const size_t TZ_CAP = 63;
static void setTz(const char *tz) {
    static char *buf = nullptr;
    if (!buf) {
        char pad[TZ_CAP + 1];
        memset(pad, 'U', TZ_CAP);
        pad[TZ_CAP] = 0;
        setenv("TZ", pad, 1);
        buf = getenv("TZ");   // the value inside the environment entry, TZ_CAP characters long
    }
    strlcpy(buf, tz, TZ_CAP + 1);
    tzset();
}

static void applyRegion() {
    setTz(city().tz);
    weatherSetLocation(city().lat, city().lon, useFahrenheit);
}

static void setBuildTime() {
    // No RTC on the board. Until Wi-Fi sets it, count from the build time (read as local time).
    struct tm t = {};
    static const char *MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mon[4] = {};
    int day, year, h, m, s;
    sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
    sscanf(__TIME__, "%d:%d:%d", &h, &m, &s);
    t.tm_year = year - 1900;
    t.tm_mon = (strstr(MONTHS, mon) - MONTHS) / 3;
    t.tm_mday = day;
    t.tm_hour = h;
    t.tm_min = m;
    t.tm_sec = s;
    t.tm_isdst = -1;
    struct timeval tv = {mktime(&t), 0};
    settimeofday(&tv, nullptr);
}

static void clockText(char *hm, size_t n, bool &pm, struct tm &t) {
    time_t now = time(nullptr);
    localtime_r(&now, &t);
    int h = t.tm_hour % 12;
    if (h == 0) h = 12;
    pm = t.tm_hour >= 12;
    snprintf(hm, n, "%d:%02d", h, t.tm_min);
}

static void readBattery() {
    if (fakeBattPct >= 0) {
        batteryVolts = 3.3f + 0.9f * fakeBattPct / 100.0f + 0.004f;
        return;
    }
    uint32_t mv = analogReadMilliVolts(PIN_VBAT_ADC) * 2;   // 100k/100k divider
    batteryVolts = mv / 1000.0f;
}

static int batteryPercent() {
    int p = (int)((batteryVolts - 3.3f) / (4.2f - 3.3f) * 100.0f);
    return constrain(p, 0, 100);
}

static void batteryText(char *buf, size_t n) {
    if (batteryVolts < 2.5f) snprintf(buf, n, LV_SYMBOL_USB);   // no cell connected
    else snprintf(buf, n, LV_SYMBOL_BATTERY_3 " %d%%", batteryPercent());
}

// ---- Building pages ----

static void clearRefs() {
    touchTargetCount = 0;
    wClock = wClockAmPm = wDate = wStatusClock = wStatusWifi = wBattery = nullptr;
    wCpuVal = wGpuVal = wRamVal = wCpuSub = wGpuSub = wRamBar = wCpuBar = wGpuBar = nullptr;
    wCpuArc = wGpuArc = wNetDown = wNetUp = wRamText = nullptr;
    wCpuPow = wGpuClk = wGpuPow = wGpuVramVal = wRamArc = wRamName = wRamSpeed = wRamFree = wGameCardLow = wGameCardFt = nullptr;
    wGameFps = wGameFpsUnit = wGameName = wGameArc = wGameHz = wGameFt = wGameLow = wGameAvg = wGameGpu = wFpsChart = nullptr;
    wFpsSeries = nullptr;
    wChart = nullptr;
    wCpuSeries = wGpuSeries = nullptr;
    wPlayName = wPlayBar = wPlayTime = nullptr;
    wWifiStatus = nullptr;
    wKeysStatus = wPairStatus = wStatusBt = wStatusPc = wStatusMic = wStatusNotes = nullptr;
    wMusicBar = wMusicPos = wStatusKeys = nullptr;
    wCpuName = wGpuName = wGpuVram = wCpuExtra = wGpuExtra = wLegendCpu = wLegendGpu = wLegendCpuBox = wLegendGpuBox = wFocusName = nullptr;
    wSleepLine = wSleepAmPm = wSleepDate = wSleepInfo = wSleepBatt = nullptr;
    wLock1Time = wLock1AmPm = wLock2Time = wLock2AmPm = wLock2Day = nullptr;
    wTimerPill = wTimerPillText = wTimerTime = wTimerBar = wTimerTenth = wTimerSide = nullptr;
}

static uint32_t phaseColor(TimerPhase p) { return p == PH_FOCUS ? TOMATO : theme().ok; }

static int pillKind() {
    if (timerActive()) return PILL_POMO;
    if (cdActive()) return PILL_CD;
    if (swRunning) return PILL_SW;
    return PILL_NONE;
}

// Small "time left" pill shown on other pages while a timer runs
static void timerPill(lv_obj_t *parent, const lv_font_t *font, int h) {
    int k = pillKind();
    if (k == PILL_NONE) return;
    uint32_t dot = k == PILL_POMO ? phaseColor(phase) : k == PILL_CD ? theme().warn : theme().accent;
    wTimerPill = box(parent, 0, 0, 80, h, theme().surface, h / 2);
    seeThrough(wTimerPill);
    box(wTimerPill, 10, (h - 10) / 2, 10, 10, dot, 5);
    wTimerPillText = text(wTimerPill, font, theme().ink, LV_ALIGN_LEFT_MID, 26, 0, "");
}

// sub: a muted word after the title. dots/activeDot: draw these dots instead of the page dots.
// A small globe, drawn from boxes (the fonts have none): the PC is reached over the internet
static lv_obj_t *globeIcon(lv_obj_t *parent, uint32_t color) {
    lv_obj_t *g = box(parent, 0, 0, 16, 16, 0, 8);
    lv_obj_set_style_bg_opa(g, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(g, col(color), 0);
    lv_obj_set_style_border_width(g, 2, 0);
    lv_obj_t *m = box(g, 4, 0, 8, 16, 0, 4);   // the meridian
    lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(m, col(color), 0);
    lv_obj_set_style_border_width(m, 1, 0);
    box(g, 0, 7, 16, 2, color, 0);             // the equator
    return g;
}

static bool musicActive();
static lv_obj_t *coverImage(lv_obj_t *parent, int x, int y, int size);

// A small rounded label for the status bar ("Mic off", the held-notifications count)
static lv_obj_t *statusPill(const char *s, uint32_t fg, uint32_t bg) {
    lv_obj_t *p = box(scr, 0, 6, 10, 22, bg, 11);
    lv_obj_t *l = text(p, F14, fg, LV_ALIGN_LEFT_MID, 8, 0, s);
    lv_obj_update_layout(l);
    lv_obj_set_width(p, lv_obj_get_width(l) + 16);
    return p;
}

static void statusBar(const char *title, bool showClock, const char *sub = nullptr, int dots = 0, int activeDot = 0) {
    const ThemeColors &th = theme();
    // Lists and the other screens a Knob 4 hold leaves get a Back button for touch, before the title
    int tx = 8;
    if (touchActive() && !locked && (mode == MODE_LIST || mode == MODE_WIFI || mode == MODE_KEYS || mode == MODE_PAIR || mode == MODE_FOCUS || mode == MODE_REMOTE ||
                                     mode == MODE_NOTES || mode == MODE_NOTE || mode == MODE_ABOUT)) {
        lv_obj_t *b = box(scr, 8, 3, 38, 28, th.bg, 14);
        lv_obj_set_style_border_color(b, col(th.line), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        text(b, F14, th.ink, LV_ALIGN_CENTER, 0, 0, LV_SYMBOL_LEFT);
        tapArea(0, 0, 60, 36, TT_BACK);
        tx = 54;
    }
    lv_obj_t *t = text(scr, F20, th.ink, LV_ALIGN_TOP_LEFT, tx, 6, title);
    lv_obj_update_layout(t);
    int x = tx + lv_obj_get_width(t) + 12;
    if (sub) {
        lv_obj_t *st = text(scr, F14, th.muted, LV_ALIGN_TOP_LEFT, x - 4, 10, sub);
        lv_obj_update_layout(st);
        x += lv_obj_get_width(st) + 6;
    }
    if (dots > 0) {
        for (int i = 0; i < dots; i++) box(scr, x + i * 12, 12, 8, 8, i == activeDot ? th.accent : th.line, 4);
    } else if (tx == 8 || x + PAGE_COUNT * 12 <= 240) {   // after a long list title they'd run into the clock
        for (int i = 0; i < PAGE_COUNT; i++) box(scr, x + i * 12, 12, 8, 8, pageInSlot(i) == page ? th.accent : th.line, 4);
        // Home: the song playing, after the page dots (a tap opens Sounds and its buttons)
        if (page == PAGE_HOME && mode == MODE_NONE && !layoutHas(PAGE_HOME, BK_SONG) && musicActive() && music.title[0]) {
            int px = x + PAGE_COUNT * 12 + 8;
            int maxW = keysProfile[0] ? 96 : 150;
            lv_obj_t *pill = box(scr, px, 4, 30, 24, th.surface, 12);
            seeThrough(pill);
            lv_obj_t *cv = coverImage(pill, 3, 3, 18);
            lv_obj_set_style_radius(cv, 9, 0);
            lv_obj_t *tl = text(pill, F14, th.ink, LV_ALIGN_LEFT_MID, 27, 0, music.title);
            oneLine(tl);
            lv_obj_set_width(tl, LV_MIN(textWidth(F14, music.title) + 1, maxW));
            lv_obj_update_layout(tl);
            lv_obj_set_width(pill, 27 + lv_obj_get_width(tl) + 10);
            tapTarget(pill, TT_SONG);
        }
    }
    char buf[24];
    batteryText(buf, sizeof(buf));
    wBattery = text(scr, F14, th.ink, LV_ALIGN_TOP_RIGHT, -8, 9, buf);
    wStatusWifi = text(scr, F14, wifiConnected() ? th.ink : th.muted, LV_ALIGN_TOP_RIGHT, -80, 9, LV_SYMBOL_WIFI);
    if (bleConnected()) wStatusBt = text(scr, F14, th.ink, LV_ALIGN_TOP_RIGHT, -100, 9, LV_SYMBOL_BLUETOOTH);
    // "PC": the companion app is connected (muted when it isn't)
    RemoteState rs = remoteState();
    if (!usbPcAlive() && (rs == RS_CONNECTED || rs == RS_RELAY_UP || rs == RS_ERROR)) {
        wStatusPc = globeIcon(scr, rs == RS_CONNECTED ? th.accent : th.high);   // blue: reached; red: not
        lv_obj_align(wStatusPc, LV_ALIGN_TOP_RIGHT, -130, 9);
    } else {
        wStatusPc = text(scr, F14, pcConnected() ? th.ink : th.muted, LV_ALIGN_TOP_RIGHT, -130, 9, "PC");
    }
    if (pcConnected() && micKnown && micMuted) wStatusMic = statusPill("Mic off", th.high, 0x4A1F22);
    int unread = notesUnread();
    if ((pcConnected() && heldNotes > 0) || (unread > 0 && mode != MODE_NOTES && mode != MODE_NOTE)) {
        char nb[16];   // held during a game (they come after it), else the hub's unread ones
        snprintf(nb, sizeof(nb), LV_SYMBOL_BELL " %d", pcConnected() && heldNotes > 0 ? heldNotes : unread);
        wStatusNotes = statusPill(nb, th.accent, 0x1F3A52);
        tapTarget(wStatusNotes, TT_NOTES);
    }
    if (keysProfile[0]) {   // keys for the app in front: its name, by the PC mark
        char kb[40];
        snprintf(kb, sizeof(kb), LV_SYMBOL_KEYBOARD " %s", keysProfile);
        wStatusKeys = text(scr, F14, th.accent, LV_ALIGN_TOP_RIGHT, -160, 9, kb);
        oneLine(wStatusKeys);
        lv_obj_update_layout(wStatusKeys);
        if (lv_obj_get_width(wStatusKeys) > 120) lv_obj_set_width(wStatusKeys, 120);
    }
    if (showClock) wStatusClock = text(scr, F14, th.muted, LV_ALIGN_TOP_RIGHT, -120, 9, "");
    if (page != PAGE_TIMER) timerPill(scr, F14, 22);
}


static void weatherBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *k = card(scr, x, y, w, h, stopOn(ST_FORECAST));
    tapStop(k, ST_FORECAST);
    WeatherData d = weatherGet();
    if (!d.valid) {
        text(k, F28, th.muted, LV_ALIGN_TOP_LEFT, 10, 10, LV_SYMBOL_WIFI);
        text(k, F40, th.muted, LV_ALIGN_TOP_RIGHT, -10, 6, "--" DEG);
        text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 62, wifiConnected() ? "Updating weather" : "No Wi-Fi");
        return;
    }
    char buf[48];
    weatherIconAt(k, weatherKind(d.code, d.day), 40, 8, 10);
    snprintf(buf, sizeof(buf), "%d" DEG, (int)lroundf(d.temp));
    text(k, textWidth(F40, buf) <= w - 66 ? F40 : F28, th.ink, LV_ALIGN_TOP_RIGHT, -10, 6, buf);
    auto line = [&](int ly, uint32_t c, const char *t) {
        lv_obj_t *l = text(k, F14, c, LV_ALIGN_TOP_LEFT, 10, ly, t);
        oneLine(l);
        lv_obj_set_width(l, w - 20);
    };
    line(62, th.ink, weatherName(d.code, d.day));
    snprintf(buf, sizeof(buf), "H %d" DEG "  L %d" DEG, (int)lroundf(d.hi), (int)lroundf(d.lo));
    line(83, th.muted, buf);
    line(104, th.muted, city().name);
}

// The time, the date under it; the widest size also has the seconds
static void clockBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *k = card(scr, x, y, w, h);
    clockSecs = w > 400;
    const char *widest = clockSecs ? "12:58:58" : "12:58";
    int am = textWidth(F20, "PM") + 8, room = w - 20;
    const lv_font_t *f = textWidth(D96, widest) + am <= room ? D96 : D64;
    clockAmLow = textWidth(f, widest) + am > room;   // no room beside the time: on the date's line
    int lh = lv_font_get_line_height(f), dh = lv_font_get_line_height(F20);
    int top = max(0, (h - 8 - lh - dh) / 2);
    wClock = text(k, f, th.ink, LV_ALIGN_TOP_LEFT, 10, top, "");
    wClockAmPm = text(k, F20, th.muted, LV_ALIGN_TOP_LEFT, 10, top, "");
    wDate = text(k, F20, th.muted, LV_ALIGN_BOTTOM_LEFT, 12, -8, "");
    oneLine(wDate);
    lv_obj_set_width(wDate, w - 24 - (clockAmLow ? am : 0));
}

// ---- Calendar card on Home ----

static void timeText(char *b, size_t n, time_t t, bool withAmPm = true) {
    struct tm x;
    localtime_r(&t, &x);
    int h = x.tm_hour % 12;
    if (withAmPm) snprintf(b, n, "%d:%02d %s", h ? h : 12, x.tm_min, x.tm_hour >= 12 ? "PM" : "AM");
    else snprintf(b, n, "%d:%02d", h ? h : 12, x.tm_min);
}

static void rangeText(char *b, size_t n, time_t s, time_t e) {
    struct tm a, z;
    localtime_r(&s, &a);
    localtime_r(&e, &z);
    char x[12], y[12];
    bool samePart = (a.tm_hour >= 12) == (z.tm_hour >= 12);
    timeText(x, sizeof(x), s, !samePart);
    timeText(y, sizeof(y), e);
    snprintf(b, n, "%s - %s", x, y);
}

static void inText(char *b, size_t n, long secs) {
    long m = (secs + 59) / 60;
    if (m < 60) snprintf(b, n, "%ld min", m < 1 ? 1 : m);
    else if (m % 60 == 0) snprintf(b, n, "%ld h", m / 60);
    else snprintf(b, n, "%ld h %ld min", m / 60, m % 60);
}

static int dayOffset(time_t t, time_t now) {   // 0 today, 1 tomorrow, -1 yesterday
    struct tm a, b;
    localtime_r(&t, &a);
    localtime_r(&now, &b);
    if (a.tm_year == b.tm_year) return a.tm_yday - b.tm_yday;
    return a.tm_year > b.tm_year ? 1 : -1;
}


// The newest notifications (a tap opens the hub)
static void notesBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *k = card(scr, x, y, w, h, stopOn(ST_NOTES));
    tapStop(k, ST_NOTES);
    int unread = notesUnread();
    bool small = h < 100;   // one row high: just the newest
    if (!small) {
        text(k, F14, unread ? th.accent : th.muted, LV_ALIGN_TOP_LEFT, 10, 8, LV_SYMBOL_BELL);
        text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 30, 8, "Notifications");
        if (unread) {
            char nb[12];
            snprintf(nb, sizeof(nb), "%d new", unread);
            lv_obj_t *p = box(k, 0, 6, 10, 18, th.accent, 9);
            lv_obj_t *l = text(p, F14, th.bg, LV_ALIGN_CENTER, 0, 0, nb);
            lv_obj_update_layout(l);
            lv_obj_set_width(p, lv_obj_get_width(l) + 14);
            lv_obj_align(p, LV_ALIGN_TOP_RIGHT, -8, 6);
        }
    }
    if (!noteCount) {
        if (small) {
            text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 8, LV_SYMBOL_BELL "  Notifications");
            text(k, F14, th.ink, LV_ALIGN_TOP_LEFT, 10, 34, "Nothing new");
            return;
        }
        text(k, F20, th.ink, LV_ALIGN_TOP_LEFT, 10, 44, "Nothing new");
        lv_obj_t *m = text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 72, "Notifications from the PC show here");
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, w - 28);
    }
    for (int i = 0; i < noteCount && i < (small ? 1 : 2); i++) {
        const NoteItem &n = notes[i];
        int ny = small ? 11 : 34 + i * 48;
        noteBadge(k, 8, ny + 4, 30, n.kind, n.app);
        char ago[12];
        noteAgo(ago, sizeof(ago), n.at);
        int agoW = textWidth(F14, ago);
        lv_obj_t *a = text(k, F14, n.unread ? noteTone(n.kind) : th.muted, LV_ALIGN_TOP_LEFT, 46, ny, n.app);
        oneLine(a);
        lv_obj_set_width(a, w - 46 - 8 - agoW - 8);
        text(k, F14, th.muted, LV_ALIGN_TOP_RIGHT, -8, ny, ago);
        lv_obj_t *t = text(k, F14, th.ink, LV_ALIGN_TOP_LEFT, 46, ny + 19, n.title[0] ? n.title : n.body);
        oneLine(t);
        lv_obj_set_width(t, w - 58);
    }
}

// The next event of the linked calendar (or how to link one)
static void calBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *k = card(scr, x, y, w, h);
    bool small = h < 100;   // one row high: a label line and one line of text
    auto brief = [&](const char *right, uint32_t rc, const char *t) {
        text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 8, LV_SYMBOL_BELL "  Calendar");
        if (right) text(k, F14, rc, LV_ALIGN_TOP_RIGHT, -10, 8, right);
        lv_obj_t *l = text(k, F14, th.ink, LV_ALIGN_TOP_LEFT, 10, 34, t);
        oneLine(l);
        lv_obj_set_width(l, w - 22);
    };
    if (!calLinked()) {
        if (small) {
            brief(nullptr, 0, "Link one: Settings, Calendar");
            return;
        }
        text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 8, LV_SYMBOL_BELL "  Calendar");
        text(k, F20, th.ink, LV_ALIGN_TOP_LEFT, 10, 44, "No calendar");
        lv_obj_t *m = text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 72, "Link one from your phone: Settings, Calendar");
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, w - 22);
        return;
    }
    static CalData cd;
    calGet(cd);
    time_t now = time(nullptr);
    char buf[80], when[40];
    int next = -1;
    for (int i = 0; i < cd.count; i++) {
        if (cd.ev[i].end > now && dayOffset(cd.ev[i].start, now) <= 0) { next = i; break; }
    }
    bool ongoing = next >= 0 && cd.ev[next].start <= now;
    long until = next >= 0 ? (long)(cd.ev[next].start - now) : 0;
    bool soon = next >= 0 && !ongoing && until <= 10 * 60;
    uint32_t c = soon ? th.warn : th.accent;
    if (soon) {
        lv_obj_set_style_border_color(k, col(th.warn), 0);
        lv_obj_set_style_border_width(k, 2, 0);
    }
    if (!small) text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 8, ongoing ? LV_SYMBOL_BELL "  Now" : LV_SYMBOL_BELL "  Calendar");
    if (cd.fetchedAt == 0) {
        if (small) {
            brief(nullptr, 0, cd.state == CAL_ERROR ? "Couldn't load" : wifiConnected() ? "Loading" : "Needs Wi-Fi");
            return;
        }
        text(k, F20, th.ink, LV_ALIGN_TOP_LEFT, 10, 44, cd.state == CAL_ERROR ? "Couldn't load" : wifiConnected() ? "Loading" : "Needs Wi-Fi");
        lv_obj_t *m = text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 72, cd.state == CAL_ERROR ? "Check the link: Settings, Calendar" : "Your next event shows here");
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, w - 22);
        return;
    }
    if (next < 0) {
        if (small) {
            brief(nullptr, 0, "Nothing more today");
            return;
        }
        text(k, F20, th.ink, LV_ALIGN_TOP_LEFT, 10, 44, "Nothing more today");
        int t = -1;
        for (int i = 0; i < cd.count; i++) if (dayOffset(cd.ev[i].start, now) == 1) { t = i; break; }
        if (t >= 0) {
            timeText(when, sizeof(when), cd.ev[t].start);
            snprintf(buf, sizeof(buf), "Tomorrow: %s, %s", cd.ev[t].title, when);
        } else {
            snprintf(buf, sizeof(buf), "Nothing tomorrow either");
        }
        lv_obj_t *m = text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 72, buf);
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, w - 22);
        return;
    }
    const CalEvent &e = cd.ev[next];
    char left[24];
    inText(left, sizeof(left), ongoing ? (long)(e.end - now) : until);
    snprintf(buf, sizeof(buf), ongoing ? "ends in %s" : "in %s", left);
    if (small) {
        brief(buf, c, e.title);
        return;
    }
    text(k, F14, c, LV_ALIGN_TOP_RIGHT, -10, 8, buf);
    lv_obj_t *ti = text(k, F20, th.ink, LV_ALIGN_TOP_LEFT, 10, 34, e.title);
    oneLine(ti);
    lv_obj_set_width(ti, w - 22);
    rangeText(when, sizeof(when), e.start, e.end);
    text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 60, when);
    for (int j = next + 1; j < cd.count; j++) {
        if (cd.ev[j].start > e.start && dayOffset(cd.ev[j].start, now) == 0) {
            char at[12];
            timeText(at, sizeof(at), cd.ev[j].start);
            snprintf(buf, sizeof(buf), "Then: %s, %s", cd.ev[j].title, at);
            lv_obj_t *t2 = text(k, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 84, buf);
            oneLine(t2);
            lv_obj_set_width(t2, w - 22);
            break;
        }
    }
    int pct = ongoing ? (int)((now - e.start) * 100 / LV_MAX(1, (long)(e.end - e.start))) : (int)(100 - LV_MIN(until, 3600L) * 100 / 3600);
    bar(k, 10, 110, w - 22, 4, constrain(pct, 0, 100), col(c));
}


// ---- The notification hub ----
static void buildNotesList() {
    const ThemeColors &th = theme();
    statusBar("Notifications", false);
    if (!noteCount) {
        lv_obj_t *c = card(scr, 8, 36, 464, 276);
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 16, LV_SYMBOL_BELL "  Notifications");
        text(c, F28, th.ink, LV_ALIGN_TOP_LEFT, 16, 44, "Nothing yet");
        lv_obj_t *m = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 88,
                           "Notifications from the PC, finished downloads, calendar reminders and scheduled keys are kept here. Pick apps in the PC app: Notifications.");
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, 430);
        text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to go back");
        return;
    }
    noteSel = constrain(noteSel, 0, noteCount - 1);
    const int VIS = 5;
    int first = constrain(touchFirst >= 0 ? touchFirst : noteSel - 2, 0, LV_MAX(0, noteCount - VIS));
    for (int r = 0; r < VIS && first + r < noteCount; r++) {
        int i = first + r;
        const NoteItem &n = notes[i];
        lv_obj_t *row = card(scr, 8, 36 + r * 49, 464, 45, i == noteSel && !noteClr);
        noteBadge(row, 6, 5, 34, n.kind, n.app);
        lv_obj_t *a = text(row, F14, n.unread ? noteTone(n.kind) : th.muted, LV_ALIGN_TOP_LEFT, 50, 2, n.app);
        oneLine(a);
        lv_obj_set_width(a, 320);
        char ago[12];
        noteAgo(ago, sizeof(ago), n.at);
        text(row, F14, th.muted, LV_ALIGN_TOP_RIGHT, -24, 2, ago);
        lv_obj_t *t = text(row, F20, th.ink, LV_ALIGN_TOP_LEFT, 50, 18, n.title[0] ? n.title : n.body);
        oneLine(t);
        lv_obj_set_width(t, 380);
        if (n.unread) box(row, 444, 18, 8, 8, th.accent, 4);
        tapTarget(row, TT_NOTE, i);
    }
    char line[48];
    int unread = notesUnread();
    snprintf(line, sizeof(line), "%d new, %d kept", unread, noteCount);
    text(scr, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 293, line);
    int w = noteClr == NC_SURE ? 196 : 112;
    lv_obj_t *clr = card(scr, 472 - w, 284, w, 32, noteClr != NC_NO);
    setFitted(text(clr, F14, th.ink, LV_ALIGN_CENTER, 0, 0, ""), w - 16, {noteClr == NC_SURE ? "Press again to clear" : "Clear all", noteClr == NC_SURE ? "Clear: sure?" : "Clear"});
    tapArea(472 - w - 8, 278, w + 16, 42, TT_NOTES_CLEAR);
}

static void buildNoteRead() {
    const ThemeColors &th = theme();
    statusBar("Notifications", false);
    if (!noteCount) { mode = MODE_NOTES; buildNotesList(); return; }
    noteSel = constrain(noteSel, 0, noteCount - 1);
    NoteItem &n = notes[noteSel];
    uint32_t tone = noteTone(n.kind);
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    lv_obj_set_style_border_color(c, col(tone), 0);
    lv_obj_set_style_border_width(c, 2, 0);
    noteBadge(c, 14, 12, 44, n.kind, n.app);
    lv_obj_t *a = text(c, F14, tone, LV_ALIGN_TOP_LEFT, 70, 14, n.app);
    oneLine(a);
    lv_obj_set_width(a, 370);
    char when[48] = "";
    if (n.at) {
        char hm[16];
        timeText(hm, sizeof(hm), (time_t)n.at);
        int d = dayOffset((time_t)n.at, time(nullptr));
        if (d == 0) snprintf(when, sizeof(when), "Today, %s", hm);
        else if (d == -1) snprintf(when, sizeof(when), "Yesterday, %s", hm);
        else {
            struct tm t;
            time_t at = (time_t)n.at;
            localtime_r(&at, &t);
            static const char *MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
            snprintf(when, sizeof(when), "%d %s, %s", t.tm_mday, MON[t.tm_mon], hm);
        }
    }
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 70, 34, when);
    lv_obj_t *ti = text(c, F28, th.ink, LV_ALIGN_TOP_LEFT, 14, 68, n.title);
    lv_label_set_long_mode(ti, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(ti, 432);
    lv_obj_update_layout(ti);
    int y = 68 + LV_MIN(lv_obj_get_height(ti), 72) + 8;
    lv_obj_t *b = text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 14, y, n.body);
    lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(b, 432);
    char pos[48];
    snprintf(pos, sizeof(pos), "%d of %d. Turn Knob 4 for the next", noteSel + 1, noteCount);
    char pos2[24];
    snprintf(pos2, sizeof(pos2), "%d of %d", noteSel + 1, noteCount);
    setFitted(text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 14, -15, ""), 292, {pos, pos2});
    lv_obj_t *del = card(scr, 322, 272, 142, 32, true);
    setFitted(text(del, F14, th.ink, LV_ALIGN_CENTER, 0, 0, ""), 126, {"Press: clear it", "Clear it"});
    tapArea(314, 264, 158, 48, TT_NOTE_DEL);
    if (n.unread) {
        n.unread = 0;
        notesSave();
    }
}

static void notesClear() {
    noteCount = 0;
    noteSel = 0;
    noteClr = NC_NO;
    notesSave();
}

static void noteClearOne() {   // the one that's open, then back to the list
    if (noteSel >= 0 && noteSel < noteCount) {
        noteCount--;
        memmove(&notes[noteSel], &notes[noteSel + 1], sizeof(NoteItem) * (noteCount - noteSel));
        noteSel = constrain(noteSel, 0, max(0, noteCount - 1));
        notesSave();
    }
    mode = MODE_NOTES;
}

static void noteClearPress() {   // Clear all asks once more
    if (noteClr == NC_SURE) notesClear();
    else if (noteCount) noteClr = NC_SURE;
}

// ---- Settings, About ----
static void buildAbout() {
    const ThemeColors &th = theme();
    statusBar("About", false);
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    lv_obj_t *nm = text(c, F28, th.ink, LV_ALIGN_TOP_LEFT, 16, 12, "NubbDeck");
    lv_obj_t *by = text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 0, 0, "by SMAZY");   // smaller: the QR code is close
    lv_obj_align_to(by, nm, LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -3);
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 48, "14 keys, 4 knobs and a touch screen");
    char buf[64];
    struct { const char *k; char v[40]; } rows[3];
    rows[0].k = "Firmware";
    snprintf(rows[0].v, sizeof(rows[0].v), "%s", buildId());
    rows[1].k = "PC app";
    if (pcConnected() && pcVersion[0]) snprintf(rows[1].v, sizeof(rows[1].v), "%s, connected", pcVersion);
    else snprintf(rows[1].v, sizeof(rows[1].v), "%s", pcConnected() ? "Connected" : "Not connected");
    rows[2].k = "Running for";
    uint32_t mins = millis() / 60000;
    if (mins < 60) snprintf(rows[2].v, sizeof(rows[2].v), "%u min", (unsigned)mins);
    else snprintf(rows[2].v, sizeof(rows[2].v), "%u h %u min", (unsigned)(mins / 60), (unsigned)(mins % 60));
    box(c, 16, 74, 290, 1, th.line, 0);
    for (int i = 0; i < 3; i++) {
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 82 + i * 22, rows[i].k);
        lv_obj_t *v = text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 120, 82 + i * 22, rows[i].v);
        oneLine(v);
        lv_obj_set_width(v, 186);
    }
    box(c, 16, 152, 290, 1, th.line, 0);
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 160, "Made by");
    text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 16, 180, "S.M Abrar Zawad Yoboraj");
    lv_obj_t *u = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 206, "ICE, Bangladesh University of Professionals");
    oneLine(u);
    lv_obj_set_width(u, 300);
    text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to go back");
    static const char SITE[] = "https://smazy0210.tech/";
    lv_obj_t *qr = lv_qrcode_create(c);
    lv_qrcode_set_size(qr, 120);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_update(qr, SITE, strlen(SITE));
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 5, 0);
    lv_obj_align(qr, LV_ALIGN_TOP_RIGHT, -16, 24);
    text(c, F14, th.ink, LV_ALIGN_TOP_RIGHT, -26, 162, "smazy0210.tech");
    text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -38, 182, "Scan to open");
    (void)buf;
}

// ---- Forecast (Home, two quick Knob 4 presses) ----

static void hourText(char *buf, size_t n, int h) { snprintf(buf, n, "%d %s", h % 12 == 0 ? 12 : h % 12, h >= 12 ? "PM" : "AM"); }

static void minutesText(char *buf, size_t n, int m) {
    if (m < 0) { snprintf(buf, n, "--"); return; }
    int h = m / 60;
    snprintf(buf, n, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, m % 60, h >= 12 ? "PM" : "AM");
}

static const char *SHORT_DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static lv_obj_t *fcChip(int x, int icon, const char *label, const char *value, uint32_t dot) {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, x, 264, 149, 48);
    tinted(c, FC_ICONS[icon], th.muted, 10, 12);
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 42, 6, label);
    lv_obj_t *v = text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 42, 25, value);
    if (dot) {
        lv_obj_update_layout(v);
        box(c, 42 + lv_obj_get_width(v) + 6, 30, 8, 8, dot, 4);
    }
    return c;
}

static void buildForecast() {
    tapArea(0, 0, SCREEN_W, SCREEN_H, TT_PRESS);   // a tap goes back to Home, like a press
    const ThemeColors &th = theme();
    statusBar("Forecast", true, city().name, 2, forecastDays ? 1 : 0);
    WeatherData w = weatherGet();
    char buf[48];
    if (!w.valid) {
        text(scr, F40, th.muted, LV_ALIGN_TOP_MID, 0, 100, LV_SYMBOL_WIFI);
        text(scr, F20, th.ink, LV_ALIGN_TOP_MID, 0, 156, wifiConnected() ? "Getting the forecast" : "No forecast yet");
        text(scr, F14, th.muted, LV_ALIGN_TOP_MID, 0, 186, wifiConnected() ? "It shows up in a few seconds" : "Connect to Wi-Fi in Settings");
        text(scr, F14, th.muted, LV_ALIGN_BOTTOM_MID, 0, -12, "Press Knob 4 to go back");
        return;
    }
    const char *deg = DEG;
    // Now
    weatherIconAt(scr, weatherKind(w.code, w.day), 56, 16, 44);
    snprintf(buf, sizeof(buf), "%d%s", (int)lroundf(w.temp), deg);
    text(scr, F40, th.ink, LV_ALIGN_TOP_LEFT, 84, 40, buf);
    text(scr, F14, th.muted, LV_ALIGN_TOP_LEFT, 86, 90, weatherName(w.code, w.day));
    snprintf(buf, sizeof(buf), "High %d%s  Low %d%s", (int)lroundf(w.hi), deg, (int)lroundf(w.lo), deg);
    text(scr, F20, th.ink, LV_ALIGN_TOP_RIGHT, -16, 50, buf);
    if (w.rainToday >= 0) snprintf(buf, sizeof(buf), "Feels like %d%s   Rain %d%%", (int)lroundf(w.feels), deg, w.rainToday);
    else snprintf(buf, sizeof(buf), "Feels like %d%s", (int)lroundf(w.feels), deg);
    text(scr, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16, 78, buf);

    // Next hours or next days
    lv_obj_t *c = card(scr, 8, 116, 464, 140);
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 8, forecastDays ? "Next days" : "Next hours");
    if (!wifiConnected()) {
        if (w.fetchedAt) {
            struct tm t;
            localtime_r(&w.fetchedAt, &t);
            char hm[12];
            minutesText(hm, sizeof(hm), t.tm_hour * 60 + t.tm_min);
            snprintf(buf, sizeof(buf), "Updated %s, no Wi-Fi", hm);
        } else {
            snprintf(buf, sizeof(buf), "No Wi-Fi");
        }
        text(c, F14, th.high, LV_ALIGN_TOP_RIGHT, -10, 8, buf);
    } else {
        text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -10, 8, forecastDays ? "Turn Knob 4 for hours" : "Turn Knob 4 for days");
    }
    const int colW = 444 / FORECAST_N;
    for (int i = 0; i < FORECAST_N; i++) {
        int cx = 10 + i * colW;   // column left edge, inside the card
        const char *label;
        char lb[12], val[24];
        int code, rain;
        bool day = true;
        if (forecastDays) {
            const ForecastDay &d = w.days[i];
            if (d.wday < 0) continue;
            label = i == 0 ? "Today" : SHORT_DAYS[d.wday];
            code = d.code;
            rain = d.rain;
            snprintf(val, sizeof(val), "%d%s %d%s", (int)lroundf(d.hi), deg, (int)lroundf(d.lo), deg);
        } else {
            const ForecastHour &h = w.hours[i];
            if (h.hour < 0) continue;
            hourText(lb, sizeof(lb), h.hour);
            label = i == 0 ? "Now" : lb;
            code = h.code;
            day = h.day;
            rain = h.rain;
            snprintf(val, sizeof(val), "%d%s", (int)lroundf(h.temp), deg);
        }
        lv_obj_t *col_ = lv_obj_create(c);
        lv_obj_remove_style_all(col_);
        lv_obj_set_size(col_, colW, 112);
        lv_obj_set_pos(col_, cx, 26);
        text(col_, F14, th.muted, LV_ALIGN_TOP_MID, 0, 0, label);
        weatherIconAt(col_, weatherKind(code, day), 32, (colW - 32) / 2, 20);
        text(col_, forecastDays ? F14 : F20, th.ink, LV_ALIGN_TOP_MID, 0, forecastDays ? 58 : 55, val);
        if (rain >= 0) {
            snprintf(val, sizeof(val), "%d%%", rain);
            text(col_, F14, rain > 0 ? WATER_COLOR : th.muted, LV_ALIGN_TOP_MID, 0, 82, val);
        }
    }

    // Sun and air
    char sr[12], ss[12];
    minutesText(sr, sizeof(sr), w.sunrise);
    minutesText(ss, sizeof(ss), w.sunset);
    fcChip(8, FC_SUNRISE, "Sunrise", sr, 0);
    fcChip(165, FC_SUNSET, "Sunset", ss, 0);
    if (w.aqi >= 0) snprintf(buf, sizeof(buf), "Air %d", w.aqi);
    else snprintf(buf, sizeof(buf), "Air --");
    lv_obj_t *air = card(scr, 322, 264, 150, 48);
    tinted(air, FC_ICONS[FC_LEAF], th.muted, 10, 12);
    lv_obj_t *v = text(air, F14, th.ink, LV_ALIGN_TOP_LEFT, 42, 6, buf);
    if (w.aqi >= 0) {
        lv_obj_update_layout(v);
        box(air, 42 + lv_obj_get_width(v) + 6, 11, 8, 8, aqiColor(w.aqi), 4);
    }
    lv_obj_t *an = text(air, F14, th.muted, LV_ALIGN_TOP_LEFT, 42, 25, aqiName(w.aqi));
    oneLine(an);
    lv_obj_set_width(an, 100);
}


static void makeChart(lv_obj_t *parent, int x, int y, int w, int h, bool cpu, bool gpu) {
    const ThemeColors &th = theme();
    wChart = lv_chart_create(parent);
    lv_obj_remove_flag(wChart, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(wChart, x, y);
    lv_obj_set_size(wChart, w, h);
    lv_obj_set_style_bg_opa(wChart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wChart, 0, 0);
    lv_obj_set_style_pad_all(wChart, 0, 0);
    lv_obj_set_style_radius(wChart, 0, 0);
    lv_obj_set_style_line_color(wChart, col(th.line), LV_PART_MAIN);
    lv_chart_set_type(wChart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(wChart, HISTORY);
    lv_chart_set_range(wChart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(wChart, 3, 0);
    lv_obj_set_style_size(wChart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(wChart, 2, LV_PART_ITEMS);
    wCpuSeries = cpu ? lv_chart_add_series(wChart, col(th.accent), LV_CHART_AXIS_PRIMARY_Y) : nullptr;
    wGpuSeries = gpu ? lv_chart_add_series(wChart, col(cpu ? th.muted : th.accent), LV_CHART_AXIS_PRIMARY_Y) : nullptr;
    for (int i = 0; i < HISTORY; i++) {
        if (wCpuSeries) lv_chart_set_next_value(wChart, wCpuSeries, cpuHistory[i]);
        if (wGpuSeries) lv_chart_set_next_value(wChart, wGpuSeries, gpuHistory[i]);
    }
}

// A game is drawing on the PC (PresentMon sees it); Monitor's Network card shows it instead
static bool gameActive() { return pcConnected() && stats.gameFps >= 0; }

// A small game controller, drawn from boxes (the deck has no icon for it): body, d-pad, buttons
static void gamepadIcon(lv_obj_t *parent, int x, int y, uint32_t color) {
    lv_obj_t *b = box(parent, x, y, 18, 12, 0, 6);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(b, col(color), 0);
    lv_obj_set_style_border_width(b, 2, 0);
    box(b, 2, 4, 5, 2, color, 0);   // d-pad: across
    box(b, 3, 3, 2, 4, color, 0);   //        and down
    box(b, 10, 3, 2, 2, color, 1);  // two buttons
    box(b, 12, 5, 2, 2, color, 1);
}

// The frame-rate block: the game and its frame rate, or "No game running"
static void fpsBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *n = card(scr, x, y, w, h, stopOn(ST_MON, MON_FPS));
    tapStop(n, ST_MON, MON_FPS);
    bool small = h < 100;
    gamepadIcon(n, 12, small ? 8 : 11, th.muted);
    wGameName = text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 36, small ? 5 : 8, "");
    oneLine(wGameName);
    lv_obj_set_width(wGameName, w - 52);
    wGameFps = text(n, F28, th.ok, LV_ALIGN_TOP_LEFT, 12, small ? 25 : 38, "");
    wGameFpsUnit = text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 0, 0, "fps");
    wGameCardLow = text(n, F14, th.warn, small ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT, small ? -12 : 12, -8, "");
    if (small) return;
    wGameHz = text(n, F14, th.muted, LV_ALIGN_TOP_RIGHT, -12, 52, "");
    wGameCardFt = text(n, F14, th.muted, LV_ALIGN_BOTTOM_RIGHT, -12, -8, "");
}

// One part: label and temperature, a round gauge with the load in it, the name in the gauge's
// gap; three rows high there's also room for detail lines under it (usageLine)
static lv_obj_t *usageBlock(int x, int y, int w, int h, int item, const char *label, lv_obj_t *&a, lv_obj_t *&val, lv_obj_t *&temp, lv_obj_t *&name) {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, x, y, w, h, stopOn(ST_MON, item));
    tapStop(c, ST_MON, item);
    bool tall = h > 180;
    int size = tall ? 96 : 80;
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, 6, label);
    temp = text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -10, 6, "");
    a = arc(c, (w - size) / 2, 24, size, 8, 0, col(th.ok));
    const lv_font_t *vf = tall ? F28 : F20;
    val = text(c, vf, th.ink, LV_ALIGN_TOP_MID, 0, 24 + (size - lv_font_get_line_height(vf)) / 2, "");
    name = text(c, F14, th.ink, LV_ALIGN_TOP_MID, 0, tall ? 112 : 109, "");
    oneLine(name);
    lv_obj_set_width(name, w - 20);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    return c;
}

// A detail line: row 0-2 from the top of the lines; the value, right-aligned, is returned
static lv_obj_t *usageLine(lv_obj_t *c, int row, const char *name) {
    const ThemeColors &th = theme();
    int y = 141 + row * 20;
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 10, y, name);
    return text(c, F14, th.ink, LV_ALIGN_TOP_RIGHT, -10, y, "--");
}

static void partBlock(int kind, int x, int y, int w, int h) {
    lv_obj_t *dummy;
    bool lines = h > 180;
    if (kind == BK_CPU) {
        lv_obj_t *c = usageBlock(x, y, w, h, MON_CPU, "CPU", wCpuArc, wCpuVal, wCpuSub, wCpuName);
        if (!lines) return;
        wCpuExtra = usageLine(c, 1, "Clock");
        wCpuPow = usageLine(c, 2, "Power");
    } else if (kind == BK_GPU) {
        lv_obj_t *g = usageBlock(x, y, w, h, MON_GPU, "GPU", wGpuArc, wGpuVal, wGpuSub, wGpuName);
        if (!lines) return;
        wGpuClk = usageLine(g, 0, "Clock");
        wGpuPow = usageLine(g, 1, "Power");
        wGpuVramVal = usageLine(g, 2, "VRAM");
    } else {
        lv_obj_t *r = usageBlock(x, y, w, h, MON_RAM, "RAM", wRamArc, wRamVal, dummy, wRamName);
        if (!lines) return;
        wRamSpeed = usageLine(r, 0, "Speed");
        wRamText = usageLine(r, 1, "In use");
        wRamFree = usageLine(r, 2, "Free");
    }
}

static void netBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *n = card(scr, x, y, w, h, stopOn(ST_MON, MON_NET));
    tapStop(n, ST_MON, MON_NET);
    if (h < 100) {
        const lv_font_t *f = textWidth(F20, "9.9 MB/s") <= w / 2 - 34 ? F20 : F14;
        text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 5, "Network");
        text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 32, LV_SYMBOL_DOWN);
        wNetDown = text(n, f, th.accent, LV_ALIGN_TOP_LEFT, 30, f == F20 ? 28 : 32, "");
        text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, w / 2 + 4, 32, LV_SYMBOL_UP);
        wNetUp = text(n, f, th.ink, LV_ALIGN_TOP_LEFT, w / 2 + 22, f == F20 ? 28 : 32, "");
        return;
    }
    text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 8, "Network");
    text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 48, "Down");
    wNetDown = text(n, F20, th.accent, LV_ALIGN_TOP_RIGHT, -12, 44, "");
    text(n, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 88, "Up");
    wNetUp = text(n, F20, th.ink, LV_ALIGN_TOP_RIGHT, -12, 84, "");
}

static void statLine(lv_obj_t *parent, int y, const char *name, lv_obj_t *&val) {
    const ThemeColors &th = theme();
    text(parent, F14, th.muted, LV_ALIGN_TOP_LEFT, 228, y + 4, name);
    val = text(parent, F20, th.ink, LV_ALIGN_TOP_RIGHT, -12, y, "");
}

// "Hold Knob 4 to go back", or with touch a Back button in its place
static void backHint(lv_obj_t *c, int x, int y) {
    const ThemeColors &th = theme();
    if (!touchActive()) {
        text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, x, y, "Hold Knob 4 to go back");
        return;
    }
    lv_obj_t *b = box(c, 0, 0, 92, 32, th.bg, 16);
    lv_obj_set_style_border_color(b, col(th.line), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, x - 2, y + 6);
    text(b, F14, th.ink, LV_ALIGN_CENTER, 0, 0, LV_SYMBOL_LEFT "  Back");
    tapTarget(b, TT_BACK);
}

static void buildMonitorFocus() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 8, 464, 304, true);
    if (focusItem == MON_CPU || focusItem == MON_GPU) {
        bool isCpu = focusItem == MON_CPU;
        lv_obj_t *&a = isCpu ? wCpuArc : wGpuArc;
        lv_obj_t *&val = isCpu ? wCpuVal : wGpuVal;
        lv_obj_t *&sub = isCpu ? wCpuSub : wGpuSub;
        a = arc(c, 12, 12, 192, 14, 0, col(th.ok));
        val = text(c, F40, th.ink, LV_ALIGN_TOP_LEFT, 66, 88, "");
        const char *shortName = isCpu ? stats.cpuShort : stats.gpuShort;
        lv_obj_t *nm = text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 12, 176, pcConnected() && shortName[0] ? shortName : (isCpu ? "CPU" : "GPU"));
        lv_obj_set_width(nm, 192);
        lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
        oneLine(nm);
        backHint(c, 12, -10);
        const char *fullName = isCpu ? stats.cpuName : stats.gpuName;
        // The full name, else shorter forms of it: "AMD Ryzen 7 7700, 8 cores", "AMD Ryzen 7 7700",
        // "Ryzen 7 7700"
        wFocusName = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 228, 4, "");
        oneLine(wFocusName);
        lv_obj_set_width(wFocusName, 224);
        if (pcConnected()) {
            char beforeComma[48];
            strlcpy(beforeComma, fullName, sizeof(beforeComma));
            if (char *cm = strchr(beforeComma, ',')) *cm = 0;
            setFitted(wFocusName, 224, {fullName, beforeComma, shortName[0] ? shortName : beforeComma});
        }
        statLine(c, 24, "Temp", sub);
        lv_obj_t *tmp;
        statLine(c, 50, "Clock", tmp);
        float mhz = isCpu ? stats.cpuMhz : stats.gpuMhz;
        if (pcConnected() && mhz >= 0) lv_label_set_text_fmt(tmp, "%d MHz", (int)lroundf(mhz));
        else lv_label_set_text(tmp, "--");
        statLine(c, 76, "Power", tmp);
        float w = isCpu ? stats.cpuW : stats.gpuW;   // the CPU's comes from the PC app's admin helper
        if (pcConnected() && w >= 0) lv_label_set_text_fmt(tmp, "%d W", (int)lroundf(w));
        else lv_label_set_text(tmp, "--");
        if (!isCpu) {
            statLine(c, 102, "VRAM", tmp);
            if (pcConnected() && stats.vramUsed >= 0) {
                char vb[24], vs[24];
                if (stats.vramTotal > 0) {
                    snprintf(vb, sizeof(vb), "%.1f / %.0f GB", stats.vramUsed, stats.vramTotal);
                    snprintf(vs, sizeof(vs), "%.1f/%.0f GB", stats.vramUsed, stats.vramTotal);
                } else {
                    snprintf(vb, sizeof(vb), "%.1f GB", stats.vramUsed);
                    strlcpy(vs, vb, sizeof(vs));
                }
                setFitted(tmp, 150, {vb, vs});
            } else {
                lv_label_set_text(tmp, "--");
            }
        }
        makeChart(c, 228, 136, 220, 100, isCpu, !isCpu);
    } else if (focusItem == MON_RAM) {
        text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 16, 14, "RAM");
        wRamVal = text(c, D96, th.ink, LV_ALIGN_TOP_LEFT, 16, 56, "");
        text(c, F40, th.muted, LV_ALIGN_TOP_LEFT, 150, 96, "%");
        wRamText = text(c, F28, th.ink, LV_ALIGN_TOP_RIGHT, -16, 100, "");
        wRamBar = bar(c, 16, 196, 426, 12, 0, col(th.ok));
        backHint(c, 16, -10);
    } else if (focusItem == MON_FPS) {
        // Like the CPU and GPU detail views: the ring fills against the screen's refresh rate
        wGameArc = arc(c, 12, 12, 192, 14, 0, col(th.ok));
        wGameFps = text(c, F40, th.ok, LV_ALIGN_TOP_LEFT, 0, 0, "");
        wGameFpsUnit = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 0, 0, "fps");
        wGameHz = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 182, "");
        lv_obj_set_width(wGameHz, 192);
        lv_obj_set_style_text_align(wGameHz, LV_TEXT_ALIGN_CENTER, 0);
        gamepadIcon(c, 228, 8, th.ink);
        wGameName = text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 254, 2, stats.gameName);
        oneLine(wGameName);
        lv_obj_set_width(wGameName, 196);
        statLine(c, 32, "Frame time", wGameFt);
        statLine(c, 58, "1% low", wGameLow);
        statLine(c, 84, "Average, 1 min", wGameAvg);
        statLine(c, 110, "GPU", wGameGpu);
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 228, 140, "Last 60 s");
        text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -12, 140, "PresentMon");
        wFpsChart = lv_chart_create(c);
        lv_obj_remove_flag(wFpsChart, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(wFpsChart, 228, 162);
        lv_obj_set_size(wFpsChart, 220, 84);
        lv_obj_set_style_bg_opa(wFpsChart, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(wFpsChart, 0, 0);
        lv_obj_set_style_pad_all(wFpsChart, 0, 0);
        lv_obj_set_style_radius(wFpsChart, 0, 0);
        lv_obj_set_style_line_color(wFpsChart, col(th.line), LV_PART_MAIN);
        lv_chart_set_type(wFpsChart, LV_CHART_TYPE_LINE);
        lv_chart_set_point_count(wFpsChart, HISTORY);
        lv_chart_set_div_line_count(wFpsChart, 3, 0);
        lv_obj_set_style_size(wFpsChart, 0, 0, LV_PART_INDICATOR);
        lv_obj_set_style_line_width(wFpsChart, 2, LV_PART_ITEMS);
        wFpsSeries = lv_chart_add_series(wFpsChart, col(th.ok), LV_CHART_AXIS_PRIMARY_Y);
        for (int i = 0; i < HISTORY; i++) lv_chart_set_next_value(wFpsChart, wFpsSeries, fpsHistory[i]);
        backHint(c, 12, -10);
    } else if (focusItem == MON_NET) {
        text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 16, 14, "Network");
        text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 16, 64, LV_SYMBOL_DOWN " Down");
        wNetDown = text(c, F40, th.ink, LV_ALIGN_TOP_RIGHT, -16, 56, "");
        text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 16, 144, LV_SYMBOL_UP " Up");
        wNetUp = text(c, F40, th.ink, LV_ALIGN_TOP_RIGHT, -16, 136, "");
        backHint(c, 16, -10);
    }
}

// ---- Now playing (from the PC app) ----

static bool musicActive() { return pcConnected() && music.known && millis() - music.at < 5000; }
static bool coverReady() { return coverPixels && coverShown[0] && !strcmp(coverShown, music.coverId); }

// The image descriptor LVGL draws, pointed at coverPixels
static void coverDescribe() {
    coverDsc = {};
    coverDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    coverDsc.header.cf = LV_COLOR_FORMAT_RGB565;
    coverDsc.header.w = COVER_PX;
    coverDsc.header.h = COVER_PX;
    coverDsc.header.stride = COVER_PX * 2;
    coverDsc.data_size = COVER_PX * COVER_PX * 2;
    coverDsc.data = coverPixels;
    lv_image_cache_drop(&coverDsc);   // same pointer as an older cover: forget the cached copy
}

// The last covers seen (40 x 28 KB in PSRAM), so a song played before shows its cover at once,
// even through the internet relay, which doesn't carry covers
static const int COVER_CACHE = 40;
static struct { char id[12]; uint8_t *px; uint32_t used; } coverCache[COVER_CACHE];
static uint32_t coverCacheClock = 0;

static void coverCachePut(const char *id, const uint8_t *px) {
    int slot = 0;
    for (int i = 0; i < COVER_CACHE; i++) {
        if (!strcmp(coverCache[i].id, id)) { slot = i; break; }
        if (coverCache[i].used < coverCache[slot].used) slot = i;   // else the least recently used
    }
    if (!coverCache[slot].px) coverCache[slot].px = (uint8_t *)heap_caps_malloc(COVER_PX * COVER_PX * 2, MALLOC_CAP_SPIRAM);
    if (!coverCache[slot].px) return;
    memcpy(coverCache[slot].px, px, COVER_PX * COVER_PX * 2);
    strlcpy(coverCache[slot].id, id, sizeof(coverCache[slot].id));
    coverCache[slot].used = ++coverCacheClock;
}

static bool coverCacheShow(const char *id) {
    for (int i = 0; i < COVER_CACHE; i++) {
        if (!coverCache[i].px || strcmp(coverCache[i].id, id)) continue;
        if (!coverPixels) coverPixels = (uint8_t *)heap_caps_malloc(COVER_PX * COVER_PX * 2, MALLOC_CAP_SPIRAM);
        if (!coverPixels) return false;
        memcpy(coverPixels, coverCache[i].px, COVER_PX * COVER_PX * 2);
        strlcpy(coverShown, id, sizeof(coverShown));
        coverCache[i].used = ++coverCacheClock;
        coverDescribe();
        musicDirty = true;
        return true;
    }
    return false;
}

static int musicPosNow() {
    int p = music.pos + (music.playing ? (int)((millis() - music.at) / 1000) : 0);
    return music.dur > 0 ? LV_MIN(p, music.dur) : p;
}

static void mmss(char *b, size_t n, int s) {
    if (s >= 3600) snprintf(b, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, n, "%d:%02d", s / 60, s % 60);
}

// The cover, or a note on a dark square when there's none. size: drawn size in px.
static lv_obj_t *coverImage(lv_obj_t *parent, int x, int y, int size) {
    const ThemeColors &th = theme();
    if (coverReady()) {
        lv_obj_t *img = lv_image_create(parent);
        lv_image_set_src(img, &coverDsc);
        lv_obj_set_pos(img, x, y);
        if (size != COVER_PX) {
            lv_obj_set_size(img, size, size);
            lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
        }
        lv_obj_set_style_radius(img, size >= 60 ? 10 : 4, 0);
        lv_obj_set_style_clip_corner(img, true, 0);
        return img;
    }
    lv_obj_t *b = box(parent, x, y, size, size, 0x2A313B, size >= 60 ? 10 : 4);
    text(b, size >= 60 ? F40 : F14, th.muted, LV_ALIGN_CENTER, 0, 0, LV_SYMBOL_AUDIO);
    return b;
}

// A round button on the music card (accent: the main one)
static lv_obj_t *mediaButton(lv_obj_t *parent, int x, int y, const char *sym, bool primary, int idx) {
    const ThemeColors &th = theme();
    lv_obj_t *b = box(parent, x, y, 56, 44, primary ? th.accent : th.bg, 22);
    if (!primary) {
        lv_obj_set_style_border_color(b, col(th.line), 0);
        lv_obj_set_style_border_width(b, 1, 0);
    }
    text(b, F20, primary ? th.bg : th.ink, LV_ALIGN_CENTER, 0, 0, sym);
    tapTarget(b, TT_MEDIA, idx);
    return b;
}

[[maybe_unused]] static void musicCard() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 36, 464, 196);
    coverImage(c, 14, 12, COVER_PX);
    // Text runs from x 148 to 450; every line stays on one line, cut with "..." when too long
    const int left = 148, right = 450, w = right - left;
    lv_obj_t *st = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, left, 10, music.playing ? LV_SYMBOL_AUDIO "  Now playing" : LV_SYMBOL_PAUSE "  Paused");
    lv_obj_update_layout(st);
    if (music.app[0]) {   // the app on the right, in whatever room the status leaves
        lv_obj_t *ap = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 0, 10, music.app);
        oneLine(ap);
        int room = w - lv_obj_get_width(st) - 16;
        lv_obj_set_width(ap, LV_MIN(textWidth(F14, music.app) + 1, LV_MAX(room, 0)));
        lv_obj_set_style_text_align(ap, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(ap, LV_ALIGN_TOP_RIGHT, -(464 - right), 10);
    }
    lv_obj_t *t = text(c, F28, th.ink, LV_ALIGN_TOP_LEFT, left, 30, music.title);
    oneLine(t);
    lv_obj_set_width(t, w);
    lv_obj_t *a = text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, left, 64, music.artist[0] ? music.artist : music.album);
    oneLine(a);
    lv_obj_set_width(a, w);
    // Previous, Play/Pause, Next: on the song the deck shows (the PC app), else media keys
    mediaButton(c, left, 92, LV_SYMBOL_PREV, false, 0);
    mediaButton(c, left + 66, 92, music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, true, 1);
    mediaButton(c, left + 132, 92, LV_SYMBOL_NEXT, false, 2);
    // Position, bar, length across the card: the bar fills what the two times leave
    char d[12];
    mmss(d, sizeof(d), music.dur);
    int timeW = textWidth(F14, music.dur >= 3600 ? "0:00:00" : music.dur >= 600 ? "00:00" : "0:00") + 2;
    wMusicPos = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 14, 158, "");
    text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -(464 - right), 158, music.dur > 0 ? d : "");
    int lineH = lv_font_get_line_height(F14);
    wMusicBar = bar(c, 14 + timeW + 10, 158 + lineH / 2 - 3, (right - 14) - 2 * (timeW + 10), 6, 0, col(th.accent));
}

// Sounds while music plays on the PC: the music on top, the deck's sounds below
[[maybe_unused]] static void buildSoundsWithMusic() {
    const ThemeColors &th = theme();
    musicCard();
    lv_obj_t *c = card(scr, 8, 240, 464, 72);
    tapTarget(c, TT_PRESS);
    char line[48];
    bool note = soundNote[0] && (int32_t)(soundNoteUntil - millis()) > 0;
    if (note) snprintf(line, sizeof(line), "%s", soundNote);
    else if (playing >= 0) snprintf(line, sizeof(line), LV_SYMBOL_AUDIO "  Playing sound: %s", SOUND_NAMES[playing]);
    else snprintf(line, sizeof(line), LV_SYMBOL_AUDIO "  Sounds: press Knob 4 to pick one");
    text(c, F14, note ? th.warn : th.muted, LV_ALIGN_TOP_LEFT, 16, 14, line);
    lv_obj_t *hint = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 40, "Tap the buttons, or use the media keys");
    oneLine(hint);
    lv_obj_set_width(hint, 432);
}

// The song line on the lock screen: a small cover, the title and the artist
static lv_obj_t *musicPill(lv_obj_t *parent) {
    const ThemeColors &th = theme();
    lv_obj_t *p = lv_obj_create(parent);
    lv_obj_remove_style_all(p);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(p, LV_SIZE_CONTENT, 30);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(p, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(p, 8, 0);
    lv_obj_set_style_pad_left(p, 4, 0);
    lv_obj_set_style_pad_right(p, 14, 0);
    lv_obj_set_style_radius(p, 15, 0);
    lv_obj_set_style_bg_color(p, col(0x11151B), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    seeThrough(p);
    lv_obj_t *cv = coverImage(p, 0, 0, 22);
    lv_obj_set_style_radius(cv, 11, 0);
    lv_obj_t *t = lv_label_create(p);
    lv_obj_set_style_text_font(t, F14, 0);
    lv_obj_set_style_text_color(t, col(th.ink), 0);
    lv_label_set_text(t, music.title);
    oneLine(t);
    lv_obj_update_layout(t);
    if (lv_obj_get_width(t) > 170) lv_obj_set_width(t, 170);
    if (music.artist[0]) {
        lv_obj_t *a = lv_label_create(p);
        lv_obj_set_style_text_font(a, F14, 0);
        lv_obj_set_style_text_color(a, col(th.muted), 0);
        lv_label_set_text(a, music.artist);
        oneLine(a);
        lv_obj_update_layout(a);
        if (lv_obj_get_width(a) > 100) lv_obj_set_width(a, 100);
    }
    // Previous, Play/Pause, Next: a tap on one doesn't unlock the deck
    lv_obj_t *sep = lv_obj_create(p);
    lv_obj_remove_style_all(sep);
    lv_obj_set_size(sep, 1, 18);
    lv_obj_set_style_bg_color(sep, col(th.line), 0);
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    const char *syms[3] = {LV_SYMBOL_PREV, music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, LV_SYMBOL_NEXT};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = lv_obj_create(p);
        lv_obj_remove_style_all(b);
        lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(b, 26, 26);
        lv_obj_t *l = lv_label_create(b);
        lv_obj_set_style_text_font(l, F14, 0);
        lv_obj_set_style_text_color(l, col(th.ink), 0);
        lv_label_set_text(l, syms[i]);
        lv_obj_center(l);
        tapTarget(b, TT_MEDIA, i);
    }
    return p;
}

static bool musicOnLock() { return musicOnLockOn && musicActive() && (music.playing || millis() - musicPlayedMs < 600000UL); }

// ---- Sound pictures ----
static void sndPicDescribe(int i) {
    lv_image_dsc_t &d = sndPicDsc[i];
    d = {};
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_RGB565;
    d.header.w = SPIC_W;
    d.header.h = SPIC_H;
    d.header.stride = SPIC_W * 2;
    d.data_size = SPIC_BYTES;
    d.data = sndPic[i];
}

static void sndPicsLoad() {
    for (int i = 0; i < 12; i++) {
        char path[16];
        snprintf(path, sizeof(path), "/sp%d.bin", i);
        sndPicId[i][0] = 0;
        if (!LittleFS.exists(path)) continue;
        File f = LittleFS.open(path, "r");
        if (!f) continue;
        if (f.size() == 12 + SPIC_BYTES) {
            if (!sndPic[i]) sndPic[i] = (uint8_t *)heap_caps_malloc(SPIC_BYTES, MALLOC_CAP_SPIRAM);
            if (sndPic[i] && f.read((uint8_t *)sndPicId[i], 12) == 12 && f.read(sndPic[i], SPIC_BYTES) == SPIC_BYTES) {
                sndPicId[i][11] = 0;
                sndPicDescribe(i);
            } else {
                sndPicId[i][0] = 0;
            }
        }
        f.close();
    }
}

static bool sndPicSave(int i, const char *id, const uint8_t *px) {
    if (!sndPic[i]) sndPic[i] = (uint8_t *)heap_caps_malloc(SPIC_BYTES, MALLOC_CAP_SPIRAM);
    if (!sndPic[i]) return false;
    memcpy(sndPic[i], px, SPIC_BYTES);
    strlcpy(sndPicId[i], id, sizeof(sndPicId[i]));
    sndPicDescribe(i);
    char path[16], idBuf[12] = {};
    snprintf(path, sizeof(path), "/sp%d.bin", i);
    strlcpy(idBuf, id, sizeof(idBuf));
    File f = LittleFS.open(path, "w");
    if (!f) return false;
    bool ok = f.write((const uint8_t *)idBuf, 12) == 12 && f.write(px, SPIC_BYTES) == SPIC_BYTES;
    f.close();
    return ok;
}

static void sndPicDrop(int i) {
    char path[16];
    snprintf(path, sizeof(path), "/sp%d.bin", i);
    if (LittleFS.exists(path)) LittleFS.remove(path);
    sndPicId[i][0] = 0;   // the PSRAM copy stays allocated for the next picture
}

static bool sndPicShown(int i) { return sndPic[i] && sndPicId[i][0]; }

// Once a second with the PC app there: ask for one picture the deck doesn't have yet
static void sndPicTick() {
    if (millis() - spAskedAt < 6000) return;
    for (int i = 0; i < 12; i++) {
        const char *w = sndPicWant[i];
        if (w[0] && strcmp(w, "0") && strcmp(w, sndPicId[i])) {
            spAskedAt = millis();
            if (!spAskedAt) spAskedAt = 1;
            pcPrintf("!sndpicneed %d %s\n", i, w);
            return;
        }
    }
}

// ---- The Sounds page: the 12 sounds as tiles; a song strip on top while music plays ----
static void stopSound() {
    if (playing >= 0) pcPrintf("!soundstop\n");
    playing = -1;
}

static void toggleSound(int i) {
    if (i == playing) stopSound();
    else startSound(i);
}

static void soundTile(int i, int x, int y, int w, int h, bool big, bool hl, bool off) {
    const ThemeColors &th = theme();
    bool on = i == playing;
    bool pic = sndPicShown(i);
    bool low = h < 80;   // a short tile: less text on it
    char num[4];
    snprintf(num, sizeof(num), "%d", i + 1);
    if (!pic && soundsFromPc && SOUND_SECONDS[i] <= 0) {   // no file in this slot
        lv_obj_t *e = box(scr, x, y, w, h, th.bg);
        lv_obj_set_style_border_color(e, col(hl ? th.accent : th.line), 0);
        lv_obj_set_style_border_width(e, hl ? 3 : 1, 0);
        text(e, F14, th.muted, LV_ALIGN_CENTER, 0, -10, num);
        text(e, F14, th.muted, LV_ALIGN_CENTER, 0, 10, "No sound");
        tapTarget(e, TT_SOUND, i);
        return;
    }
    char len[12];
    if (SOUND_SECONDS[i] > 0) mmss(len, sizeof(len), (int)(SOUND_SECONDS[i] + 0.5f));
    else len[0] = 0;
    lv_obj_t *c;
    if (pic) {
        c = box(scr, x, y, w, h, th.surface);
        lv_obj_t *img = lv_image_create(c);
        lv_image_set_src(img, &sndPicDsc[i]);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, w, h);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CENTER);   // the small tiles show the middle
        lv_obj_set_style_radius(img, 8, 0);
        lv_obj_set_style_clip_corner(img, true, 0);
        lv_obj_t *fade = box(c, 0, h * 2 / 5, w, h - h * 2 / 5, 0x000000);   // the name sits on a dark fade
        lv_obj_set_style_bg_grad_color(fade, lv_color_black(), 0);
        lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_main_opa(fade, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_grad_opa(fade, 200, 0);
        lv_obj_t *badge = box(c, 6, 5, 20, 18, 0x000000, 9);
        lv_obj_set_style_bg_opa(badge, 140, 0);
        text(badge, F14, 0xFFFFFF, LV_ALIGN_CENTER, 0, 0, num);
        if (strlen(num) > 1) lv_obj_set_width(badge, 26);
        if (on) {
            lv_obj_t *st = box(c, 0, 5, big ? 56 : 22, 18, th.accent, 9);
            lv_obj_align(st, LV_ALIGN_TOP_RIGHT, -6, 5);
            text(st, F14, th.bg, LV_ALIGN_CENTER, 0, 0, big ? LV_SYMBOL_STOP " Stop" : LV_SYMBOL_STOP);
        }
        lv_obj_t *n = text(c, big ? F20 : F14, 0xFFFFFF, LV_ALIGN_BOTTOM_LEFT, big ? 8 : 6, low ? -7 : big ? -24 : -22, SOUND_NAMES[i]);
        oneLine(n);
        lv_obj_set_width(n, w - (big ? 16 : 12));
        if (!low) text(c, F14, 0xC8CCD2, LV_ALIGN_BOTTOM_LEFT, big ? 8 : 6, -6, len);
        if (on) wPlayBar = bar(c, 0, h - 5, w, 5, 0, col(th.accent));
        if (off) {
            lv_obj_t *dim = box(c, 0, 0, w, h, th.bg);
            lv_obj_set_style_bg_opa(dim, 150, 0);
        }
    } else {
        c = on ? box(scr, x, y, w, h, th.accent) : card(scr, x, y, w, h);
        uint32_t ink = on ? th.bg : (off ? th.muted : th.ink), sub = on ? th.bg : th.muted;
        text(c, F14, sub, LV_ALIGN_TOP_LEFT, big ? 10 : 7, 5, num);
        if (big && !low) text(c, F14, sub, LV_ALIGN_TOP_RIGHT, -10, 5, LV_SYMBOL_AUDIO);
        lv_obj_t *n = text(c, big ? F20 : F14, ink, LV_ALIGN_LEFT_MID, big ? 10 : 7, low ? (big ? 8 : 0) : big ? 0 : 2, SOUND_NAMES[i]);
        oneLine(n);
        lv_obj_set_width(n, w - (big ? 20 : 14));
        if (low && big) text(c, F14, sub, LV_ALIGN_TOP_RIGHT, -10, 5, on ? LV_SYMBOL_STOP : len);
        else text(c, F14, sub, LV_ALIGN_BOTTOM_LEFT, big ? 10 : 7, low ? -3 : -6, on ? LV_SYMBOL_STOP " Stop" : len);
        if (on) {
            wPlayBar = bar(c, 0, h - 5, w, 5, 0, col(th.bg));
            lv_obj_set_style_bg_opa(wPlayBar, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(wPlayBar, 140, LV_PART_INDICATOR);
        }
    }
    if (hl || (on && pic)) {
        lv_obj_set_style_border_color(c, col(th.accent), 0);
        lv_obj_set_style_border_width(c, 3, 0);
        lv_obj_set_style_border_post(c, true, 0);   // over the picture
    }
    tapTarget(c, TT_SOUND, i);
}

// Previous, Play/Pause, Next on the song strip
static void stripButton(lv_obj_t *parent, int x, int y, const char *sym, bool primary, int idx) {
    const ThemeColors &th = theme();
    lv_obj_t *b = box(parent, x, y, 46, 40, primary ? th.accent : th.bg, 20);
    if (!primary) {
        lv_obj_set_style_border_color(b, col(th.line), 0);
        lv_obj_set_style_border_width(b, 1, 0);
    }
    text(b, F20, primary ? th.bg : th.ink, LV_ALIGN_CENTER, 0, 0, sym);
    tapTarget(b, TT_MEDIA, idx);
}

static void songBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, x, y, w, h);
    if (page != PAGE_SOUNDS) tapTarget(c, TT_SONG);
    if (!musicActive()) {
        text(c, F20, th.muted, LV_ALIGN_LEFT_MID, 14, 0, LV_SYMBOL_AUDIO);
        text(c, F14, th.muted, LV_ALIGN_LEFT_MID, 44, 0, pcConnected() ? "Nothing playing" : "No PC");
        return;
    }
    bool wide = w > 300;
    int tw = wide ? 226 : w - 64 - 60;   // room for the text, left of the buttons
    coverImage(c, 8, 8, 47);
    lv_obj_t *t = text(c, wide ? F20 : F14, th.ink, LV_ALIGN_TOP_LEFT, 64, wide ? 5 : 8, music.title);
    oneLine(t);
    lv_obj_set_width(t, tw);
    lv_obj_t *ar = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 64, wide ? 32 : 29, music.artist[0] ? music.artist : music.album);
    oneLine(ar);
    lv_obj_set_width(ar, wide ? 132 : tw);
    wMusicBar = bar(c, 64, h - 8, wide ? 388 : tw, 3, 0, col(th.accent));
    if (!wide) {
        stripButton(c, w - 54, 11, music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, true, 1);
        return;
    }
    char d[12], dd[16];
    mmss(d, sizeof(d), music.dur);
    wMusicPos = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 204, 32, "");
    snprintf(dd, sizeof(dd), "/ %s", d);
    if (music.dur > 0) text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 242, 32, dd);
    stripButton(c, 304, 8, LV_SYMBOL_PREV, false, 0);
    stripButton(c, 356, 8, music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, true, 1);
    stripButton(c, 408, 8, LV_SYMBOL_NEXT, false, 2);
}

// The 12 sounds: two rows of six, or with more room three rows of four
static void soundsBlock(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    bool off = !pcConnected(), big = h > 180;
    int cols = big ? 4 : 6, rows = 12 / cols;
    for (int i = 0; i < 12; i++) {
        int cx = i % cols, cy = i / cols;
        int x0 = x + cx * (w + 8) / cols, y0 = y + cy * (h + 8) / rows;
        int x1 = x + (cx + 1) * (w + 8) / cols - 8, y1 = y + (cy + 1) * (h + 8) / rows - 8;
        soundTile(i, x0, y0, x1 - x0, y1 - y0, big, stopOn(ST_SOUND, i), off);
    }
    if (off) {   // the sounds live on the PC
        lv_obj_t *c = box(scr, x + (w - 352) / 2, y + (h - 88) / 2, 352, 88, th.surface);   // over the tiles: never glass
        lv_obj_set_style_border_color(c, col(th.line), 0);
        lv_obj_set_style_border_width(c, 2, 0);
        text(c, F40, th.high, LV_ALIGN_LEFT_MID, 18, 0, LV_SYMBOL_WARNING);
        text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 76, 18, "Sounds play on the PC");
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 76, 48, "Open the NubbDeck app to use them");
    }
    bool note = soundNote[0] && (int32_t)(soundNoteUntil - millis()) > 0;
    if (note && !off) {   // "No file on the PC for Bell"
        int nw = textWidth(F14, soundNote) + 28;
        lv_obj_t *n = box(scr, (480 - nw) / 2, y + h - 36, nw, 30, th.surface, 15);
        lv_obj_set_style_border_color(n, col(th.warn), 0);
        lv_obj_set_style_border_width(n, 1, 0);
        text(n, F14, th.warn, LV_ALIGN_CENTER, 0, 0, soundNote);
    }
}

// Settings rows
enum { SET_THEME, SET_FONT, SET_WALL, SET_OPACITY, SET_FOG, SET_CLOCK, SET_ROBOT, SET_SLEEP, SET_LOCKCLK, SET_CAL, SET_NOTES, SET_WORLD, SET_KEYS, SET_SCHED, SET_REMIND, SET_BLE, SET_PAIR, SET_WIFI, SET_REGION, SET_UNIT, SET_SERVER, SET_TOUCH, SET_ABOUT, SET_COUNT };
static const int VISIBLE_ROWS = 6;

// The rows' order on screen (the PC app's Deck layout page changes it); their names in '@lay settings'
static const char *SET_IDS[SET_COUNT] = {"theme", "font", "wallpaper", "opacity", "fog", "clockafter", "robot", "sleep", "lockclocks", "calendar", "notes", "world", "keys",
                                         "sched", "remind", "bluetooth", "pair", "wifi", "region", "unit", "remote", "touch", "about"};
static uint8_t setOrder[SET_COUNT];

// "theme,wifi,...": the rows in this order. One that isn't named (new in an update) goes after the
// row it normally follows.
static void setOrderFrom(const char *list) {
    bool used[SET_COUNT] = {};
    int n = 0;
    char b[260];
    strlcpy(b, list ? list : "", sizeof(b));
    char *save = nullptr;
    for (char *t = strtok_r(b, ",", &save); t; t = strtok_r(nullptr, ",", &save))
        for (int i = 0; i < SET_COUNT; i++)
            if (!used[i] && !strcmp(t, SET_IDS[i])) {
                setOrder[n++] = i;
                used[i] = true;
            }
    for (int i = 0; i < SET_COUNT; i++) {
        if (used[i]) continue;
        int at = 0;
        for (int k = 0; i && k < n; k++) if (setOrder[k] == i - 1) at = k + 1;
        memmove(setOrder + at + 1, setOrder + at, n - at);
        setOrder[at] = i;
        n++;
    }
}

static void setOrderLoad() {
    Preferences p;
    p.begin("layout", false);
    String v = p.isKey("settings") ? p.getString("settings", "") : String();
    setOrderFrom(v.c_str());
    p.end();
}

static void setOrderText(char *b, size_t n) {
    size_t at = 0;
    b[0] = 0;
    for (int i = 0; i < SET_COUNT && at < n; i++) at += snprintf(b + at, n - at, "%s%s", i ? "," : "", SET_IDS[setOrder[i]]);
}

static void clockChoiceText(char *buf, size_t n, int minutes) {
    if (minutes == 0) snprintf(buf, n, "Never");
    else snprintf(buf, n, "%d min", minutes);
}

static lv_obj_t *settingRow(int y, const char *name, const char *value, bool hl, int w = 464) {
    const ThemeColors &th = theme();
    lv_obj_t *r = card(scr, 8, y, w, 42, hl);
    lv_obj_t *n = text(r, F20, th.ink, LV_ALIGN_LEFT_MID, 12, 0, name);
    lv_obj_t *v = text(r, F14, hl ? th.ink : th.muted, LV_ALIGN_RIGHT_MID, -12, 0, value);
    // Long values (city names, network names) shorten rather than run into the name
    lv_obj_update_layout(n);
    oneLine(v);
    lv_obj_set_width(v, LV_MIN(lv_obj_get_width(v), w - 24 - lv_obj_get_width(n) - 24));
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -12, 0);
    return r;
}

static int listCount() {
    switch (listKind) {
        case LIST_THEME: return themeCount();
        case LIST_FONT: return 1 + themeFontCount();
        case LIST_WALL: return glassCount();
        case LIST_OPACITY:
        case LIST_FOG: return 11;
        case LIST_CLOCK: return CLOCK_CHOICE_COUNT;
        case LIST_COUNTRY: return regionCountryCount();
        case LIST_CITY: return regionCountry(listCountry).count;
        case LIST_FOCUS: return COUNT(FOCUS_CHOICES);
        case LIST_BREAK: return COUNT(BREAK_CHOICES);
        case LIST_ROBOT: return COUNT(ROBOT_CHOICES);
        case LIST_BLE: return 2;
        case LIST_SLEEP: return COUNT(SLEEP_CHOICES);
        case LIST_TIMER: return TK_COUNT;
        case LIST_COUNTDOWN: return COUNT(CD_CHOICES);
        case LIST_WORLD: return 1 + worldCount;
        case LIST_WORLD_COUNT: return WORLD_MAX;
        case LIST_LOCKCLK: return 4;
        case LIST_LOCKLAYOUT: return 2;
        case LIST_SCHED: return max(1, schedCount);
        case LIST_REMIND: return 1 + remindCount;   // Pause for today first
        default: return 2;
    }
}

static const char *listTitle() {
    switch (listKind) {
        case LIST_THEME: return "Theme";
        case LIST_FONT: return "Font";
        case LIST_WALL: return "Wallpaper";
        case LIST_OPACITY: return "Card opacity";
        case LIST_FOG: return "Fog";
        case LIST_CLOCK: return "Clock after";
        case LIST_COUNTRY: return pickTarget == PICK_WORLD ? "World clock: country" : pickTarget == PICK_LOCK2 ? "Second clock: country" : "Region: country";
        case LIST_CITY: return regionCountry(listCountry).name;
        case LIST_FOCUS: return "Focus length";
        case LIST_BREAK: return "Break length";
        case LIST_ROBOT: return "Robot face";
        case LIST_BLE: return "Bluetooth";
        case LIST_SLEEP: return "Night sleep";
        case LIST_TIMER: return "Timer";
        case LIST_COUNTDOWN: return "Countdown length";
        case LIST_WORLD: return "World clocks";
        case LIST_WORLD_COUNT: return "How many clocks";
        case LIST_LOCKCLK: return "Lock screen clocks";
        case LIST_LOCKLAYOUT: return "Layout";
        case LIST_SCHED: return "Scheduled keys";
        case LIST_REMIND: return "Reminders";
        default: return "Temperature";
    }
}

// Reminders have taller rows (two lines each), so fewer fit
static int listRows() { return listKind == LIST_REMIND ? 5 : VISIBLE_ROWS; }
static int listPitch() { return listKind == LIST_REMIND ? 52 : 46; }

// The first row shown: where a finger scrolled to, else two rows above the highlight
static int listFirst() {
    int maxFirst = max(0, listCount() - listRows());
    return constrain(touchFirst >= 0 ? touchFirst : listSel - 2, 0, maxFirst);
}

// Settings, Reminders: Pause for today, then each one with its schedule, next time and a switch
static void buildReminds() {
    const ThemeColors &th = theme();
    if (!remindCount) {
        tapTarget(settingRow(36, "None yet", "Add them in the PC app", true), TT_BACK);
        return;
    }
    bool paused = remindPaused();
    int first = listFirst();
    for (int i = 0; i < listRows() && first + i < listCount(); i++) {
        int item = first + i;
        bool hl = item == listSel, on = item ? reminds[item - 1].on && !paused : paused;
        lv_obj_t *r = card(scr, 8, 34 + i * listPitch(), 464, 48, hl);
        int o = hl && !glassy ? 3 : 0;   // a border moves what's inside; keep it still
        char line[64], at[24] = "";
        if (item) {
            remindWhen(reminds[item - 1], line, sizeof(line));
            if (on && remindSt.next[item - 1]) remindAt(at, sizeof(at), remindSt.next[item - 1]);
        } else {
            snprintf(line, sizeof(line), "All quiet until tomorrow");
        }
        remindIconAt(r, item ? reminds[item - 1].icon : RI_PAUSE, 24, on ? th.accent : th.muted, 12 - o, 12 - o);
        text(r, F14, th.ink, LV_ALIGN_RIGHT_MID, -(64 - o), 0, at);
        int w = 464 - 50 - 64 - 12 - (at[0] ? textWidth(F14, at) + 8 : 0);
        lv_obj_t *n = text(r, F20, on ? th.ink : th.muted, LV_ALIGN_TOP_LEFT, 50 - o, 2 - o, item ? reminds[item - 1].name : "Pause for today");
        oneLine(n);
        lv_obj_set_width(n, w);
        lv_obj_t *l = text(r, F14, th.muted, LV_ALIGN_TOP_LEFT, 50 - o, 27 - o, line);
        oneLine(l);
        lv_obj_set_width(l, w);
        bool knob = item ? reminds[item - 1].on : paused;   // the switch keeps its place while paused
        lv_obj_t *s = box(r, 412 - o, 13 - o, 40, 22, on ? th.accent : th.line, 11);
        box(s, knob ? 21 : 3, 3, 16, 16, on ? th.surface : th.muted, 8);
        tapTarget(r, TT_LIST, item);
    }
    text(scr, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 296,
         paused ? "They come back by themselves tomorrow." : "Press to turn on or off. Change them in the PC app.");
}

static void buildList() {
    if (listKind == LIST_REMIND) {
        buildReminds();
        return;
    }
    int count = listCount();
    int first = listFirst();
    for (int i = 0; i < VISIBLE_ROWS && first + i < count; i++) {
        int item = first + i;
        char name[40], value[24] = "";
        switch (listKind) {
            case LIST_THEME:
                snprintf(name, sizeof(name), "%s", themeAt(item).name);
                if (item == themeIndex()) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_FONT:
                snprintf(name, sizeof(name), "%s", item ? themeAt(item - 1).name : "Theme's own");
                if (item - 1 == fontChoice) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_WALL:
                snprintf(name, sizeof(name), "%s", glassName(item));
                if (!strcmp(glassId(item), wallChoice)) snprintf(value, sizeof(value), "In use");
                else if (item >= glassBuiltinCount()) snprintf(value, sizeof(value), "Yours");
                break;
            case LIST_OPACITY:
            case LIST_FOG:
                snprintf(name, sizeof(name), "%d%%", item * 10);
                if (item * 10 == (listKind == LIST_FOG ? cardFog : cardOpacity)) snprintf(value, sizeof(value), "In use");
                else if (item == 0 || item == 10) snprintf(value, sizeof(value), listKind == LIST_FOG ? (item ? "Misty" : "Sharp") : item ? "Solid" : "Clear");
                break;
            case LIST_CLOCK:
                clockChoiceText(name, sizeof(name), CLOCK_CHOICES[item]);
                if (CLOCK_CHOICES[item] == clockAfterMin) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_COUNTRY: {
                const Country &c = regionCountry(item);
                snprintf(name, sizeof(name), "%s", c.name);
                if (item == (pickSlot() ? pickSlot()->country : regionCountryIdx)) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else snprintf(value, sizeof(value), "%d %s", c.count, c.count == 1 ? "city" : "cities");
                break;
            }
            case LIST_CITY: {
                const City &c = regionCountry(listCountry).cities[item];
                snprintf(name, sizeof(name), "%s", c.name);
                char off[16];
                regionOffsetText(c.tz, off, sizeof(off));
                bool current = pickSlot() ? (listCountry == pickSlot()->country && item == pickSlot()->city)
                                          : (listCountry == regionCountryIdx && item == regionCityIdx);
                snprintf(value, sizeof(value), current ? "%s  " LV_SYMBOL_OK : "%s", off);
                break;
            }
            case LIST_FOCUS:
            case LIST_BREAK: {
                int v = listKind == LIST_FOCUS ? FOCUS_CHOICES[item] : BREAK_CHOICES[item];
                snprintf(name, sizeof(name), "%d min", v);
                if (v == (listKind == LIST_FOCUS ? focusMin : breakMin)) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            }
            case LIST_ROBOT:
                snprintf(name, sizeof(name), "%s", ROBOT_CHOICES[item]);
                if (item == robotFreq) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else snprintf(value, sizeof(value), "%s", ROBOT_CHOICE_HINTS[item]);
                break;
            case LIST_SLEEP:
                snprintf(name, sizeof(name), "%s", SLEEP_CHOICES[item].name);
                if (item == sleepChoice) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_TIMER: {
                static const char *HINTS[TK_COUNT] = {"", "with laps", "", ""};
                snprintf(name, sizeof(name), "%s", TK_NAMES[item]);
                if (item == timerKind) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else if (item == TK_POMODORO) snprintf(value, sizeof(value), "Focus %d, break %d", focusMin, breakMin);
                else if (item == TK_COUNTDOWN) snprintf(value, sizeof(value), "%d min", cdMin);
                else snprintf(value, sizeof(value), "%s", HINTS[item]);
                break;
            }
            case LIST_COUNTDOWN:
                snprintf(name, sizeof(name), "%d min", CD_CHOICES[item]);
                if (CD_CHOICES[item] == cdMin) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_WORLD:
                if (item == 0) {
                    snprintf(name, sizeof(name), "How many clocks");
                    snprintf(value, sizeof(value), "%d", worldCount);
                } else {
                    snprintf(name, sizeof(name), "Clock %d", item);
                    snprintf(value, sizeof(value), "%s", world[item - 1].country >= 0 ? clockCity(world[item - 1]) : "Pick a city");
                }
                break;
            case LIST_WORLD_COUNT:
                snprintf(name, sizeof(name), "%d", item + 1);
                if (item + 1 == worldCount) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                break;
            case LIST_LOCKCLK:
                if (item == 0) {
                    snprintf(name, sizeof(name), "One clock");
                    snprintf(value, sizeof(value), lockClocks == 1 ? LV_SYMBOL_OK : "%s", city().name);
                } else if (item == 1) {
                    snprintf(name, sizeof(name), "Two clocks");
                    if (lockClocks == 2) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                } else if (item == 2) {
                    snprintf(name, sizeof(name), "Second clock");
                    if (lock2.country >= 0) snprintf(value, sizeof(value), "%s, %s", clockCity(lock2), regionCountry(lock2.country).name);
                    else snprintf(value, sizeof(value), "Pick a city");
                } else {
                    snprintf(name, sizeof(name), "Layout");
                    snprintf(value, sizeof(value), lockLayout == LAYOUT_SIDE ? "Side by side" : "Big and small");
                }
                break;
            case LIST_LOCKLAYOUT:
                snprintf(name, sizeof(name), item ? "Big and small" : "Side by side");
                if (item == lockLayout) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else snprintf(value, sizeof(value), item ? "your city first" : "two clocks the same size");
                break;
            case LIST_SCHED:
                if (!schedCount) {
                    snprintf(name, sizeof(name), "None yet");
                    snprintf(value, sizeof(value), "Add them in the PC app");
                } else {
                    char hm[16], days[24];
                    minutesText(hm, sizeof(hm), sched[item].h * 60 + sched[item].m);
                    snprintf(name, sizeof(name), "%s  %s", hm, sched[item].name);
                    schedDaysText(days, sizeof(days), sched[item].days);
                    snprintf(value, sizeof(value), "%s  %s", days, sched[item].on ? "On" : "Off");
                }
                break;
            case LIST_BLE:
                snprintf(name, sizeof(name), item ? "Off" : "On");
                if ((item == 0) == bluetoothOn) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else snprintf(value, sizeof(value), item ? "USB only" : "USB and Bluetooth");
                break;
            default:
                snprintf(name, sizeof(name), item ? "Fahrenheit" : "Celsius");
                if ((item == 1) == useFahrenheit) snprintf(value, sizeof(value), LV_SYMBOL_OK);
                else snprintf(value, sizeof(value), item ? DEG "F" : DEG "C");
                break;
        }
        tapTarget(settingRow(36 + i * 46, name, value, item == listSel, listKind == LIST_WALL || listKind == LIST_OPACITY || listKind == LIST_FOG ? 300 : 464), TT_LIST, item);
    }
    if (listKind == LIST_WALL || listKind == LIST_OPACITY || listKind == LIST_FOG) {   // the rest of the screen shows the picture
        const ThemeColors &th = theme();
        bool wall = listKind == LIST_WALL;
        if (!wall) {
            lv_obj_t *s = card(scr, 320, 36, 152, 132);
            text(s, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 10, "Sample");
            text(s, F28, th.ink, LV_ALIGN_LEFT_MID, 12, 0, "21:47");
            text(s, F14, th.ink, LV_ALIGN_BOTTOM_LEFT, 12, -12, "Like this");
        }
        lv_obj_t *c = card(scr, 320, 266, 152, 42);
        char use[64];
        if (wall) snprintf(use, sizeof(use), "Press: use %s", glassName(listSel));
        else snprintf(use, sizeof(use), "Press: use %d%%", listSel * 10);
        lv_obj_t *l = text(c, F14, th.ink, LV_ALIGN_CENTER, 0, 0, "");
        if (themeIsGlass()) setFitted(l, 140, {use, "Press to use it", "Press: use"});
        else setFitted(l, 140, {"With Frosted glass", "Frosted glass", "Glass"});
    }
}

static void buildWifiSetup() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    const char *steps[3][2] = {
        {"Join this Wi-Fi", WIFI_SETUP_AP},
        {"The setup page opens", "or go to 192.168.4.1"},
        {"Pick your network", "and enter its password"},
    };
    for (int i = 0; i < 3; i++) {
        int y = 16 + i * 62;
        lv_obj_t *dot = box(c, 16, y, 24, 24, th.accent, 12);
        char n[4];
        snprintf(n, sizeof(n), "%d", i + 1);
        text(dot, F14, th.bg, LV_ALIGN_CENTER, 0, 0, n);
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 52, y, steps[i][0]);
        text(c, i == 0 ? F20 : F14, th.ink, LV_ALIGN_TOP_LEFT, 52, y + 20, steps[i][1]);
    }
    wWifiStatus = text(c, F14, th.ink, LV_ALIGN_BOTTOM_LEFT, 16, -34, "");
    text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to cancel");
    // Scanning this joins the open setup network
    static const char QR[] = "WIFI:T:nopass;S:" WIFI_SETUP_AP ";;";
    lv_obj_t *qr = lv_qrcode_create(c);
    lv_qrcode_set_size(qr, 140);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_update(qr, QR, strlen(QR));
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 6, 0);
    lv_obj_align(qr, LV_ALIGN_TOP_RIGHT, -16, 16);
    text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -46, 180, "Scan to join");
}

static void refreshKeysStatus() {
    if (!wKeysStatus) return;
    if (lastSavedKey >= 0) {
        lv_label_set_text_fmt(wKeysStatus, LV_SYMBOL_OK " Saved key %d: %s", lastSavedKey + 1, hidKeyAction(lastSavedKey).label);
        lv_obj_set_style_text_color(wKeysStatus, col(theme().ok), 0);
    } else if (lastSavedKey == -2) {
        lv_label_set_text(wKeysStatus, LV_SYMBOL_OK " All keys reset to the original layout");
        lv_obj_set_style_text_color(wKeysStatus, col(theme().ok), 0);
    } else if (lastSavedKey == -3) {
        lv_label_set_text(wKeysStatus, LV_SYMBOL_WARNING " Press Knob 4 again to clear the password");
        lv_obj_set_style_text_color(wKeysStatus, col(theme().warn), 0);
    } else if (lastSavedKey == -4) {
        lv_label_set_text(wKeysStatus, LV_SYMBOL_OK " Password cleared. Make a new one on your phone");
        lv_obj_set_style_text_color(wKeysStatus, col(theme().ok), 0);
    } else if (!authHasPassword()) {
        lv_label_set_text(wKeysStatus, "No password yet: you'll create one on your phone");
        lv_obj_set_style_text_color(wKeysStatus, col(theme().muted), 0);
    } else {
        lv_label_set_text(wKeysStatus, "Waiting for your phone to sign in");
        lv_obj_set_style_text_color(wKeysStatus, col(theme().muted), 0);
    }
}

static void buildKeysScreen() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    if (!keysWebActive()) {
        text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 16, 20, "Wi-Fi needed");
        lv_obj_t *m = text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 56, "Keys are edited from your phone over Wi-Fi. Connect the deck first: Settings, Wi-Fi.");
        lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(m, 430);
        text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to go back");
        return;
    }
    String url = keysWebUrl(), ssid = wifiSsid();   // kept alive while the labels copy them
    const char *steps[3][2] = {{"On your phone, use the Wi-Fi", ssid.c_str()}, {"Open", "nubbdeck.local"}, {"or scan, or go to", url.c_str()}};
    for (int i = 0; i < 3; i++) {
        int y = 16 + i * 62;
        lv_obj_t *dot = box(c, 16, y, 24, 24, th.accent, 12);
        char n[4];
        snprintf(n, sizeof(n), "%d", i + 1);
        text(dot, F14, th.bg, LV_ALIGN_CENTER, 0, 0, n);
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 52, y, steps[i][0]);
        lv_obj_t *v = text(c, i == 2 ? F14 : F20, th.ink, LV_ALIGN_TOP_LEFT, 52, y + 20, steps[i][1]);
        oneLine(v);
        lv_obj_set_width(v, 230);
    }
    wKeysStatus = text(c, F14, th.ink, LV_ALIGN_BOTTOM_LEFT, 16, -34, "");
    text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to close. Press it twice to clear the password.");
    lv_obj_t *qr = lv_qrcode_create(c);
    lv_qrcode_set_size(qr, 140);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_update(qr, url.c_str(), url.length());
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 6, 0);
    lv_obj_align(qr, LV_ALIGN_TOP_RIGHT, -16, 16);
    text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -40, 180, "Scan to open");
    refreshKeysStatus();
}

static void refreshPairStatus() {
    if (!wPairStatus) return;
    const ThemeColors &th = theme();
    if (pairNotice == 1) {
        lv_label_set_text(wPairStatus, LV_SYMBOL_WARNING " Press Knob 4 again to forget all paired devices");
        lv_obj_set_style_text_color(wPairStatus, col(th.warn), 0);
    } else if (pairNotice == 2) {
        lv_label_set_text(wPairStatus, LV_SYMBOL_OK " Forgot all paired devices");
        lv_obj_set_style_text_color(wPairStatus, col(th.ok), 0);
    } else if (blePairedThisWindow() && bleConnected()) {
        lv_label_set_text(wPairStatus, LV_SYMBOL_OK " Paired and connected");
        lv_obj_set_style_text_color(wPairStatus, col(th.ok), 0);
    } else if (blePairing()) {
        uint32_t s = (blePairingLeftMs() + 999) / 1000;
        lv_label_set_text_fmt(wPairStatus, "Ready to pair: %u:%02u left", (unsigned)(s / 60), (unsigned)(s % 60));
        lv_obj_set_style_text_color(wPairStatus, col(th.accent), 0);
    } else {
        lv_label_set_text(wPairStatus, "Pairing time ran out. Press Knob 4 to go back, then try again");
        lv_obj_set_style_text_color(wPairStatus, col(th.muted), 0);
    }
}

static void buildPairScreen() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    const char *steps[3][2] = {
        {"On your laptop, phone or tablet", "Open Bluetooth settings"},
        {"Add a device, then choose", "NubbDeck"},
        {"Next time it reconnects", "by itself"},
    };
    for (int i = 0; i < 3; i++) {
        int y = 16 + i * 58;
        lv_obj_t *dot = box(c, 16, y, 24, 24, th.accent, 12);
        char n[4];
        snprintf(n, sizeof(n), "%d", i + 1);
        text(dot, F14, th.bg, LV_ALIGN_CENTER, 0, 0, n);
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 52, y, steps[i][0]);
        text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 52, y + 20, steps[i][1]);
    }
    text(c, F40, bleConnected() ? th.accent : th.muted, LV_ALIGN_TOP_RIGHT, -24, 30, LV_SYMBOL_BLUETOOTH);
    char paired[32];
    snprintf(paired, sizeof(paired), "%d paired", bleBondCount());
    text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16, 90, paired);
    wPairStatus = text(c, F14, th.ink, LV_ALIGN_BOTTOM_LEFT, 16, -34, "");
    text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -12, "Hold Knob 4 to go back. Press twice to forget devices.");
    refreshPairStatus();
}

static int settingsFirst() {
    if (touchFirst >= 0) return constrain(touchFirst, 0, SET_COUNT - VISIBLE_ROWS);
    return mode == MODE_HIGHLIGHT ? constrain(sel - 2, 0, SET_COUNT - VISIBLE_ROWS) : 0;
}

// The From anywhere row's value
static const char *remoteRowText() {
    switch (remoteState()) {
        case RS_OFF: return "Not set up";
        case RS_WAITING: return usbPcAlive() ? "On, using the cable" : "On, waiting for Wi-Fi";
        case RS_CONNECTING: return "On, connecting";
        case RS_RELAY_UP: return "On, PC not reached";
        case RS_CONNECTED: return "On, connected";
        default: return "Relay refused";
    }
}

// Settings, From anywhere: what the internet link is doing (set up from the PC app)
static void buildRemoteScreen() {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, 8, 36, 464, 276);
    RemoteState rs = remoteState();
    bool ok = rs == RS_CONNECTED, bad = rs == RS_RELAY_UP || rs == RS_ERROR;
    uint32_t tone = ok ? th.accent : bad ? th.high : th.muted;
    lv_obj_t *g = globeIcon(c, tone);
    lv_obj_set_pos(g, 16, 18);
    text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 42, 12, "From anywhere");
    const char *tag = rs == RS_OFF ? "Not set up" : ok ? "Connected" : rs == RS_RELAY_UP ? "PC not reached"
                    : rs == RS_ERROR ? "Relay refused" : rs == RS_CONNECTING ? "Connecting" : "Standing by";
    lv_obj_t *pill = text(c, F14, ok ? th.ok : bad ? th.high : th.muted, LV_ALIGN_TOP_RIGHT, -16, 15, tag);
    (void)pill;
    auto row = [&](int y, const char *name, const char *value) {
        text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, y + 4, name);
        lv_obj_t *v = text(c, F20, th.ink, LV_ALIGN_TOP_LEFT, 128, y, value);
        oneLine(v);
        lv_obj_set_width(v, 316);
    };
    char buf[48];
    if (rs == RS_OFF) {
        text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 16, 54, "Use the deck away from your PC");
        const char *steps[3] = {"Make a free relay account (HiveMQ Cloud)", "Type its details in the PC app, Options",
                                "Plug the deck in once: the PC app sends them"};
        for (int i = 0; i < 3; i++) {
            char n[4];
            snprintf(n, sizeof(n), "%d", i + 1);
            text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 88 + i * 30, n);
            lv_obj_t *v = text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 44, 88 + i * 30, steps[i]);
            oneLine(v);
            lv_obj_set_width(v, 400);
        }
        lv_obj_t *f = text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -14, "Messages are encrypted with a key only your deck and PC know.");
        oneLine(f);
        lv_obj_set_width(f, 432);
        return;
    }
    const char *head = ok ? "Your PC is reached over the internet" : rs == RS_RELAY_UP ? "The relay answers, but your PC doesn't"
                     : rs == RS_ERROR ? "The relay refused the deck's details" : rs == RS_CONNECTING ? "Connecting to the relay"
                     : usbPcAlive() ? "Plugged in: the cable is used instead" : "Waiting for Wi-Fi";
    text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 16, 54, head);
    row(84, "Relay", remoteHost());
    if (ok) {
        if (remoteRtt() >= 0) snprintf(buf, sizeof(buf), "%d ms", remoteRtt());
        else snprintf(buf, sizeof(buf), "--");
        row(116, "Round trip", buf);
        row(148, "Keys", "pressed by the PC app");
    } else if (rs == RS_RELAY_UP) {
        uint32_t ago = remotePcAgoS();
        if (ago == UINT32_MAX) snprintf(buf, sizeof(buf), "not yet");
        else if (ago < 120) snprintf(buf, sizeof(buf), "%u s ago", (unsigned)ago);
        else snprintf(buf, sizeof(buf), "%u min ago", (unsigned)(ago / 60));
        row(116, "PC last seen", buf);
        row(148, "Keys", "not sent");
    }
    const char *foot = ok ? "Plugged in by USB, the deck uses the cable instead."
                     : rs == RS_RELAY_UP ? "Check the PC is on and the NubbDeck app is running."
                     : rs == RS_ERROR ? "Check the relay details in the PC app, then send them again."
                     : "The relay is used when the deck isn't plugged into the PC.";
    lv_obj_t *f = text(c, F14, th.muted, LV_ALIGN_BOTTOM_LEFT, 16, -14, foot);
    oneLine(f);
    lv_obj_set_width(f, 432);
}

static void buildSettings() {
    if (mode == MODE_PAIR) {
        statusBar("Pair Bluetooth", true);
        buildPairScreen();
        return;
    }
    if (mode == MODE_KEYS) {
        statusBar(keysForCalendar ? "Calendar" : "Keys", true);
        buildKeysScreen();
        return;
    }
    if (mode == MODE_WIFI) {
        statusBar("Wi-Fi setup", true);
        buildWifiSetup();
        return;
    }
    if (mode == MODE_REMOTE) {
        statusBar("From anywhere", true);
        buildRemoteScreen();
        return;
    }
    if (mode == MODE_LIST) {
        statusBar(listTitle(), true);
        buildList();
        return;
    }
    statusBar("Settings", true);
    bool hl = mode == MODE_HIGHLIGHT;
    char clockBuf[12], wifiBuf[40], regionBuf[48], wallBuf[80], opBuf[32], fogBuf[32];
    snprintf(wallBuf, sizeof(wallBuf), themeIsGlass() ? "%s" : "%s, with Frosted glass", glassName(glassFind(wallChoice)));
    snprintf(opBuf, sizeof(opBuf), themeIsGlass() ? "%d%%" : "%d%%, with Frosted glass", cardOpacity);
    snprintf(fogBuf, sizeof(fogBuf), themeIsGlass() ? "%d%%" : "%d%%, with Frosted glass", cardFog);
    clockChoiceText(clockBuf, sizeof(clockBuf), clockAfterMin);
    if (wifiConnected()) snprintf(wifiBuf, sizeof(wifiBuf), "%s", wifiSsid().c_str());
    else if (wifiHasSaved()) snprintf(wifiBuf, sizeof(wifiBuf), "Connecting to %s", wifiSsid().c_str());
    else snprintf(wifiBuf, sizeof(wifiBuf), "Not set up");
    snprintf(regionBuf, sizeof(regionBuf), "%s, %s", city().name, regionCountry(regionCountryIdx).name);
    char worldBuf[64] = "";
    for (int i = 0; i < worldCount; i++) {
        if (world[i].country < 0) continue;
        size_t l = strlen(worldBuf);
        snprintf(worldBuf + l, sizeof(worldBuf) - l, "%s%s", l ? ", " : "", clockCity(world[i]));
    }
    if (!worldBuf[0]) snprintf(worldBuf, sizeof(worldBuf), "None");
    char lockBuf[48];
    if (lockClocks == 2 && lock2.country >= 0) snprintf(lockBuf, sizeof(lockBuf), "Two: %s and %s", city().name, clockCity(lock2));
    else snprintf(lockBuf, sizeof(lockBuf), "One clock");
    char calBuf[40];
    if (!calLinked()) {
        snprintf(calBuf, sizeof(calBuf), "Link it from your phone");
    } else {
        static CalData cd;
        calGet(cd);
        time_t now = time(nullptr);
        struct tm nt, et;
        localtime_r(&now, &nt);
        int today = 0;
        for (int i = 0; i < cd.count; i++) {
            localtime_r(&cd.ev[i].start, &et);
            if (et.tm_yday == nt.tm_yday && et.tm_year == nt.tm_year) today++;
        }
        if (cd.state == CAL_LOADING) snprintf(calBuf, sizeof(calBuf), "Loading");
        else if (cd.state == CAL_ERROR) snprintf(calBuf, sizeof(calBuf), "Couldn't load");
        else snprintf(calBuf, sizeof(calBuf), "Linked, %d event%s today", today, today == 1 ? "" : "s");
    }
    char schedBuf[40];
    schedNextText(schedBuf, sizeof(schedBuf));
    char remindBuf[40];
    remindNextText(remindBuf, sizeof(remindBuf));
    char notesBuf[32];
    if (noteCount) snprintf(notesBuf, sizeof(notesBuf), "%d new, %d kept", notesUnread(), noteCount);
    else snprintf(notesBuf, sizeof(notesBuf), "None yet");
    const struct { const char *n, *v; } rows[SET_COUNT] = {
        {"Theme", theme().name},
        {"Font", fontChoice < 0 ? "Theme's own" : themeAt(fontChoice).name},
        {"Wallpaper", wallBuf},
        {"Card opacity", opBuf},
        {"Fog", fogBuf},
        {"Clock after", clockBuf},
        {"Robot face", ROBOT_CHOICES[robotFreq]},
        {"Night sleep", SLEEP_CHOICES[sleepChoice].name},
        {"Lock screen clocks", lockBuf},
        {"Calendar", calBuf},
        {"Notifications", notesBuf},
        {"World clocks", worldBuf},
        {"Keys", "Edit from your phone"},
        {"Scheduled keys", schedBuf},
        {"Reminders", remindBuf},
        {"Bluetooth", !bluetoothOn ? "Off" : bleConnected() ? "On, connected" : "On"},
        {"Pair Bluetooth", "Add a laptop, phone or tablet"},
        {"Wi-Fi", wifiBuf},
        {"Region", regionBuf},
        {"Temperature", useFahrenheit ? DEG "F" : DEG "C"},
        {"From anywhere", remoteRowText()},
        {"Touch", "Recalibrate"},
        {"About", "NubbDeck, who made it"},
    };
    int first = settingsFirst();
    for (int i = 0; i < VISIBLE_ROWS; i++) {
        int r = first + i;
        tapTarget(settingRow(36 + i * 46, rows[setOrder[r]].n, rows[setOrder[r]].v, hl && r == sel), TT_SEL, r);
    }
}

// Timer page items the highlighter moves between. Stop 0 is the card's title, which opens
// the timer menu; the rest are the controls of the timer shown.
enum { TM_TITLE, TM_START, TM_RESET, TM_FOCUS, TM_BREAK, TM_COUNT };
enum { SW_START = 1, SW_LAP, SW_RESET, SW_COUNT };
enum { CD_START = 1, CD_RESET, CD_LENGTH, CD_COUNT };

static int worldRows();
static int timerStops() {
    switch (timerKind) {
        case TK_POMODORO: return TM_COUNT;
        case TK_STOPWATCH: return SW_COUNT;
        case TK_COUNTDOWN: return CD_COUNT;
        default: return 1 + worldRows();   // the title, then each clock (Knob 4 scrolls through them)
    }
}

// The title chip: the timer's icon, its name and an arrow
static lv_obj_t *timerChip(lv_obj_t *parent, int x, int y, bool hl) {
    const ThemeColors &th = theme();
    lv_obj_t *chip = box(parent, x, y, 40, 32, th.bg, 16);
    lv_obj_set_style_border_color(chip, col(hl ? th.accent : th.line), 0);
    lv_obj_set_style_border_width(chip, hl ? 3 : 1, 0);
    lv_obj_t *ic = text(chip, F14, th.ink, LV_ALIGN_LEFT_MID, 10, 0, TK_ICONS[timerKind]);
    lv_obj_t *nm = text(chip, F14, th.ink, LV_ALIGN_LEFT_MID, 0, 0, TK_NAMES[timerKind]);
    lv_obj_update_layout(ic);
    lv_obj_align(nm, LV_ALIGN_LEFT_MID, 10 + lv_obj_get_width(ic) + 6, 0);
    lv_obj_t *ar = text(chip, F14, th.muted, LV_ALIGN_LEFT_MID, 0, 0, LV_SYMBOL_RIGHT);
    lv_obj_update_layout(nm);
    int x2 = lv_obj_get_x(nm) + lv_obj_get_width(nm) + 6;
    lv_obj_align(ar, LV_ALIGN_LEFT_MID, x2, 0);
    lv_obj_update_layout(ar);
    lv_obj_set_width(chip, x2 + lv_obj_get_width(ar) + 10);
    return chip;
}

struct Control { const char *icon, *name, *sub; };

// The row of controls under the card. Stop i + 1 is control i.
static void timerControls(int x, int y, int w, int h, const Control *items, int n) {
    const ThemeColors &th = theme();
    int bw = (w - (n - 1) * 8) / n;
    for (int i = 0; i < n; i++) {
        lv_obj_t *b = card(scr, x + i * (bw + 8), y, bw, h, stopOn(ST_TIMER, i + 1));
        tapStop(b, ST_TIMER, i + 1);
        bool sub = items[i].sub && items[i].sub[0];
        if (h < 80) {   // one row high: the icon, then the name (with its length, when it fits)
            text(b, F20, th.ink, LV_ALIGN_TOP_MID, 0, 7, items[i].icon);
            lv_obj_t *l = text(b, F14, th.ink, LV_ALIGN_TOP_MID, 0, 36, "");
            char both[32];
            snprintf(both, sizeof(both), "%s %s", items[i].name, sub ? items[i].sub : "");
            if (sub) setFitted(l, bw - 8, {both, items[i].name});
            else lv_label_set_text(l, items[i].name);
            continue;
        }
        int top = (h - 88) / 2;
        text(b, F28, th.ink, LV_ALIGN_TOP_MID, 0, top + (sub ? 8 : 14), items[i].icon);
        text(b, F14, th.ink, LV_ALIGN_TOP_MID, 0, top + (sub ? 44 : 52), items[i].name);
        if (sub) text(b, F14, th.muted, LV_ALIGN_TOP_MID, 0, top + 62, items[i].sub);
    }
}

// The time on the Timer page, kept current by refreshValues (and more often for the stopwatch)
static void refreshTimerView() {
    if (!wTimerTime) return;
    char tb[16], tenth[4];
    if (timerKind == TK_STOPWATCH) {
        swText(tb, sizeof(tb), tenth, sizeof(tenth), swElapsed());
        lv_label_set_text(wTimerTime, tb);
        if (wTimerTenth) {
            lv_label_set_text(wTimerTenth, tenth);
            lv_obj_update_layout(wTimerTime);
            const lv_font_t *f = lv_obj_get_style_text_font(wTimerTime, 0);
            int base = lv_obj_get_y(wTimerTime) + lv_font_get_line_height(f) - f->base_line;
            lv_obj_set_pos(wTimerTenth, lv_obj_get_x(wTimerTime) + lv_obj_get_width(wTimerTime) + 2,
                           base - (lv_font_get_line_height(F40) - F40->base_line));
        }
    } else if (timerKind == TK_COUNTDOWN) {
        uint32_t left = cdRemaining(), total = (uint32_t)cdMin * 60000UL;
        msText(tb, sizeof(tb), left);
        lv_label_set_text(wTimerTime, tb);
        if (wTimerBar) lv_bar_set_value(wTimerBar, (int)((total - LV_MIN(left, total)) * 100ULL / total), LV_ANIM_OFF);
    } else {
        timerText(tb, sizeof(tb));
        lv_label_set_text(wTimerTime, tb);
        uint32_t total = phaseMs(phase);
        if (wTimerBar) lv_bar_set_value(wTimerBar, (int)((total - LV_MIN(timerRemaining(), total)) * 100ULL / total), LV_ANIM_OFF);
    }
}

// Local time in another city: TZ is switched for a moment and put back
static void cityTime(const char *tz, time_t now, struct tm &out) {
    calTzLock();   // the calendar task reads local time too
    setTz(tz);
    localtime_r(&now, &out);
    setTz(city().tz);
    calTzUnlock();
}

static void worldRow(int y, const City &c, bool here, bool hl = false) {
    const ThemeColors &th = theme();
    time_t now = time(nullptr);
    struct tm ht, ct;
    localtime_r(&now, &ht);
    cityTime(c.tz, now, ct);
    int dayDiff = ct.tm_year == ht.tm_year ? ct.tm_yday - ht.tm_yday : (ct.tm_year > ht.tm_year ? 1 : -1);
    int diffMin = dayDiff * 1440 + (ct.tm_hour * 60 + ct.tm_min) - (ht.tm_hour * 60 + ht.tm_min);
    lv_obj_t *r = card(scr, 8, y, 462, 50, hl);
    weatherIconAt(r, (ct.tm_hour >= 6 && ct.tm_hour < 18) ? WX_SUNNY : WX_NIGHT, 32, 12, 9);
    lv_obj_t *nm = text(r, F20, th.ink, LV_ALIGN_TOP_LEFT, 56, 3, c.name);
    char sub[40], off[16];
    if (here) snprintf(off, sizeof(off), "Here");
    else if (diffMin == 0) snprintf(off, sizeof(off), "same time");
    else if (diffMin % 60 == 0) snprintf(off, sizeof(off), "%+d h", diffMin / 60);
    else snprintf(off, sizeof(off), "%s%d:%02d h", diffMin < 0 ? "-" : "+", abs(diffMin) / 60, abs(diffMin) % 60);
    snprintf(sub, sizeof(sub), "%s, %s", dayDiff == 0 ? "Today" : dayDiff > 0 ? "Tomorrow" : "Yesterday", off);
    text(r, F14, th.muted, LV_ALIGN_TOP_LEFT, 56, 27, sub);
    char hm[12];
    int h = ct.tm_hour % 12;
    snprintf(hm, sizeof(hm), "%d:%02d %s", h ? h : 12, ct.tm_min, ct.tm_hour >= 12 ? "PM" : "AM");
    lv_obj_t *tm = text(r, F28, th.ink, LV_ALIGN_RIGHT_MID, -14, 0, hm);
    lv_obj_update_layout(tm);
    int room = 462 - 14 - lv_obj_get_width(tm) - 12 - 56;   // a long city name stops short of the time
    oneLine(nm);
    lv_obj_set_width(nm, LV_MIN(textWidth(F20, c.name) + 1, room));
}

// The deck's own city, then each world clock that has a city
static int worldRows() {
    int n = 1;
    for (int i = 0; i < worldCount; i++) if (world[i].country >= 0) n++;
    return n;
}

static const int WORLD_SHOWN = 4;   // rows that fit under the title card

static void buildWorld(bool hl) {
    const ThemeColors &th = theme();
    int total = worldRows();
    int on = hl && sel > TM_TITLE ? sel - 1 : -1;   // the highlighted row, if any
    lv_obj_t *c = card(scr, 8, 36, 464, 48);
    lv_obj_t *chip = timerChip(c, 8, 8, hl && sel == TM_TITLE);
    tapTarget(chip, TT_SEL, TM_TITLE);
    lv_obj_update_layout(chip);
    // The hint on the right, in the room the chip leaves: the longest form that fits
    int room = 464 - 12 - (8 + lv_obj_get_width(chip) + 12);
    lv_obj_t *hd = text(c, F14, th.muted, LV_ALIGN_RIGHT_MID, -12, 0, "");
    oneLine(hd);
    lv_obj_set_width(hd, room);
    lv_obj_set_style_text_align(hd, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(hd, LV_ALIGN_RIGHT_MID, -12, 0);
    char a[48], b[48], d[48];
    if (on >= 0) {
        snprintf(a, sizeof(a), "Clock %d of %d", on + 1, total);
        setFitted(hd, room, {a});
    } else if (total > WORLD_SHOWN) {
        snprintf(a, sizeof(a), "%d clocks: press, then turn Knob 4", total);
        snprintf(b, sizeof(b), "%d clocks: press Knob 4", total);
        snprintf(d, sizeof(d), "%d clocks", total);
        setFitted(hd, room, {a, b, d});
    } else {
        setFitted(hd, room, {"Cities: Settings, World clocks", "Set cities in Settings", "Cities in Settings"});
    }
    // Keep the highlighted row in view, one row of context above it where there's room
    int first = on < 0 ? 0 : constrain(on - 1, 0, max(0, total - WORLD_SHOWN));
    int row = 0, shown = 0;
    auto place = [&](const City &cc, bool here) {
        if (row >= first && shown < WORLD_SHOWN) {
            worldRow(92 + shown * 54, cc, here, row == on);
            shown++;
        }
        row++;
    };
    place(city(), true);
    for (int i = 0; i < worldCount; i++)
        if (world[i].country >= 0) place(regionCountry(world[i].country).cities[world[i].city], false);
    if (total > WORLD_SHOWN) {   // scroll bar: where the shown rows sit in the whole list
        const int trackH = 212;
        lv_obj_t *track = box(scr, 474, 92, 4, trackH, th.line, 2);
        box(track, 0, trackH * first / total, 4, max(12, trackH * WORLD_SHOWN / total), th.accent, 2);
    }
}

// The big timer card: its title (the timer menu), the time, what's next
static void timerCard(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, x, y, w, h);
    tapStop(timerChip(c, 14, 10, stopOn(ST_TIMER, TM_TITLE)), ST_TIMER, TM_TITLE);
    char buf[48];
    if (timerKind == TK_WORLD) {   // on another page: the clocks themselves need the whole Timer page
        text(c, F20, th.ink, LV_ALIGN_LEFT_MID, 16, 0, "World clocks");
        text(c, F14, th.muted, LV_ALIGN_LEFT_MID, 16, 28, "They're on the Timer page");
        return;
    }

    if (timerKind == TK_STOPWATCH) {
        text(c, F14, swRunning ? th.accent : th.muted, LV_ALIGN_TOP_RIGHT, -16, 18, swRunning ? "Running" : swElapsed() ? "Paused" : "Ready");
        wTimerTime = text(c, D96, th.ink, LV_ALIGN_TOP_LEFT, 14, 46, "");
        wTimerTenth = text(c, F40, th.muted, LV_ALIGN_TOP_LEFT, 0, 0, "");
        for (int i = 0; i < SW_LAPS_SHOWN && i < swLapCount; i++) {
            char lt[16], ln[12];
            uint32_t ms = swLaps[i];
            snprintf(lt, sizeof(lt), "%u:%02u.%u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms / 100 % 10));
            snprintf(ln, sizeof(ln), "Lap %d", swLapCount - i);
            text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -86, 62 + i * 22, ln);
            text(c, F14, th.ink, LV_ALIGN_TOP_RIGHT, -16, 62 + i * 22, lt);
        }
        return;
    }

    if (timerKind == TK_COUNTDOWN) {
        snprintf(buf, sizeof(buf), "of %d:00", cdMin);
        text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16, 18, buf);
        wTimerTime = text(c, D96, th.ink, LV_ALIGN_TOP_LEFT, 14, 46, "");
        if (cdRunning) {
            time_t end = time(nullptr) + (cdRemaining() + 999) / 1000;
            struct tm t;
            localtime_r(&end, &t);
            int h = t.tm_hour % 12;
            snprintf(buf, sizeof(buf), "Ends at %d:%02d %s", h ? h : 12, t.tm_min, t.tm_hour >= 12 ? "PM" : "AM");
        } else {
            snprintf(buf, sizeof(buf), cdActive() ? "Paused" : "Ready");
        }
        wTimerSide = text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16, 100, buf);
        wTimerBar = bar(c, 16, h - 30, w - 32, 10, 0, col(th.warn));
        return;
    }

    // Pomodoro: the phase and session dots sit to the right of the title
    uint32_t pc = phaseColor(phase);
    for (int i = 0; i < SESSIONS_PER_ROUND; i++) {
        lv_obj_t *d = box(c, 464 - 16 - (SESSIONS_PER_ROUND - i) * 18 + 6, 20, 12, 12, i < sessionsDone ? pc : th.line, 6);
        if (i == sessionsDone && phase == PH_FOCUS) {
            lv_obj_set_style_bg_color(d, col(th.surface), 0);
            lv_obj_set_style_border_color(d, col(pc), 0);
            lv_obj_set_style_border_width(d, 2, 0);
        }
    }
    if (phase == PH_FOCUS && !timerActive() && sessionsDone == 0) snprintf(buf, sizeof(buf), "Ready");
    else snprintf(buf, sizeof(buf), "Session %d of %d", LV_MIN(sessionsDone + (phase == PH_FOCUS ? 1 : 0), SESSIONS_PER_ROUND), SESSIONS_PER_ROUND);
    lv_obj_t *sess = text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16 - SESSIONS_PER_ROUND * 18 - 4, 18, buf);
    lv_obj_t *ph = text(c, F20, pc, LV_ALIGN_TOP_LEFT, 0, 0, phaseName(phase));
    lv_obj_update_layout(sess);
    lv_obj_align_to(ph, sess, LV_ALIGN_OUT_LEFT_MID, -10, 0);

    wTimerTime = text(c, D96, th.ink, LV_ALIGN_TOP_LEFT, 14, 46, "");
    if (phase == PH_FOCUS) {
        bool longNext = sessionsDone + 1 >= SESSIONS_PER_ROUND;
        snprintf(buf, sizeof(buf), "Then a %d min %sbreak", longNext ? LONG_BREAK_MIN : breakMin, longNext ? "long " : "");
    } else {
        snprintf(buf, sizeof(buf), "Then focus for %d min", focusMin);
    }
    lv_obj_t *next = text(c, F14, th.muted, LV_ALIGN_TOP_RIGHT, -16, 100, buf);
    lv_obj_set_style_text_align(next, LV_TEXT_ALIGN_RIGHT, 0);
    wTimerBar = bar(c, 16, h - 30, w - 32, 10, 0, col(pc));
}

// The timer's buttons: Start or Pause, Reset, and the lengths
static void timerButtonsBlock(int x, int y, int w, int h) {
    if (timerKind == TK_STOPWATCH) {
        Control items[] = {{swRunning ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, swRunning ? "Pause" : swElapsed() ? "Resume" : "Start", ""},
                           {LV_SYMBOL_PLUS, "Lap", ""}, {LV_SYMBOL_REFRESH, "Reset", ""}};
        timerControls(x, y, w, h, items, 3);
    } else if (timerKind == TK_COUNTDOWN) {
        char lenSub[12];
        snprintf(lenSub, sizeof(lenSub), "%d min", cdMin);
        Control items[] = {{cdRunning ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, cdRunning ? "Pause" : cdActive() ? "Resume" : "Start", ""},
                           {LV_SYMBOL_REFRESH, "Reset", ""}, {LV_SYMBOL_EDIT, "Length", lenSub}};
        timerControls(x, y, w, h, items, 3);
    } else if (timerKind == TK_POMODORO) {
        char focusSub[12], breakSub[12];
        snprintf(focusSub, sizeof(focusSub), "%d min", focusMin);
        snprintf(breakSub, sizeof(breakSub), "%d min", breakMin);
        Control items[] = {{timerRunning ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, timerRunning ? "Pause" : timerActive() ? "Resume" : "Start", ""},
                           {LV_SYMBOL_REFRESH, "Reset", ""}, {LV_SYMBOL_BELL, "Focus", focusSub}, {LV_SYMBOL_LOOP, "Break", breakSub}};
        timerControls(x, y, w, h, items, 4);
    } else {
        lv_obj_t *c = card(scr, x, y, w, h);
        text(c, F14, theme().muted, LV_ALIGN_CENTER, 0, 0, "World clocks have no buttons");
    }
}

// A small timer: which one, its state and the time; a press opens the Timer page
static void timerSmall(int x, int y, int w, int h) {
    const ThemeColors &th = theme();
    lv_obj_t *c = card(scr, x, y, w, h, stopOn(ST_TPAGE));
    tapStop(c, ST_TPAGE);
    bool run = timerKind == TK_POMODORO ? timerRunning : timerKind == TK_COUNTDOWN ? cdRunning : swRunning;
    bool begun = timerKind == TK_POMODORO ? timerActive() : timerKind == TK_COUNTDOWN ? cdActive() : swElapsed() > 0;
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 12, 6, timerKind == TK_POMODORO ? phaseName(phase) : TK_NAMES[timerKind]);
    if (timerKind == TK_WORLD) {
        text(c, F14, th.ink, LV_ALIGN_TOP_LEFT, 12, 32, "Open the Timer page");
        return;
    }
    text(c, F14, run ? th.accent : th.muted, LV_ALIGN_TOP_RIGHT, -12, 6, run ? "Running" : begun ? "Paused" : "Ready");
    bool small = h < 100;
    wTimerTime = text(c, small ? F28 : F40, th.ink, LV_ALIGN_TOP_LEFT, 12, small ? 25 : 42, "");
    if (!small && timerKind != TK_STOPWATCH)
        wTimerBar = bar(c, 12, h - 22, w - 24, 8, 0, col(timerKind == TK_COUNTDOWN ? th.warn : phaseColor(phase)));
}

// ---- A page made of blocks (Home, Monitor, Sounds, Timer) ----

static void findStops() {
    stopCount = 0;
    auto add = [](StopKind k, int idx) { if (stopCount < STOPS_MAX) stops[stopCount++] = {k, (uint8_t)idx}; };
    if (page >= LAY_PAGES) return;
    if (page == PAGE_TIMER && timerKind == TK_WORLD) {   // buildWorld: the title, then each clock
        for (int i = 0; i < timerStops(); i++) add(ST_TIMER, i);
        return;
    }
    const PageLayout &l = layoutOf(page);
    for (int i = 0; i < l.n; i++) {
        switch (l.b[i].kind) {
            case BK_WEATHER: add(ST_FORECAST, 0); break;
            case BK_NOTES: add(ST_NOTES, 0); break;
            case BK_CPU: add(ST_MON, MON_CPU); break;
            case BK_GPU: add(ST_MON, MON_GPU); break;
            case BK_RAM: add(ST_MON, MON_RAM); break;
            case BK_NET: add(ST_MON, MON_NET); break;
            case BK_FPS: add(ST_MON, MON_FPS); break;
            case BK_SOUNDS: for (int k = 0; k < SOUND_COUNT; k++) add(ST_SOUND, k); break;
            case BK_TIMER:
                if (l.b[i].h >= 3) add(ST_TIMER, TM_TITLE);
                else add(ST_TPAGE, 0);
                break;
            case BK_TBTNS:
                if (timerKind != TK_WORLD) for (int k = 1; k < timerStops(); k++) add(ST_TIMER, k);
                break;
            default: break;
        }
    }
}

static void blockRect(const LayBlock &b, int &x, int &y, int &w, int &h) {
    x = 8 + (b.c * 472 + 3) / LAY_COLS;
    w = 8 + ((b.c + b.w) * 472 + 3) / LAY_COLS - 8 - x;
    y = 36 + b.r * 71;
    h = b.h * 71 - 8;
}

static void buildPage() {
    const ThemeColors &th = theme();
    if (page == PAGE_TIMER && timerKind == TK_WORLD) {   // as many clocks as fit: the whole page
        statusBar("Timer", true);
        buildWorld(mode == MODE_HIGHLIGHT);
        return;
    }
    statusBar(PAGE_NAMES[page], !layoutHas(page, BK_CLOCK));
    PageLayout l = layoutOf(page);
    if (!l.n) {
        text(scr, F20, th.ink, LV_ALIGN_CENTER, 0, -6, "This page is empty");
        text(scr, F14, th.muted, LV_ALIGN_CENTER, 0, 22, "Add blocks in the PC app: Deck layout");
        return;
    }
    // On Sounds the song shows only while there's music; the tiles under or over it take its room
    int song = -1, tiles = -1;
    for (int i = 0; i < l.n; i++) {
        if (l.b[i].kind == BK_SONG) song = i;
        if (l.b[i].kind == BK_SOUNDS) tiles = i;
    }
    if (page == PAGE_SOUNDS && song >= 0 && tiles >= 0 && !(musicActive() && musicOnSoundsOn)) {
        LayBlock &a = l.b[song], &b = l.b[tiles];
        if (a.c == b.c && a.w == b.w && (a.r + a.h == b.r || b.r + b.h == a.r)) {
            b.r = LV_MIN(a.r, b.r);
            b.h += a.h;
            a.kind = BK_COUNT;   // not drawn
        }
    }
    for (int i = 0; i < l.n; i++) {
        int x, y, w, h;
        blockRect(l.b[i], x, y, w, h);
        switch (l.b[i].kind) {
            case BK_CLOCK: clockBlock(x, y, w, h); break;
            case BK_WEATHER: weatherBlock(x, y, w, h); break;
            case BK_NOTES: notesBlock(x, y, w, h); break;
            case BK_CAL: calBlock(x, y, w, h); break;
            case BK_SONG: songBlock(x, y, w, h); break;
            case BK_CPU:
            case BK_GPU:
            case BK_RAM: partBlock(l.b[i].kind, x, y, w, h); break;
            case BK_NET: netBlock(x, y, w, h); break;
            case BK_FPS: fpsBlock(x, y, w, h); break;
            case BK_SOUNDS: soundsBlock(x, y, w, h); break;
            case BK_TIMER:
                if (l.b[i].h >= 3) timerCard(x, y, w, h);
                else timerSmall(x, y, w, h);
                break;
            case BK_TBTNS: timerButtonsBlock(x, y, w, h); break;
            default: break;
        }
    }
}

// Lock screen stack: time, then the date, then the weather line (and the timer pill if it's running)
static const int LOCK_DATE_GAP = 4, LOCK_WEATHER_GAP = 14, LOCK_WEATHER_H = 40, LOCK_PILL_GAP = 12, LOCK_PILL_H = 30;

static int lockBelowClock() {
    return LOCK_DATE_GAP + lv_font_get_line_height(F20) + LOCK_WEATHER_GAP + LOCK_WEATHER_H +
           (musicOnLock() ? LOCK_PILL_GAP + LOCK_PILL_H : 0) + (pillKind() != PILL_NONE ? LOCK_PILL_GAP + LOCK_PILL_H : 0);
}

static int lockTop() {
    return (SCREEN_H - (lv_font_get_line_height(D120) + lockBelowClock())) / 2;
}

static const char *DAY_NAMES[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *MONTH_NAMES[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static void buildRobotLock() {
    const ThemeColors &th = theme();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lockRobot = robotCreate(scr, robotExpr, 0, 30, 1.0f, th.accent, 0x000000, robotShowMs());
    char hm[8], line[64];
    bool pm;
    struct tm t;
    clockText(hm, sizeof(hm), pm, t);
    snprintf(line, sizeof(line), "%s %s    %s, %d %s", hm, pm ? "PM" : "AM", DAY_NAMES[t.tm_wday % 7], t.tm_mday, MONTH_NAMES[t.tm_mon % 12]);
    text(scr, F20, th.muted, LV_ALIGN_BOTTOM_MID, 0, -24, line);
}

// True during the night-sleep hours (or while forced on for testing)
// The deck starts asleep: the robot dozes until Knob 4 is pressed (keys and knobs work meanwhile)
static bool bootSleep = true;

// The sleep hours themselves (reminders stay quiet then)
static bool nightHours() {
    if (forceNight) return true;
    int from = SLEEP_CHOICES[sleepChoice].from, to = SLEEP_CHOICES[sleepChoice].to;
    if (from < 0) return false;
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    int h = t.tm_hour;
    return from <= to ? (h >= from && h < to) : (h >= from || h < to);   // e.g. 23 to 6 wraps midnight
}

static bool nightNow() { return bootSleep || nightHours(); }

// A colour at a fraction of its brightness: the backlight can't dim, so the night screen draws darker
static uint32_t dimmed(uint32_t c, float f) {
    uint32_t r = ((c >> 16) & 0xFF) * f, g = ((c >> 8) & 0xFF) * f, b = (c & 0xFF) * f;
    return (r << 16) | (g << 8) | b;
}

// Night screen: a big dim clock, the date, a small sleeping robot in the corner, and one line
// with the weather, the next calendar event and new notifications. Everything is drawn dark.
static const int SLEEP_INFO_Y = 248, SLEEP_INFO_H = 48;
static lv_obj_t *flexText(lv_obj_t *parent, const lv_font_t *f, uint32_t c, const char *s);

// One dim part of the info line; a small dot goes between parts
static lv_obj_t *sleepPart(lv_obj_t *row, uint32_t c, const char *s) {
    if (lv_obj_get_child_count(row) > 0) {
        lv_obj_t *d = lv_obj_create(row);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 4, 4);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(d, col(dimmed(theme().muted, 0.45f)), 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    }
    return flexText(row, F14, c, s);
}

static void sleepInfoFill() {
    if (!wSleepInfo) return;
    const ThemeColors &th = theme();
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    WeatherData w = weatherGet();
    int unread = notesUnread();
    static CalData cd;
    bool cal = calLinked();
    if (cal) calGet(cd);
    // Redraw only when something shown changes (this runs with the clock, every second)
    uint32_t key = weatherVersion() * 2654435761u ^ (cal ? calVersion() * 40503u : 7u) ^ (uint32_t)unread * 97u ^
                   (uint32_t)(now / 60) * 13u ^ (uint32_t)batteryPercent() * 1009u;
    if (key == sleepInfoKey) return;
    sleepInfoKey = key;
    uint32_t ink = dimmed(th.ink, 0.5f), mut = dimmed(th.muted, 0.6f);
    if (wSleepBatt) {
        char b[24];
        batteryText(b, sizeof(b));
        lv_label_set_text(wSleepBatt, b);
    }
    lv_obj_t *row = wSleepInfo;
    lv_obj_clean(row);
    char buf[80];
    // Weather: after midnight the day ahead is today; in the evening it's tomorrow
    int di = t.tm_hour < 12 ? 0 : 1;
    if (w.valid && w.days[di].wday >= 0) {
        lv_obj_t *ic = lv_obj_create(row);
        lv_obj_remove_style_all(ic);
        lv_obj_set_size(ic, 32, 32);
        WeatherKind k = weatherKind(w.days[di].code, true);
        const wx_icon_t &wi = WX_ICONS[k];
        uint32_t acc = (k == WX_SUNNY || k == WX_PARTLY || k == WX_STORM) ? SUN_COLOR : WATER_COLOR;
        tinted(ic, wi.main32, ink, 0, 0);
        tinted(ic, wi.acc32, dimmed(acc, 0.45f), 0, 0);
        snprintf(buf, sizeof(buf), "%d" DEG " / %d" DEG " %s", (int)lroundf(w.days[di].hi), (int)lroundf(w.days[di].lo),
                 di == 0 ? "today" : "tomorrow");
        flexText(row, F14, ink, buf);
    }
    // The next event that hasn't started yet
    if (cal) {
        for (int i = 0; i < cd.count; i++) {
            if (cd.ev[i].start <= now) continue;
            char at[12];
            timeText(at, sizeof(at), cd.ev[i].start);
            snprintf(buf, sizeof(buf), "%s %s", at, cd.ev[i].title);
            lv_obj_t *l = sleepPart(row, ink, buf);
            lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
            lv_obj_set_style_max_width(l, 190, 0);
            break;
        }
    }
    if (unread > 0) {
        snprintf(buf, sizeof(buf), "%d new", unread);
        sleepPart(row, dimmed(th.accent, 0.6f), buf);
    }
    if (lv_obj_get_child_count(row) == 0) {
        if (wifiConnected()) lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
        else flexText(row, F14, mut, LV_SYMBOL_WIFI "  No Wi-Fi");
    }
    if (lv_obj_get_child_count(row) > 0) lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
}

static void sleepLineText() {
    if (!wSleepLine) return;
    char hm[8];
    bool pm;
    struct tm t;
    clockText(hm, sizeof(hm), pm, t);
    lv_label_set_text(wSleepLine, hm);
    lv_label_set_text(wSleepAmPm, pm ? "PM" : "AM");
    lv_label_set_text_fmt(wSleepDate, "%s, %d %s", DAY_NAMES[t.tm_wday % 7], t.tm_mday, MONTH_NAMES[t.tm_mon % 12]);
    // Keep the time and AM/PM together, on the time's baseline, centred above the date
    lv_obj_update_layout(wSleepLine);
    lv_obj_update_layout(wSleepAmPm);
    const lv_font_t *f = lv_obj_get_style_text_font(wSleepLine, 0), *af = lv_obj_get_style_text_font(wSleepAmPm, 0);
    int lh = lv_font_get_line_height(f), amAbove = lv_font_get_line_height(af) - af->base_line;
    int cw = lv_obj_get_width(wSleepLine), aw = lv_obj_get_width(wSleepAmPm);
    int dateY = lv_obj_get_y(wSleepDate);
    int y0 = dateY - 4 - lh, x0 = (SCREEN_W - (cw + 10 + aw)) / 2;
    lv_obj_set_pos(wSleepLine, x0, y0);
    lv_obj_set_pos(wSleepAmPm, x0 + cw + 10, y0 + lh - f->base_line - amAbove);
    sleepInfoFill();
}

static void buildSleepLock() {
    const ThemeColors &th = theme();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    int dateY = SLEEP_INFO_Y - 16 - lv_font_get_line_height(F20);
    wSleepLine = text(scr, D120, dimmed(th.ink, 0.4f), LV_ALIGN_TOP_LEFT, 0, 0, "");
    wSleepAmPm = text(scr, F28, dimmed(th.muted, 0.6f), LV_ALIGN_TOP_LEFT, 0, 0, "");
    wSleepDate = text(scr, F20, dimmed(th.muted, 0.6f), LV_ALIGN_TOP_MID, 0, dateY, "");
    lockRobot = robotCreate(scr, RB_ASLEEP, 4, 0, 0.3f, dimmed(th.accent, 0.45f), 0x000000, 0);
    wSleepBatt = text(scr, F14, dimmed(th.muted, 0.45f), LV_ALIGN_TOP_RIGHT, -16, 12, "");
    // The info line: a dark pill with the parts in a row
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 24, SLEEP_INFO_Y);
    lv_obj_set_size(row, SCREEN_W - 48, SLEEP_INFO_H);
    lv_obj_set_style_bg_color(row, col(0x0A0C10), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(row, col(0x171A20), 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_radius(row, 12, 0);
    lv_obj_set_style_pad_hor(row, 14, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    wSleepInfo = row;
    sleepInfoKey = 0;
    sleepLineText();
}

// ---- Two clocks on the lock screen ----


static lv_obj_t *flexBox(lv_obj_t *parent, lv_flex_flow_t flow, int gap, lv_flex_align_t cross = LV_FLEX_ALIGN_CENTER) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(o, flow);
    lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, cross, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(o, gap, 0);
    return o;
}

static lv_obj_t *flexText(lv_obj_t *parent, const lv_font_t *f, uint32_t c, const char *s) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, col(c), 0);
    lv_label_set_text(l, s);
    return l;
}

// The weather line under the clocks (same as the one-clock lock screen)
static void lockWeatherRow(lv_obj_t *parent) {
    const ThemeColors &th = theme();
    lv_obj_t *row = flexBox(parent, LV_FLEX_FLOW_ROW, 12);
    lv_obj_set_height(row, 40);
    WeatherData w = weatherGet();
    if (w.valid) {
        lv_obj_t *ic = lv_obj_create(row);
        lv_obj_remove_style_all(ic);
        lv_obj_set_size(ic, 40, 40);
        weatherIcon(ic, weatherKind(w.code, w.day), false, 0, 0);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d" DEG, (int)lroundf(w.temp));
        flexText(row, F28, th.ink, buf);
        flexText(row, F20, th.muted, weatherName(w.code, w.day));
    } else {
        flexText(row, F20, th.muted, wifiConnected() ? "Updating weather" : LV_SYMBOL_WIFI "  No weather");
    }
}

static int dayDiffTo(const struct tm &ct, const struct tm &ht) {
    return ct.tm_year == ht.tm_year ? ct.tm_yday - ht.tm_yday : (ct.tm_year > ht.tm_year ? 1 : -1);
}

static time_t lockClockMinute = 0;   // the minute the two clocks show; 0 = draw now

static void lockClockTexts() {
    if (!wLock2Time || lock2.country < 0) return;
    const City &c2 = regionCountry(lock2.country).cities[lock2.city];
    time_t now = time(nullptr);
    if (now / 60 == lockClockMinute) return;
    lockClockMinute = now / 60;
    struct tm ht, ct;
    localtime_r(&now, &ht);
    cityTime(c2.tz, now, ct);
    char hm[8];
    int h = ht.tm_hour % 12;
    snprintf(hm, sizeof(hm), "%d:%02d", h ? h : 12, ht.tm_min);
    lv_label_set_text(wLock1Time, hm);
    lv_label_set_text(wLock1AmPm, ht.tm_hour >= 12 ? "PM" : "AM");
    h = ct.tm_hour % 12;
    snprintf(hm, sizeof(hm), "%d:%02d", h ? h : 12, ct.tm_min);
    lv_label_set_text(wLock2Time, hm);
    lv_label_set_text(wLock2AmPm, ct.tm_hour >= 12 ? "PM" : "AM");
    if (wLock2Day) {
        int d = dayDiffTo(ct, ht);
        const char *dn = d == 0 ? "Today" : d > 0 ? "Tomorrow" : "Yesterday";
        if (lockLayout == LAYOUT_STACK) {
            lv_label_set_text_fmt(wLock2Day, "%s, %s", regionCountry(lock2.country).name, dn);
        } else {
            lv_label_set_text(wLock2Day, d == 0 ? "" : dn);   // side by side: only when it's another day
        }
    }
}

// One clock column: time with AM/PM, then city and country (and the day, for the second city)
static lv_obj_t *clockColumn(lv_obj_t *parent, const City &c, const char *country, lv_obj_t *&time_, lv_obj_t *&ampm, lv_obj_t **day) {
    const ThemeColors &th = theme();
    lv_obj_t *col_ = flexBox(parent, LV_FLEX_FLOW_COLUMN, 2);
    lv_obj_set_width(col_, 231);
    lv_obj_t *tr = flexBox(col_, LV_FLEX_FLOW_ROW, 6, LV_FLEX_ALIGN_END);
    time_ = flexText(tr, D64, th.ink, "");
    ampm = flexText(tr, F20, th.muted, "");
    lv_obj_set_style_pad_bottom(ampm, 8, 0);
    lv_obj_t *pr = flexBox(col_, LV_FLEX_FLOW_ROW, 6, LV_FLEX_ALIGN_END);
    flexText(pr, F20, th.ink, c.name);
    lv_obj_t *cn = flexText(pr, F14, th.muted, country);
    oneLine(cn);
    lv_obj_update_layout(pr);
    if (lv_obj_get_width(pr) > 225) lv_obj_set_width(cn, LV_MAX(40, 225 - (lv_obj_get_width(pr) - lv_obj_get_width(cn))));
    if (day) *day = flexText(col_, F14, th.accent, "");
    return col_;
}

static void buildLockTwo() {
    const ThemeColors &th = theme();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    const City &c2 = regionCountry(lock2.country).cities[lock2.city];
    lv_obj_t *root = flexBox(scr, LV_FLEX_FLOW_COLUMN, lockLayout == LAYOUT_SIDE ? 12 : 8);
    lv_obj_set_width(root, SCREEN_W);
    if (lockLayout == LAYOUT_SIDE) {
        lv_obj_t *row = flexBox(root, LV_FLEX_FLOW_ROW, 0);
        clockColumn(row, city(), regionCountry(regionCountryIdx).name, wLock1Time, wLock1AmPm, nullptr);
        lv_obj_t *div = lv_obj_create(row);
        lv_obj_remove_style_all(div);
        lv_obj_set_size(div, 1, 96);
        lv_obj_set_style_bg_color(div, col(th.line), 0);
        lv_obj_set_style_bg_opa(div, LV_OPA_COVER, 0);
        clockColumn(row, c2, regionCountry(lock2.country).name, wLock2Time, wLock2AmPm, &wLock2Day);
    } else {
        // Big and small: the deck's city large, the second city in a pill underneath
        lv_obj_t *tr = flexBox(root, LV_FLEX_FLOW_ROW, 12, LV_FLEX_ALIGN_END);
        wLock1Time = flexText(tr, D96, th.ink, "");
        wLock1AmPm = flexText(tr, F28, th.muted, "");
        lv_obj_set_style_pad_bottom(wLock1AmPm, 12, 0);
        lv_obj_t *pr = flexBox(root, LV_FLEX_FLOW_ROW, 8, LV_FLEX_ALIGN_END);
        flexText(pr, F20, th.ink, city().name);
        flexText(pr, F14, th.muted, regionCountry(regionCountryIdx).name);
        lv_obj_t *pill = flexBox(root, LV_FLEX_FLOW_ROW, 10);
        lv_obj_set_height(pill, 44);
        lv_obj_set_style_pad_hor(pill, 16, 0);
        lv_obj_set_style_radius(pill, 22, 0);
        lv_obj_set_style_bg_color(pill, col(0x11151B), 0);
        lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
        seeThrough(pill);
        wLock2Time = flexText(pill, F28, th.ink, "");
        wLock2AmPm = flexText(pill, F14, th.muted, "");
        lv_obj_t *div = lv_obj_create(pill);
        lv_obj_remove_style_all(div);
        lv_obj_set_size(div, 1, 22);
        lv_obj_set_style_bg_color(div, col(th.line), 0);
        lv_obj_set_style_bg_opa(div, LV_OPA_COVER, 0);
        flexText(pill, F20, th.ink, c2.name);
        wLock2Day = flexText(pill, F14, th.muted, "");
    }
    wDate = flexText(root, F20, th.ink, "");
    lockWeatherRow(root);
    if (musicOnLock()) musicPill(root);
    if (pillKind() != PILL_NONE) {
        timerPill(root, F20, LOCK_PILL_H);
        lockPillY = -1;   // laid out by the column, not placed by refreshClock
    }
    lockClockMinute = 0;
    lockClockTexts();
    lv_obj_center(root);
    Serial.printf("lock: two clocks, %s: %s %s %s | %s %s %s %s\n", lockLayout == LAYOUT_SIDE ? "side by side" : "big and small",
                  city().name, lv_label_get_text(wLock1Time), lv_label_get_text(wLock1AmPm), c2.name, lv_label_get_text(wLock2Time),
                  lv_label_get_text(wLock2AmPm), wLock2Day ? lv_label_get_text(wLock2Day) : "");
}

static void buildLock() {
    sleepShown = nightNow();
    if (sleepShown) {
        buildSleepLock();
        return;
    }
    if (robotShowing) {
        buildRobotLock();
        return;
    }
    if (lockClocks == 2 && lock2.country >= 0) {
        buildLockTwo();
        return;
    }
    const ThemeColors &th = theme();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lockPillY = 0;
    wClock = text(scr, D120, th.ink, LV_ALIGN_TOP_LEFT, 0, 0, "");
    wClockAmPm = text(scr, F28, th.muted, LV_ALIGN_TOP_LEFT, 0, 0, "");
    // The clock itself is placed in refreshClock(); the date and weather sit under it
    int lh = lv_font_get_line_height(D120);
    int dateY = lockTop() + lh + LOCK_DATE_GAP;
    wDate = text(scr, F20, th.ink, LV_ALIGN_TOP_MID, 0, dateY, "");
    int y = dateY + lv_font_get_line_height(F20) + LOCK_WEATHER_GAP;
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 40);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 12, 0);
    WeatherData w = weatherGet();
    if (w.valid) {
        lv_obj_t *ic = lv_obj_create(row);
        lv_obj_remove_style_all(ic);
        lv_obj_set_size(ic, 40, 40);
        weatherIcon(ic, weatherKind(w.code, w.day), false, 0, 0);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d" DEG, (int)lroundf(w.temp));
        lv_obj_t *t = lv_label_create(row);
        lv_obj_set_style_text_font(t, F28, 0);
        lv_obj_set_style_text_color(t, col(th.ink), 0);
        lv_label_set_text(t, buf);
        lv_obj_t *n = lv_label_create(row);
        lv_obj_set_style_text_font(n, F20, 0);
        lv_obj_set_style_text_color(n, col(th.muted), 0);
        lv_label_set_text(n, weatherName(w.code, w.day));
    } else {
        lv_obj_t *n = lv_label_create(row);
        lv_obj_set_style_text_font(n, F20, 0);
        lv_obj_set_style_text_color(n, col(th.muted), 0);
        lv_label_set_text(n, wifiConnected() ? "Updating weather" : LV_SYMBOL_WIFI "  No weather");
    }
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y);
    if (glassy) {
        lv_obj_update_layout(row);
        int rw = lv_obj_get_width(row) + 36;
        glassPane((SCREEN_W - rw) / 2, y - 2, rw, 44, 22, false);
    }
    y += LOCK_WEATHER_H;
    if (musicOnLock()) {
        lv_obj_t *mp = musicPill(scr);
        lv_obj_align(mp, LV_ALIGN_TOP_MID, 0, y + LOCK_PILL_GAP);
        y += LOCK_PILL_GAP + LOCK_PILL_H;
    }
    if (pillKind() != PILL_NONE) {
        lockPillY = y + LOCK_PILL_GAP;
        timerPill(scr, F20, LOCK_PILL_H);
    }
}

static void refreshValues();

static void rebuild() {
    crumb(CR_REBUILD);
    // The robot keeps a pointer to its objects, so remove it before the screen is cleared
    robotDelete(lockRobot);
    lockRobot = nullptr;
    lv_obj_clean(scr);
    clearRefs();
    if (locked || mode != MODE_NOTES) noteClr = NC_NO;
    if (page == PAGE_HOME && mode == MODE_HIGHLIGHT) mode = MODE_NONE;   // Home has no highlighter: Knob 4 locks there
    findStops();
    if (page < LAY_PAGES && mode == MODE_HIGHLIGHT) {
        if (!stopCount) mode = MODE_NONE;
        else if (sel >= stopCount) sel = 0;
    }
    // The Font, Wallpaper, Card opacity and Fog lists show the highlighted choice while they're open
    bool trying = mode == MODE_LIST && !locked;
    themeFontSelect(trying && listKind == LIST_FONT ? listSel - 1 : fontChoice);
    glassFog(trying && listKind == LIST_FOG ? listSel * 10 : cardFog);
    glassy = themeIsGlass() && glassUse(trying && listKind == LIST_WALL ? glassId(listSel) : wallChoice);
    glassOpacity(trying && listKind == LIST_OPACITY ? listSel * 10 : cardOpacity);
    if (glassy) themeGlassAccent(glassAccent());
    if (locked && (nightNow() || robotShowing)) glassy = false;   // the robot keeps its black screen
    if (glassy) glassStart();
    lv_obj_set_style_bg_image_src(scr, glassy ? glassImage() : nullptr, 0);
    lv_obj_invalidate(scr);
    lv_obj_set_style_bg_color(scr, col(theme().bg), 0);
    if (locked) {
        buildLock();
        if (pcConnected() && micKnown && micMuted) {
            wStatusMic = statusPill("Mic off", theme().high, 0x4A1F22);
            lv_obj_align(wStatusMic, LV_ALIGN_TOP_RIGHT, -12, 6);
        }
    } else if (mode == MODE_NOTES) {
        buildNotesList();
    } else if (mode == MODE_NOTE) {
        buildNoteRead();
    } else if (mode == MODE_ABOUT) {
        buildAbout();
    } else if (mode == MODE_FORECAST) {
        buildForecast();
    } else if (mode == MODE_FOCUS) {
        buildMonitorFocus();
    } else if (page == PAGE_SETTINGS) {
        buildSettings();
    } else if (mode == MODE_LIST) {
        statusBar(listTitle(), true);
        buildList();
    } else {
        buildPage();
    }
    shownWeather = weatherVersion();
    refreshValues();
    crumb(CR_REBUILD_DONE);
}

// ---- Refreshing values ----

static void refreshClock() {
    char hm[8];
    bool pm;
    struct tm t;
    clockText(hm, sizeof(hm), pm, t);
    if (wClock) {
        if (!locked && clockSecs) lv_label_set_text_fmt(wClock, "%s:%02d", hm, t.tm_sec);
        else lv_label_set_text(wClock, hm);
        lv_label_set_text(wClockAmPm, pm ? "PM" : "AM");
        lv_obj_update_layout(wClock);
        lv_obj_update_layout(wClockAmPm);
        // Keep the time and AM/PM together, on the time's baseline
        const lv_font_t *f = lv_obj_get_style_text_font(wClock, 0);
        int lh = lv_font_get_line_height(f);
        int clockW = lv_obj_get_width(wClock), amW = lv_obj_get_width(wClockAmPm);
        const lv_font_t *af = lv_obj_get_style_text_font(wClockAmPm, 0);
        int amAbove = lv_font_get_line_height(af) - af->base_line;
        if (locked) {
            int x0 = (SCREEN_W - (clockW + 12 + amW)) / 2;
            int y0 = lockTop();   // leaves room for the date and weather lines
            lv_obj_align(wClock, LV_ALIGN_TOP_LEFT, x0, y0);
            lv_obj_align(wClockAmPm, LV_ALIGN_TOP_LEFT, x0 + clockW + 12, y0 + lh - f->base_line - amAbove);
        } else {
            int y0 = lv_obj_get_y(wClock);
            if (clockAmLow) lv_obj_align(wClockAmPm, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
            else lv_obj_align(wClockAmPm, LV_ALIGN_TOP_LEFT, lv_obj_get_x(wClock) + clockW + 8, y0 + lh - f->base_line - amAbove);
        }
    }
    sleepLineText();   // the time under the sleeping robot
    lockClockTexts();  // two clocks on the lock screen
    if (wDate) {
        // Built by hand: newlib's strftime has no "%-d", and a failed call leaves the buffer unset
        static const char *DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        static const char *MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        if (locked) {
            lv_label_set_text_fmt(wDate, "%s, %d %s %d", DAYS[t.tm_wday % 7], t.tm_mday, MONTHS[t.tm_mon % 12], t.tm_year + 1900);
        } else {
            lv_label_set_text_fmt(wDate, "%s, %d %s", DAYS[t.tm_wday % 7], t.tm_mday, MONTHS[t.tm_mon % 12]);
        }
    }
    if (wStatusClock) {
        lv_label_set_text_fmt(wStatusClock, "%s %s", hm, pm ? "PM" : "AM");
    }
    if (wTimerPill) {
        char tb[24], lb[40];
        int k = pillKind();
        if (k == PILL_CD) msText(tb, sizeof(tb), cdRemaining());
        else if (k == PILL_SW) swText(tb, sizeof(tb), nullptr, 0, swElapsed());
        else timerText(tb, sizeof(tb));
        if (locked) {
            if (k == PILL_CD) snprintf(lb, sizeof(lb), "Countdown %s left", tb);
            else if (k == PILL_SW) snprintf(lb, sizeof(lb), "Stopwatch %s", tb);
            else snprintf(lb, sizeof(lb), "%s %s left", phase == PH_FOCUS ? "Focus" : "Break", tb);
            lv_label_set_text(wTimerPillText, lb);
        } else {
            lv_label_set_text(wTimerPillText, tb);
        }
        lv_obj_update_layout(wTimerPillText);
        lv_obj_set_width(wTimerPill, 26 + lv_obj_get_width(wTimerPillText) + 12);
        if (locked && lockPillY >= 0) lv_obj_align(wTimerPill, LV_ALIGN_TOP_MID, 0, lockPillY);
    }
    // Fonts differ in width, so pack the status items from the right
    if (wBattery && wStatusWifi) {
        lv_obj_set_style_text_color(wStatusWifi, col(wifiConnected() ? theme().ink : theme().muted), 0);
        lv_obj_align_to(wStatusWifi, wBattery, LV_ALIGN_OUT_LEFT_MID, -10, 0);
        lv_obj_t *left = wStatusWifi;
        if (wStatusPc) {
            lv_obj_set_style_text_color(wStatusPc, col(pcConnected() ? theme().ink : theme().muted), 0);
            lv_obj_align_to(wStatusPc, left, LV_ALIGN_OUT_LEFT_MID, -8, 0);
            left = wStatusPc;
        }
        if (wStatusMic) {
            lv_obj_align_to(wStatusMic, left, LV_ALIGN_OUT_LEFT_MID, -8, 0);
            left = wStatusMic;
        }
        if (wStatusNotes) {
            lv_obj_align_to(wStatusNotes, left, LV_ALIGN_OUT_LEFT_MID, -8, 0);
            left = wStatusNotes;
        }
        if (wStatusKeys) {
            lv_obj_align_to(wStatusKeys, left, LV_ALIGN_OUT_LEFT_MID, -8, 0);
            left = wStatusKeys;
        }
        if (wStatusBt) {
            lv_obj_align_to(wStatusBt, left, LV_ALIGN_OUT_LEFT_MID, -8, 0);
            left = wStatusBt;
        }
        if (wStatusClock) {
            lv_obj_align_to(wStatusClock, left, LV_ALIGN_OUT_LEFT_MID, -12, 0);
            left = wStatusClock;
        }
        if (wTimerPill) lv_obj_align_to(wTimerPill, left, LV_ALIGN_OUT_LEFT_MID, -10, 0);
    }
}

static void refreshWifiStatus() {
    if (!wWifiStatus) return;
    const ThemeColors &th = theme();
    String target = wifiPortalTarget();
    switch (wifiPortalState()) {
        case PORTAL_CONNECTING:
            lv_label_set_text_fmt(wWifiStatus, "Connecting to %s...", target.c_str());
            lv_obj_set_style_text_color(wWifiStatus, col(th.ink), 0);
            break;
        case PORTAL_FAILED:
            lv_label_set_text_fmt(wWifiStatus, "Couldn't join %s. Check the password.", target.c_str());
            lv_obj_set_style_text_color(wWifiStatus, col(th.high), 0);
            break;
        case PORTAL_DONE:
            lv_label_set_text_fmt(wWifiStatus, LV_SYMBOL_OK " Connected to %s", target.c_str());
            lv_obj_set_style_text_color(wWifiStatus, col(th.ok), 0);
            break;
        default:
            lv_label_set_text(wWifiStatus, "Waiting for your phone");
            lv_obj_set_style_text_color(wWifiStatus, col(th.muted), 0);
            break;
    }
}

// The game's numbers, on the Game card and in the game detail view
static void refreshGame() {
    if (!wGameFps) return;
    const ThemeColors &th = theme();
    bool on = gameActive();
    int fps = on ? (int)lroundf(stats.gameFps) : 0;
    if (on) lv_label_set_text_fmt(wGameFps, "%d", fps);
    else lv_label_set_text(wGameFps, "--");
    lv_obj_set_style_text_color(wGameFps, col(on ? th.ok : th.muted), 0);
    if (wGameName) lv_label_set_text(wGameName, on ? stats.gameName : pcConnected() ? "No game running" : "Frame rate");
    float hz = stats.gameHz > 0 ? stats.gameHz : 60;
    if (wGameArc) {
        int pct = on ? (int)LV_MIN(100.0f, stats.gameFps * 100 / hz) : 0;
        lv_arc_set_value(wGameArc, pct);
        lv_obj_update_layout(wGameFps);
        lv_obj_align_to(wGameFps, wGameArc, LV_ALIGN_CENTER, 0, -8);
        lv_obj_align_to(wGameFpsUnit, wGameFps, LV_ALIGN_OUT_BOTTOM_MID, 0, -4);
    } else if (wGameFpsUnit) {
        lv_obj_update_layout(wGameFps);
        lv_obj_align_to(wGameFpsUnit, wGameFps, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -5);
    }
    if (wGameHz) {   // the screen's refresh rate comes with every stats line, game or not
        int h = pcConnected() && stats.gameHz > 0 ? (int)lroundf(stats.gameHz) : 0;
        if (!h) lv_label_set_text(wGameHz, "");
        else if (on || wGameArc) lv_label_set_text_fmt(wGameHz, "of %d Hz", h);
        else lv_label_set_text_fmt(wGameHz, "%d Hz screen", h);
    }
    if (wGameCardLow) {
        if (on && stats.gameLow >= 0) {
            lv_label_set_text_fmt(wGameCardLow, "1%% low %d", (int)lroundf(stats.gameLow));
            lv_obj_set_style_text_color(wGameCardLow, col(th.warn), 0);
        } else {
            if (wGameCardFt) lv_label_set_text(wGameCardLow, on || !pcConnected() ? "" : "Shows when a game is in front");
            else if (!on && pcConnected() && stats.gameHz > 0) lv_label_set_text_fmt(wGameCardLow, "%d Hz screen", (int)lroundf(stats.gameHz));
            else lv_label_set_text(wGameCardLow, "");   // the small block
            lv_obj_set_style_text_color(wGameCardLow, col(th.muted), 0);
        }
    }
    if (wGameCardFt) {
        if (on && stats.gameFt >= 0) lv_label_set_text_fmt(wGameCardFt, "%d.%d ms", (int)stats.gameFt, (int)(stats.gameFt * 10) % 10);
        else lv_label_set_text(wGameCardFt, "");
    }
    auto num = [&](lv_obj_t *l, float v, const char *fmt) {
        if (!l) return;
        if (on && v >= 0) lv_label_set_text_fmt(l, fmt, (int)lroundf(v));
        else lv_label_set_text(l, "--");
    };
    if (wGameFt) {
        if (on && stats.gameFt >= 0) lv_label_set_text_fmt(wGameFt, "%d.%d ms", (int)stats.gameFt, (int)(stats.gameFt * 10) % 10);
        else lv_label_set_text(wGameFt, "--");
    }
    num(wGameLow, stats.gameLow, "%d fps");
    if (wGameLow) lv_obj_set_style_text_color(wGameLow, col(th.warn), 0);
    num(wGameAvg, stats.gameAvg, "%d fps");
    num(wGameGpu, stats.gpu, "%d%%");
    if (wGameGpu) lv_obj_set_style_text_color(wGameGpu, loadColor(stats.gpu), 0);
    if (wFpsChart) {   // scale to the screen's refresh rate, or higher if the game goes past it
        int top = (int)hz;
        for (int i = 0; i < HISTORY; i++) top = LV_MAX(top, fpsHistory[i]);
        lv_chart_set_range(wFpsChart, LV_CHART_AXIS_PRIMARY_Y, 0, top + top / 10);
    }
}

static void refreshValues() {
    refreshClock();
    refreshWifiStatus();
    if (wBattery) {
        char buf[24];
        batteryText(buf, sizeof(buf));
        lv_label_set_text(wBattery, buf);
    }
    bool pc = pcConnected();
    float cpu = pc ? stats.cpu : -1, gpu = pc ? stats.gpu : -1, ram = pc ? stats.ram : -1;
    lv_color_t cCpu = loadColor(stats.cpu), cGpu = loadColor(stats.gpu), cRam = loadColor(stats.ram);
    setText(wCpuVal, cCpu, "%d%%", cpu);
    setText(wGpuVal, cGpu, "%d%%", gpu);
    setText(wCpuSub, tempColor(stats.cpuTemp), "%d" DEG "C", pc ? stats.cpuTemp : -1);
    setText(wGpuSub, tempColor(stats.gpuTemp), "%d" DEG "C", pc ? stats.gpuTemp : -1);
    if (wCpuBar) { lv_bar_set_value(wCpuBar, pc ? stats.cpu : 0, LV_ANIM_OFF); lv_obj_set_style_bg_color(wCpuBar, cCpu, LV_PART_INDICATOR); }
    if (wGpuBar) { lv_bar_set_value(wGpuBar, pc ? stats.gpu : 0, LV_ANIM_OFF); lv_obj_set_style_bg_color(wGpuBar, cGpu, LV_PART_INDICATOR); }
    setArc(wCpuArc, pc ? stats.cpu : 0, cCpu);
    setArc(wGpuArc, pc ? stats.gpu : 0, cGpu);
    if (mode == MODE_FOCUS && focusItem == MON_RAM) setText(wRamVal, cRam, "%d", ram);
    else setText(wRamVal, cRam, "%d%%", ram);
    if (wRamText) {
        if (pc && stats.ramUsed >= 0) {
            int t = (int)lroundf(stats.ramUsed * 10);
            lv_label_set_text_fmt(wRamText, "%d.%d GB", t / 10, t % 10);
        } else {
            lv_label_set_text(wRamText, "--");
        }
    }
    if (wRamBar) { lv_bar_set_value(wRamBar, pc ? stats.ram : 0, LV_ANIM_OFF); lv_obj_set_style_bg_color(wRamBar, cRam, LV_PART_INDICATOR); }
    if (wMusicBar) {
        int p = musicPosNow();
        char b[12];
        mmss(b, sizeof(b), p);
        if (wMusicPos) lv_label_set_text(wMusicPos, b);
        lv_bar_set_value(wMusicBar, music.dur > 0 ? p * 100 / music.dur : 0, LV_ANIM_OFF);
    }
    // Names, clock and VRAM lines
    auto setName = [&](lv_obj_t *l, const char *v) {
        if (l) lv_label_set_text(l, pc && v[0] ? v : "--");
    };
    setName(wCpuName, stats.cpuShort);
    setName(wGpuName, stats.gpuShort);
    // VRAM: "VRAM 5.2 / 12 GB", tighter forms where the theme's font is wide
    char v1[32], v2[32], v3[32];
    if (pc && stats.vramUsed >= 0 && stats.vramTotal > 0) {
        snprintf(v1, sizeof(v1), "VRAM %.1f / %.0f GB", stats.vramUsed, stats.vramTotal);
        snprintf(v2, sizeof(v2), "VRAM %.1f/%.0f GB", stats.vramUsed, stats.vramTotal);
        snprintf(v3, sizeof(v3), "%.1f/%.0f GB", stats.vramUsed, stats.vramTotal);
    } else if (pc && stats.vramUsed >= 0) {
        snprintf(v1, sizeof(v1), "VRAM %.1f GB", stats.vramUsed);
        snprintf(v2, sizeof(v2), "%.1f GB", stats.vramUsed);
        strlcpy(v3, v2, sizeof(v3));
    } else {
        strlcpy(v1, "VRAM --", sizeof(v1));
        strlcpy(v2, v1, sizeof(v2));
        strlcpy(v3, v1, sizeof(v3));
    }
    if (wGpuVram) setFitted(wGpuVram, lv_obj_get_style_width(wGpuVram, LV_PART_MAIN), {v1, v2, v3});
    if (wGpuExtra) setFitted(wGpuExtra, lv_obj_get_style_width(wGpuExtra, LV_PART_MAIN), {v1, v2, v3});
    if (wCpuExtra) {
        if (pc && stats.cpuMhz > 0) lv_label_set_text_fmt(wCpuExtra, "%d.%d GHz", (int)(stats.cpuMhz / 1000), (int)(stats.cpuMhz / 100) % 10);
        else lv_label_set_text(wCpuExtra, "--");
    }
    if (wLegendCpu && wLegendGpu) {   // pack from the right: [box] cpu  [box] gpu
        lv_label_set_text(wLegendGpu, pc && stats.gpuShort[0] ? stats.gpuShort : "GPU");
        lv_label_set_text(wLegendCpu, pc && stats.cpuShort[0] ? stats.cpuShort : "CPU");
        lv_obj_update_layout(wLegendGpu);
        lv_obj_align_to(wLegendGpuBox, wLegendGpu, LV_ALIGN_OUT_LEFT_MID, -4, 0);
        lv_obj_align_to(wLegendCpu, wLegendGpuBox, LV_ALIGN_OUT_LEFT_MID, -12, 0);
        lv_obj_update_layout(wLegendCpu);
        lv_obj_align_to(wLegendCpuBox, wLegendCpu, LV_ALIGN_OUT_LEFT_MID, -4, 0);
    }
    auto net = [&](lv_obj_t *l, float v) {
        if (!l) return;
        if (!pc || v < 0) lv_label_set_text(l, "--");
        else if (v < 10) lv_label_set_text_fmt(l, "%d.%d MB/s", (int)v, (int)(v * 10) % 10);
        else lv_label_set_text_fmt(l, "%d MB/s", (int)lroundf(v));
    };
    net(wNetDown, stats.down);
    net(wNetUp, stats.up);
    // Monitor's detail lines
    auto watts = [&](lv_obj_t *l, float w) {
        if (!l) return;
        if (pc && w >= 0) lv_label_set_text_fmt(l, "%d W", (int)lroundf(w));
        else lv_label_set_text(l, "--");
    };
    watts(wCpuPow, stats.cpuW);
    watts(wGpuPow, stats.gpuW);
    if (wGpuClk) {
        if (pc && stats.gpuMhz > 0) {
            int m = (int)lroundf(stats.gpuMhz);
            lv_label_set_text_fmt(wGpuClk, "%d.%02d GHz", m / 1000, (m % 1000) / 10);
        } else {
            lv_label_set_text(wGpuClk, "--");
        }
    }
    if (wGpuVramVal) {
        char a1[24], a2[24];
        if (pc && stats.vramUsed >= 0 && stats.vramTotal > 0) {
            snprintf(a1, sizeof(a1), "%.1f / %.0f GB", stats.vramUsed, stats.vramTotal);
            snprintf(a2, sizeof(a2), "%.1f/%.0f GB", stats.vramUsed, stats.vramTotal);
        } else if (pc && stats.vramUsed >= 0) {
            snprintf(a1, sizeof(a1), "%.1f GB", stats.vramUsed);
            strlcpy(a2, a1, sizeof(a2));
        } else {
            strlcpy(a1, "--", sizeof(a1));
            strlcpy(a2, a1, sizeof(a2));
        }
        setFitted(wGpuVramVal, 88, {a1, a2});
    }
    setArc(wRamArc, pc ? stats.ram : 0, cRam);
    if (wRamName) {
        char b[32];
        if (pc && stats.ramTotal > 0 && stats.ramType[0]) snprintf(b, sizeof(b), "%s, %d GB", stats.ramType, (int)lroundf(stats.ramTotal));
        else if (pc && stats.ramTotal > 0) snprintf(b, sizeof(b), "%d GB", (int)lroundf(stats.ramTotal));
        else strlcpy(b, pc ? "RAM" : "Not connected", sizeof(b));
        lv_label_set_text(wRamName, b);
    }
    if (wRamSpeed) {
        if (pc && stats.ramMts > 0) lv_label_set_text_fmt(wRamSpeed, "%d MT/s", (int)lroundf(stats.ramMts));
        else lv_label_set_text(wRamSpeed, "--");
    }
    if (wRamFree) {
        if (pc && stats.ramUsed >= 0 && stats.ramTotal > 0) {
            char b[16];
            snprintf(b, sizeof(b), "%.1f GB", LV_MAX(0.0f, stats.ramTotal - stats.ramUsed));
            lv_label_set_text(wRamFree, b);
        } else {
            lv_label_set_text(wRamFree, "--");
        }
    }
    if (mode != MODE_FOCUS && !pc) {   // the names' lines while the PC is away
        if (wCpuName) lv_label_set_text(wCpuName, "Not connected");
        if (wGpuName) lv_label_set_text(wGpuName, "Not connected");
    }
    refreshGame();
    refreshTimerView();
    if (playing >= 0 && wPlayBar) {
        float elapsed = (millis() - playStart) / 1000.0f;
        float len = SOUND_SECONDS[playing] > 0 ? SOUND_SECONDS[playing] : 1;
        lv_bar_set_value(wPlayBar, (int)LV_MIN(100.0f, elapsed / len * 100), LV_ANIM_OFF);
        char a[12], b[12];
        mmss(a, sizeof(a), (int)elapsed);
        mmss(b, sizeof(b), (int)(len + 0.5f));
        if (wPlayTime) lv_label_set_text_fmt(wPlayTime, "%s / %s", a, b);
    }
}

// One point on the history charts
static void pushHistory(float cpu, float gpu) {
    memmove(cpuHistory, cpuHistory + 1, HISTORY - 1);
    memmove(gpuHistory, gpuHistory + 1, HISTORY - 1);
    cpuHistory[HISTORY - 1] = cpu >= 0 ? (uint8_t)constrain(lroundf(cpu), 0, 100) : 0;
    gpuHistory[HISTORY - 1] = gpu >= 0 ? (uint8_t)constrain(lroundf(gpu), 0, 100) : 0;
    if (wChart) {
        if (wCpuSeries) lv_chart_set_next_value(wChart, wCpuSeries, cpuHistory[HISTORY - 1]);
        if (wGpuSeries) lv_chart_set_next_value(wChart, wGpuSeries, gpuHistory[HISTORY - 1]);
    }
}

// The PC app sends each second's sample ("hc=", "hg=" in its stats line), and those are the
// points. This once-a-second tick only moves the charts on when no samples come: no app (zeros),
// or an older app that doesn't send them.
static uint32_t pcHistoryAt = 0;
static void simulateStats() {
    if (pcHistoryAt && millis() - pcHistoryAt < 12000 && pcConnected()) return;
    bool pc = pcConnected();
    pushHistory(pc ? stats.cpu : 0, pc ? stats.gpu : 0);
}

// ---- Overlays ----

static void closeOverlay() {
    robotDelete(overlayRobot);   // before its parent goes
    overlayRobot = nullptr;
    overlayKnob = -1;
    wKnobAction = nullptr;
    if (overlay) lv_obj_delete(overlay);
    overlay = nullptr;
    overlayUntil = 0;
}

static void closeToast() {
    robotDelete(toastRobot);
    toastRobot = nullptr;
    schedCard = schedCountLabel = schedRing = frontCard = remindCard = nullptr;
    if (toastLayer) lv_obj_delete(toastLayer);
    toastLayer = nullptr;
    toastUntil = 0;
}

// "Keys switched" along the top for a moment, when the app in front gets its own keys
static void showKeysToast(const char *name) {
    closeToast();
    const ThemeColors &th = theme();
    toastLayer = card(lv_layer_top(), 96, 8, 288, 84);
    lv_obj_set_style_border_color(toastLayer, col(th.accent), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    text(toastLayer, F40, th.accent, LV_ALIGN_LEFT_MID, 16, 0, LV_SYMBOL_KEYBOARD);
    text(toastLayer, F14, th.accent, LV_ALIGN_TOP_LEFT, 80, 16, name[0] ? "Keys switched" : "Usual keys again");
    lv_obj_t *n = text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 80, 38, name[0] ? name : "Your saved keys");
    oneLine(n);
    lv_obj_set_width(n, 196);
    toastUntil = millis() + 1800;
}

// A surprised robot along the top for a few seconds when a Bluetooth device connects
// A notification from the PC app (or the deck's calendar): a card along the top for 6 s; a tap closes it
static int notesUnread() {
    int n = 0;
    for (int i = 0; i < noteCount; i++) n += notes[i].unread ? 1 : 0;
    return n;
}

static void sendNotesInfo() {   // the PC app's Notifications page
    if (pcConnected()) pcPrintf("!notes kept=%d new=%d\n", noteCount, notesUnread());
}

static void notesSave() {
    File f = LittleFS.open("/notes.bin", "w");
    if (!f) return;
    uint8_t n = noteCount;
    f.write(&n, 1);
    f.write((const uint8_t *)notes, sizeof(NoteItem) * noteCount);
    f.close();
    sendNotesInfo();
}

static void notesLoad() {
    if (!notes) notes = (NoteItem *)ps_calloc(NOTES_MAX, sizeof(NoteItem));
    if (!notes) return;
    File f = LittleFS.open("/notes.bin", "r");
    if (!f) return;
    uint8_t n = 0;
    if (f.read(&n, 1) == 1 && n <= NOTES_MAX && f.size() == 1 + sizeof(NoteItem) * n) {
        f.read((uint8_t *)notes, sizeof(NoteItem) * n);
        noteCount = n;
        for (int i = 0; i < noteCount; i++) {   // never trust stored text to be terminated
            notes[i].kind[3] = notes[i].app[31] = notes[i].title[63] = notes[i].body[95] = 0;
        }
    }
    f.close();
}

static void notesAdd(const char *kind, const char *app, const char *title, const char *body) {
    if (!notes) return;
    memmove(&notes[1], &notes[0], sizeof(NoteItem) * min(noteCount, NOTES_MAX - 1));
    noteCount = min(noteCount + 1, NOTES_MAX);
    NoteItem &n = notes[0];
    memset(&n, 0, sizeof(n));
    strlcpy(n.kind, kind, sizeof(n.kind));
    strlcpy(n.app, app, sizeof(n.app));
    strlcpy(n.title, title, sizeof(n.title));
    strlcpy(n.body, body, sizeof(n.body));
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    n.at = t.tm_year >= 124 ? (uint32_t)now : 0;
    n.unread = 1;
    if ((noteSel > 0 || mode == MODE_NOTE) && noteSel < noteCount - 1) noteSel++;   // keeps showing the same one
    if (noteClr == NC_SURE) noteClr = NC_PICKED;   // not this one too, unseen
    notesSave();
    // Home's card, the bell and the hub show it
    if (!locked && !controlsUp && !timerAlert && (mode == MODE_NONE || mode == MODE_NOTES)) rebuild();
}

static void noteAgo(char *b, size_t n, uint32_t at) {
    if (!at) { b[0] = 0; return; }
    long s = (long)(time(nullptr) - (time_t)at);
    if (s < 60) snprintf(b, n, "now");
    else if (s < 3600) snprintf(b, n, "%ld min", s / 60);
    else if (s < 86400) snprintf(b, n, "%ld h", s / 3600);
    else snprintf(b, n, "%ld d", s / 86400);
}

static uint32_t noteTone(const char *kind) {
    const ThemeColors &th = theme();
    return (!strcmp(kind, "dl") || !strcmp(kind, "ok")) ? th.ok : (!strcmp(kind, "cal") || !strcmp(kind, "warn")) ? th.warn : th.accent;
}

// The round-cornered badge: the app's first letter, or a symbol for downloads, calendar, ...
static lv_obj_t *noteBadge(lv_obj_t *parent, int x, int y, int size, const char *kind, const char *app) {
    const ThemeColors &th = theme();
    uint32_t tone = noteTone(kind);
    bool letter = !strcmp(kind, "app");
    lv_obj_t *b = box(parent, x, y, size, size, letter ? tone : th.bg, size / 4);
    if (!letter) {
        lv_obj_set_style_border_color(b, col(th.line), 0);
        lv_obj_set_style_border_width(b, 1, 0);
    }
    char first[2] = {(char)toupper((unsigned char)(app[0] ? app[0] : '?')), 0};
    text(b, F20, letter ? th.bg : tone, LV_ALIGN_CENTER, 0, 0,
         letter ? first : !strcmp(kind, "dl") ? LV_SYMBOL_DOWNLOAD : !strcmp(kind, "ok") ? LV_SYMBOL_OK
                : !strcmp(kind, "warn") ? LV_SYMBOL_WARNING : LV_SYMBOL_BELL);
    return b;
}

static void showCard(const char *kind, const char *app, const char *title, const char *body) {
    notesAdd(kind, app, title, body);   // every card is kept in the hub
    closeToast();
    const ThemeColors &th = theme();
    uint32_t tone = (!strcmp(kind, "dl") || !strcmp(kind, "ok")) ? th.ok : (!strcmp(kind, "cal") || !strcmp(kind, "warn")) ? th.warn : th.accent;
    toastLayer = card(lv_layer_top(), 40, 6, 400, 80);
    lv_obj_set_style_border_color(toastLayer, col(tone), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    bool letter = !strcmp(kind, "app");
    lv_obj_t *badge = box(toastLayer, 12, 16, 44, 44, letter ? tone : th.bg, 12);
    if (!letter) {
        lv_obj_set_style_border_color(badge, col(th.line), 0);
        lv_obj_set_style_border_width(badge, 1, 0);
    }
    char first[2] = {(char)toupper((unsigned char)(app[0] ? app[0] : '?')), 0};
    text(badge, F20, letter ? th.bg : tone, LV_ALIGN_CENTER, 0, 0,
         letter ? first : !strcmp(kind, "dl") ? LV_SYMBOL_DOWNLOAD : !strcmp(kind, "ok") ? LV_SYMBOL_OK
                : !strcmp(kind, "warn") ? LV_SYMBOL_WARNING : LV_SYMBOL_BELL);
    lv_obj_t *a = text(toastLayer, F14, tone, LV_ALIGN_TOP_LEFT, 68, 6, app);
    oneLine(a);
    lv_obj_set_width(a, 300);
    lv_obj_t *t = text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 68, 24, title);
    oneLine(t);
    lv_obj_set_width(t, 316);
    lv_obj_t *b = text(toastLayer, F14, th.muted, LV_ALIGN_TOP_LEFT, 68, 50, body);
    oneLine(b);
    lv_obj_set_width(b, 316);
    toastUntil = millis() + 6000;
    Serial.printf("ui: note (%s) %s\n", kind, app);
}

static void showNote(const char *kind, const char *app, const char *title, const char *body) {
    if (!notifyOn) return;
    if (notifyNight && nightNow()) {   // quiet at night: no card, but it's kept for the morning
        notesAdd(kind, app, title, body);
        return;
    }
    showCard(kind, app, title, body);
}

// "Switched to <app>": a small card for 1.5 s when the app in front changes (from the PC app)
static void showAppSwitch(const char *name) {
    if (controlsUp || sleepShown || (notifyNight && nightNow())) return;
    if (toastLayer && toastLayer != frontCard) return;   // a notification or a countdown is up: leave it
    closeToast();
    const ThemeColors &th = theme();
    const uint32_t tones[] = {th.accent, th.ok, th.warn, 0x8B6CF0};
    uint32_t hsh = 0;
    for (const char *c = name; *c; c++) hsh = hsh * 31 + (uint8_t)*c;
    uint32_t tone = tones[hsh % 4];
    toastLayer = card(lv_layer_top(), 110, 8, 260, 56);
    lv_obj_set_style_border_color(toastLayer, col(th.line), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    lv_obj_t *badge = box(toastLayer, 6, 6, 40, 40, tone, 10);
    char first[2] = {(char)toupper((unsigned char)(name[0] ? name[0] : '?')), 0};
    text(badge, F20, th.bg, LV_ALIGN_CENTER, 0, 0, first);
    text(toastLayer, F14, th.muted, LV_ALIGN_TOP_LEFT, 56, 4, "Switched to");
    lv_obj_t *n = text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 56, 22, name);
    oneLine(n);
    lv_obj_set_width(n, 190);
    toastUntil = millis() + 1500;
    frontCard = toastLayer;
    Serial.printf("ui: front %s\n", name);
}

// ---- Scheduled keys ----
static void schedDaysText(char *b, size_t n, int d) {
    static const char *NAMES[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    if (d == 127) { snprintf(b, n, "Every day"); return; }
    if (d == 31) { snprintf(b, n, "Mon to Fri"); return; }
    if (d == 96) { snprintf(b, n, "Weekends"); return; }
    if (!d) { snprintf(b, n, "No days"); return; }
    b[0] = 0;
    for (int i = 0; i < 7; i++) {
        if (!(d & (1 << i))) continue;
        size_t l = strlen(b);
        snprintf(b + l, n - l, "%s%s", l ? ", " : "", NAMES[i]);
    }
}

static const char *schedKeyName(uint16_t c, char *b, size_t n) {
    static const struct { uint16_t c; const char *n; } NAMED[] = {
        {0xB0, "Enter"}, {0xB1, "Esc"}, {0xB2, "Backspace"}, {0xB3, "Tab"}, {32, "Space"}, {0xDA, "Up"}, {0xD9, "Down"},
        {0xD8, "Left"}, {0xD7, "Right"}, {0xD2, "Home"}, {0xD5, "End"}, {0xD3, "Page up"}, {0xD6, "Page down"},
        {0xD1, "Insert"}, {0xD4, "Delete"}, {0xCE, "Print screen"}};
    for (auto &k : NAMED) if (k.c == c) { snprintf(b, n, "%s", k.n); return b; }
    if (c >= 0xC2 && c <= 0xCD) snprintf(b, n, "F%d", c - 0xC1);
    else if (c >= 0xF0 && c <= 0xFB) snprintf(b, n, "F%d", c - 0xF0 + 13);
    else if (c > 32 && c < 127) snprintf(b, n, "%c", toupper(c));
    else snprintf(b, n, "key %u", c);
    return b;
}

// What it presses, in words: "Ctrl + Alt + T", "Mute", "the text Hello", "Key 9 (Mic)"
static void schedWhat(const SchedKey &e, char *b, size_t n) {
    if (e.key >= 0) { snprintf(b, n, "Key %d (%s)", e.key + 1, hidKeyAction(e.key).label); return; }
    if (e.kind == KK_TEXT) { snprintf(b, n, "the text \"%s\"", e.text); return; }
    if (e.kind == KK_SOUND) { snprintf(b, n, "the sound %s", e.code < 12 ? SOUND_NAMES[e.code] : "?"); return; }
    if (e.kind == KK_MEDIA) {
        static const struct { uint16_t c; const char *n; } M[] = {{0xCD, "Play / pause"}, {0xB5, "Next track"}, {0xB6, "Previous track"},
                                                                  {0xB7, "Stop"}, {0xE2, "Mute"}, {0xE9, "Volume up"}, {0xEA, "Volume down"}};
        for (auto &m : M) if (m.c == e.code) { snprintf(b, n, "%s", m.n); return; }
        snprintf(b, n, "a media key");
        return;
    }
    char k[16];
    snprintf(b, n, "%s%s%s%s%s", (e.mods & MOD_CTRL) ? "Ctrl + " : "", (e.mods & MOD_SHIFT) ? "Shift + " : "",
             (e.mods & MOD_ALT) ? "Alt + " : "", (e.mods & MOD_WIN) ? "Win + " : "", schedKeyName(e.code, k, sizeof(k)));
}

static void schedSave() {
    Preferences p;
    p.begin("ui", false);
    p.putUChar("schedN", schedCount);
    if (schedCount) p.putBytes("sched", sched, sizeof(SchedKey) * schedCount);
    else p.remove("sched");
    p.end();
}

// The list, for the PC app's window ("!sk" lines, then "!ske <n>")
static void schedSendList() {
    for (int i = 0; i < schedCount; i++) {
        const SchedKey &e = sched[i];
        pcPrintf("!sk %d on=%u h=%u m=%u days=%u cd=%u kind=%u mods=%u code=%u key=%d | %s | %s\n", i, e.on, e.h, e.m, e.days,
                 e.cd, e.kind, e.mods, e.code, e.key, e.name, e.text);
    }
    pcPrintf("!ske %d\n", schedCount);
}

static void schedNextText(char *b, size_t n) {
    int on = 0;
    for (int i = 0; i < schedCount; i++) on += sched[i].on && sched[i].days;
    if (!schedCount) { snprintf(b, n, "Add them in the PC app"); return; }
    if (!on) { snprintf(b, n, "All off"); return; }
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    int nowMin = t.tm_hour * 60 + t.tm_min, best = -1, bestAt = 1 << 30;
    for (int i = 0; i < schedCount; i++) {
        const SchedKey &e = sched[i];
        if (!e.on || !e.days) continue;
        for (int add = 0; add < 8; add++) {
            int wd = (t.tm_wday + add + 6) % 7;
            int at = add * 1440 + e.h * 60 + e.m;
            if (at <= nowMin || !(e.days & (1 << wd))) continue;
            if (at < bestAt) { bestAt = at; best = i; }
            break;
        }
    }
    char hm[16] = "";
    if (best >= 0) minutesText(hm, sizeof(hm), sched[best].h * 60 + sched[best].m);
    if (best >= 0 && bestAt < 1440) snprintf(b, n, "%d on, next %s", on, hm);
    else if (best >= 0) snprintf(b, n, "%d on, next %s %s", on, SHORT_DAYS[(t.tm_wday + bestAt / 1440) % 7], hm);
    else snprintf(b, n, "%d on", on);
}

static KeyCfg schedCfg(const SchedKey &e) {
    KeyCfg k = {};
    k.kind = e.kind;
    k.mods = e.mods;
    k.code = e.code;
    strlcpy(k.label, e.name, sizeof(k.label));
    strlcpy(k.text, e.text, sizeof(k.text));
    return k;
}

// Press it now (i: its place in the list, or -1 for "Try now") and say how it went
static void schedRun(int i) {
    const SchedKey &e = i >= 0 ? sched[i] : schedTry;
    char hm[16], head[40], what[64], body[96];
    minutesText(hm, sizeof(hm), e.h * 60 + e.m);
    schedWhat(e, what, sizeof(what));
    if (!hidConnected()) {
        snprintf(head, sizeof(head), "%s", i >= 0 ? "Scheduled key missed" : "Scheduled key not sent");
        char t2[40];
        snprintf(t2, sizeof(t2), i >= 0 ? "%s, %s" : "%s", e.name, hm);
        showCard("warn", head, t2, "The deck wasn't connected to the PC");
        if (i >= 0) pcPrintf("!skrun %d missed\n", i);
        Serial.printf("ui: scheduled key %s missed (not connected)\n", e.name);
        return;
    }
    if (e.key >= 0) hidKey(e.key);
    else hidRunConfig(schedCfg(e));
    snprintf(head, sizeof(head), i >= 0 ? "Scheduled key, %s" : "Scheduled key, tried now", hm);
    snprintf(body, sizeof(body), "Pressed %s on the PC", what);
    showCard("ok", head, e.name, body);
    if (i >= 0) pcPrintf("!skrun %d ran\n", i);
}

// The 5 s countdown: a ring, the name, and Cancel (a tap anywhere on the card cancels)
static void showSchedSoon(int i) {
    const SchedKey &e = sched[i];
    closeToast();
    const ThemeColors &th = theme();
    toastLayer = card(lv_layer_top(), 40, 6, 400, 80);
    lv_obj_set_style_border_color(toastLayer, col(th.accent), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    schedRing = arc(toastLayer, 10, 14, 48, 5, 100, col(th.accent));
    lv_arc_set_bg_angles(schedRing, 0, 360);
    lv_arc_set_rotation(schedRing, 270);
    schedCountLabel = text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 0, 0, "5");
    lv_obj_align_to(schedCountLabel, schedRing, LV_ALIGN_CENTER, 0, 0);
    char hm[16], head[40], what[64];
    minutesText(hm, sizeof(hm), e.h * 60 + e.m);
    snprintf(head, sizeof(head), "Scheduled key, %s", hm);
    schedWhat(e, what, sizeof(what));
    lv_obj_t *a = text(toastLayer, F14, th.accent, LV_ALIGN_TOP_LEFT, 70, 6, head);
    oneLine(a);
    lv_obj_set_width(a, 210);
    lv_obj_t *t = text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 70, 24, e.name);
    oneLine(t);
    lv_obj_set_width(t, 210);
    lv_obj_t *w = text(toastLayer, F14, th.muted, LV_ALIGN_TOP_LEFT, 70, 50, what);
    oneLine(w);
    lv_obj_set_width(w, 210);
    lv_obj_t *c = box(toastLayer, 292, 12, 92, 52, th.line, 8);
    text(c, F20, th.ink, LV_ALIGN_CENTER, 0, 0, "Cancel");
    toastUntil = millis() + 8000;
    schedCard = toastLayer;
    schedPending = i;
    schedRunAt = millis() + 5000;
    Serial.printf("ui: scheduled key %s in 5 s\n", e.name);
}

// Polled from appUpdate: the countdown, and the minute each one is due
static void checkSched() {
    uint32_t ms = millis();
    if (schedPending >= 0) {
        int32_t left = (int32_t)(schedRunAt - ms);
        if (schedCountLabel && schedRing) {
            char s[4];
            snprintf(s, sizeof(s), "%d", left > 0 ? (int)((left + 999) / 1000) : 0);
            lv_label_set_text(schedCountLabel, s);
            lv_arc_set_value(schedRing, constrain(left / 50, 0, 100));
        }
        if (left <= 0) {
            int i = schedPending;
            schedPending = -1;
            schedRun(i);
        }
    }
    static uint32_t lastStamp = 0;
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_year < 124) return;   // the clock isn't set yet
    uint32_t stamp = (uint32_t)(now / 60);
    if (stamp == lastStamp) return;
    lastStamp = stamp;
    int bit = 1 << ((t.tm_wday + 6) % 7);
    for (int i = 0; i < schedCount; i++) {
        const SchedKey &e = sched[i];
        if (!e.on || !(e.days & bit) || e.h != t.tm_hour || e.m != t.tm_min) continue;
        if (e.cd && schedPending < 0 && !controlsUp && hidConnected()) showSchedSoon(i);
        else schedRun(i);
    }
}

// The linked calendar's next events: a card this many minutes before each (once per event)
static void checkCalReminders() {
    if (!calRemindMin || !notifyOn || !calLinked()) return;
    static CalData cd;
    static uint32_t done[16];
    static int doneAt = 0;
    calGet(cd);
    time_t now = time(nullptr);
    for (int i = 0; i < cd.count; i++) {
        long ahead = (long)(cd.ev[i].start - now);
        if (ahead <= 0 || ahead > calRemindMin * 60L) continue;
        uint32_t keyv = (uint32_t)cd.ev[i].start;
        for (const char *c = cd.ev[i].title; *c; c++) keyv = keyv * 31 + (uint8_t)*c;
        bool seen = false;
        for (uint32_t d : done) seen |= d == keyv;
        if (seen) continue;
        done[doneAt++ % 16] = keyv;
        char head[32], when[32];
        snprintf(head, sizeof(head), "Calendar, in %ld min", (ahead + 59) / 60);
        rangeText(when, sizeof(when), cd.ev[i].start, cd.ev[i].end);
        showNote("cal", head, cd.ev[i].title, when);
    }
}

static void showBluetoothToast() {
    closeToast();
    const ThemeColors &th = theme();
    toastLayer = card(lv_layer_top(), 96, 8, 288, 84);
    lv_obj_set_style_border_color(toastLayer, col(th.accent), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    toastRobot = robotCreate(toastLayer, RB_SURPRISED, 6, 12, 0.25f, th.accent, th.surface, TOAST_MS);
    text(toastLayer, F14, th.accent, LV_ALIGN_TOP_LEFT, 136, 16, "Bluetooth connected");
    text(toastLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 136, 38, "Ready to type");
    toastUntil = millis() + TOAST_MS;
}

static void showPageSwitcher() {
    closeOverlay();   // also clears overlayKnob, so a knob turn afterwards builds a fresh readout
    const ThemeColors &th = theme();
    overlay = card(lv_layer_top(), 8, 92, 464, 136);
    lv_obj_set_style_border_color(overlay, col(th.line), 0);
    lv_obj_set_style_border_width(overlay, 2, 0);
    for (int i = 0; i < PAGE_COUNT; i++) {
        int pg = pageInSlot(i);
        bool on = pg == page;
        lv_obj_t *t = box(overlay, 14 + i * 88, 14, 84, 104, on ? th.accent : th.line);
        text(t, F28, on ? th.bg : th.ink, LV_ALIGN_CENTER, 0, -14, PAGE_ICONS[pg]);
        text(t, F14, on ? th.bg : th.ink, LV_ALIGN_CENTER, 0, 24, PAGE_NAMES[pg]);
    }
    overlayUntil = millis() + PAGE_SWITCH_MS;
}

// Brief readout while Knobs 1-3 turn. The PC doesn't report its volume back over a plain
// USB keyboard, so this shows what was sent rather than a level.
static bool pcKnobs() { return pcConnected() && pcKnobsSet; }
static KnobTurnFn knobTurnFn(int k) { return pcKnobs() ? pcKnobTurn[k] : hidKnobDefaultTurn(k); }
static KnobPressFn knobPressFn(int k) { return pcKnobs() ? pcKnobPress[k] : hidKnobDefaultPress(k); }
static const char *knobLabel(int k) { return pcKnobs() && pcKnobLabel[k][0] ? pcKnobLabel[k] : hidKnobName(k); }
static const char *knobIconFor(int k) {
    switch (knobTurnFn(k)) {
        case KT_VOLUME: case KT_PC: return LV_SYMBOL_VOLUME_MAX;
        case KT_SCROLL: return LV_SYMBOL_DOWN;
        case KT_ZOOM: return LV_SYMBOL_PLUS;
        default: return LV_SYMBOL_NEXT;
    }
}

static void showKnobReadout(int k, int delta) {
    static const char *ACTION[4][2] = {{"Down", "Up"}, {"Up", "Down"}, {"Out", "In"}, {"Previous", "Next"}};
    KnobTurnFn fn = knobTurnFn(k);
    if (fn >= KT_PC) return;   // the PC's answer (a level) shows instead
    const char *act = ACTION[fn][delta > 0 ? 1 : 0];
    if (overlay && overlayKnob == k && wKnobAction) {   // still turning: keep the robot, change the word
        lv_label_set_text(wKnobAction, act);
        overlayUntil = millis() + HUD_MS;
        return;
    }
    closeOverlay();
    const ThemeColors &th = theme();
    overlay = card(lv_layer_top(), 92, 104, 296, 112, true);
    // The robot glances over at the knobs while one turns
    overlayRobot = robotCreate(overlay, RB_GLANCE, 6, 26, 0.25f, th.accent, th.surface, 0);
    overlayKnob = k;
    lv_obj_t *nm = text(overlay, F14, th.muted, LV_ALIGN_TOP_LEFT, 140, 24, knobLabel(k));
    oneLine(nm);
    lv_obj_set_width(nm, LV_MIN(textWidth(F14, knobLabel(k)) + 1, 120));
    lv_obj_update_layout(nm);
    text(overlay, F14, th.muted, LV_ALIGN_TOP_LEFT, 140 + lv_obj_get_width(nm) + 8, 24, knobIconFor(k));
    wKnobAction = text(overlay, F28, th.ink, LV_ALIGN_TOP_LEFT, 140, 46, act);
    overlayUntil = millis() + HUD_MS;
}

// A knob the PC handles: "Knob 2: Discord", its level and a bar (pct < 0: name says why not)
static lv_obj_t *wKnobLevel, *wKnobLevelBar, *wKnobLevelName;
static void showKnobLevel(int k, int pct, bool muted, const char *name) {
    const ThemeColors &th = theme();
    char head[40];
    snprintf(head, sizeof(head), "Knob %d: %s", k + 1, name);
    if (!(overlay && overlayKnob == 100 + k && wKnobLevel)) {
        closeOverlay();
        overlay = card(lv_layer_top(), 92, 104, 296, 112, true);
        overlayRobot = robotCreate(overlay, RB_GLANCE, 6, 26, 0.25f, th.accent, th.surface, 0);
        overlayKnob = 100 + k;
        wKnobLevelName = text(overlay, F14, th.muted, LV_ALIGN_TOP_LEFT, 140, 18, "");
        oneLine(wKnobLevelName);
        lv_obj_set_width(wKnobLevelName, 146);
        wKnobLevel = text(overlay, F28, th.ink, LV_ALIGN_TOP_LEFT, 140, 38, "");
        wKnobLevelBar = bar(overlay, 140, 84, 140, 6, 0, col(th.accent));
    }
    if (pct < 0) {
        lv_label_set_text(wKnobLevelName, "");
        lv_label_set_text(wKnobLevel, "");
        lv_obj_t *why = text(overlay, F14, th.ink, LV_ALIGN_TOP_LEFT, 140, 36, name);
        lv_label_set_long_mode(why, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(why, 146);
        lv_obj_add_flag(wKnobLevelBar, LV_OBJ_FLAG_HIDDEN);
        wKnobLevel = nullptr;   // build afresh next time
    } else {
        setFitted(wKnobLevelName, 146, {head, name});   // "Knob 2: Opera GX", else just "Opera GX"
        if (muted) lv_label_set_text_fmt(wKnobLevel, "%d%%  muted", pct);
        else lv_label_set_text_fmt(wKnobLevel, "%d%%", pct);
        lv_obj_set_style_text_color(wKnobLevel, col(muted ? th.muted : th.ink), 0);
        lv_obj_clear_flag(wKnobLevelBar, LV_OBJ_FLAG_HIDDEN);
        lv_bar_set_value(wKnobLevelBar, pct, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(wKnobLevelBar, col(muted ? th.muted : th.accent), LV_PART_INDICATOR);
    }
    overlayUntil = millis() + HUD_MS;
}

// A knob on "recent apps": which app, why that one, and dots for which of the recent ones
static void showKnobRecent(int k, int pct, bool muted, const char *name, const char *why, int n, int idx) {
    const ThemeColors &th = theme();
    closeOverlay();
    overlay = card(lv_layer_top(), 92, 96, 296, 128, true);
    overlayKnob = 200 + k;
    char head[40];
    snprintf(head, sizeof(head), "Knob %d: %s", k + 1, name);
    lv_obj_t *h = text(overlay, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 10, "");
    oneLine(h);
    setFitted(h, 210, {head, name});
    for (int i = 0; i < n && i < 3; i++) box(overlay, 296 - 6 - 16 - (n - 1 - i) * 12, 14, 8, 8, i == idx ? th.accent : th.line, 4);
    if (pct < 0) {
        lv_obj_t *w = text(overlay, F20, th.ink, LV_ALIGN_TOP_LEFT, 16, 40, why && *why ? why : name);
        lv_label_set_long_mode(w, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(w, 260);
    } else {
        lv_obj_t *v = text(overlay, F28, muted ? th.muted : th.ink, LV_ALIGN_TOP_LEFT, 16, 32, "");
        if (muted) lv_label_set_text_fmt(v, "%d%%  muted", pct);
        else lv_label_set_text_fmt(v, "%d%%", pct);
        lv_obj_t *b = bar(overlay, 16, 74, 258, 6, pct, col(th.accent));
        lv_obj_set_style_bg_color(b, col(muted ? th.muted : th.accent), LV_PART_INDICATOR);
        lv_obj_t *w = text(overlay, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 90, why ? why : "");
        oneLine(w);
        lv_obj_set_width(w, 260);
    }
    wKnobLevel = nullptr;   // the other readout builds afresh
    overlayUntil = millis() + HUD_MS;
}

static void knobCard(lv_obj_t *parent, int k, bool held) {
    const ThemeColors &th = theme();
    int x = 320 + (k % 2) * 80, y = 32 + (k / 2) * 80;
    lv_obj_t *c = box(parent, x, y, 72, 72, held ? th.accent : th.surface);
    if (k < 3) {
        text(c, F20, th.ink, LV_ALIGN_TOP_MID, 0, 12, knobIconFor(k));
        lv_obj_t *kl = text(c, F14, th.muted, LV_ALIGN_BOTTOM_MID, 0, -10, knobLabel(k));
        oneLine(kl);
        lv_obj_set_width(kl, 66);
        lv_obj_set_style_text_align(kl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(kl, LV_ALIGN_BOTTOM_MID, 0, -10);
    } else {
        text(c, F28, held ? th.bg : th.ink, LV_ALIGN_CENTER, 0, 0, LV_SYMBOL_LIST);
    }
}

static void showControls() {
    controlsUp = true;
    closeOverlay();
    const ThemeColors &th = theme();
    controlsLayer = box(lv_layer_top(), 0, 0, SCREEN_W, SCREEN_H, th.bg, 0);
    text(controlsLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 8, 6, PAGE_NAMES[page]);
    lv_obj_t *c = card(controlsLayer, 8, 32, 304, 152);
    text(c, F28, th.ink, LV_ALIGN_TOP_LEFT, 16, 24, "Controls");
    lv_obj_t *p = text(c, F20, th.muted, LV_ALIGN_TOP_LEFT, 16, 66, "");
    lv_label_set_text_fmt(p, "%s page", PAGE_NAMES[page]);
    text(c, F14, th.muted, LV_ALIGN_TOP_LEFT, 16, 102, "Release Knob 4 to hide");
    for (int k = 0; k < 4; k++) knobCard(controlsLayer, k, k == KNOB_MAIN);
    const int w = 61, h = 56, gapX = 6, gapY = 8;
    for (int i = 0; i < 14; i++) {
        int x = 8 + (i % 7) * (w + gapX), y = 192 + (i / 7) * (h + gapY);
        lv_obj_t *t = box(controlsLayer, x, y, w, h, th.surface);
        const KeyAction &a = hidKeyAction(i);
        if (a.img) {   // an image icon (Unlock, Faster, ... or one uploaded from the PC app), tinted like the text
            lv_obj_t *im = lv_image_create(t);
            lv_image_set_src(im, a.img);
            lv_obj_set_style_image_recolor(im, col(th.ink), 0);
            lv_obj_set_style_image_recolor_opa(im, LV_OPA_COVER, 0);
            lv_obj_align(im, LV_ALIGN_TOP_MID, 0, 6);
        } else {
            text(t, F20, th.ink, LV_ALIGN_TOP_MID, 0, 8, a.icon);
        }
        lv_obj_t *n = text(t, F14, th.muted, LV_ALIGN_BOTTOM_MID, 0, -6, a.label);
        lv_obj_set_style_text_letter_space(n, -1, 0);
    }
}

// ---- Timer flow ----

static void scheduleRobot(uint32_t now) {
    uint32_t lo = ROBOT_GAP_MIN_MS[robotFreq], hi = ROBOT_GAP_MAX_MS[robotFreq];
    nextRobotAt = hi ? now + lo + random(hi - lo + 1) : 0;
    if (nextRobotAt == 0 && hi) nextRobotAt = 1;   // 0 means "none scheduled"
}

// Faces are shorter when they come a few times a minute
static uint32_t robotShowMs() { return robotFreq == ROBOT_VERY_OFTEN ? ROBOT_SHOW_SHORT_MS : ROBOT_SHOW_MS; }

static void lockScreen() {
    locked = true;
    pendingLockAt = 0;
    if (mode == MODE_FORECAST) mode = MODE_NONE;   // unlocking goes back to Home
    robotShowing = false;
    closeOverlay();
    scheduleRobot(millis());
}

static void closeAlert() {
    robotDelete(alertRobot);
    alertRobot = nullptr;
    if (alertLayer) lv_obj_delete(alertLayer);
    alertLayer = nullptr;
    timerAlert = false;
    alertCloseOnly = false;
    alertBtn = nullptr;
    if (remindBig) {   // another alert took its place: it's still due, so it comes back after that one
        remindBig = false;
        remindUp = -1;
    }
}

// The cell is nearly flat: a worried robot until Knob 4 is pressed or held
static void showBatteryAlert() {
    closeAlert();
    timerAlert = alertCloseOnly = true;
    const ThemeColors &th = theme();
    alertLayer = card(lv_layer_top(), 48, 52, 384, 216);
    lv_obj_set_style_border_color(alertLayer, col(th.high), 0);
    lv_obj_set_style_border_width(alertLayer, 3, 0);
    alertRobot = robotCreate(alertLayer, RB_WORRIED, 109, 4, 0.33f, th.accent, th.surface, 0);
    char buf[48];
    snprintf(buf, sizeof(buf), "Battery %d%%", batteryPercent());
    text(alertLayer, F28, th.ink, LV_ALIGN_TOP_MID, 0, 88, buf);
    snprintf(buf, sizeof(buf), "%.2f V. Plug in the back USB-C port to charge.", batteryVolts);
    lv_obj_t *m = text(alertLayer, F14, th.muted, LV_ALIGN_TOP_MID, 0, 126, buf);
    lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(m, 340);
    lv_obj_set_style_text_align(m, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 126);
    text(alertLayer, F14, th.muted, LV_ALIGN_BOTTOM_MID, 0, -14, "Press Knob 4 to close");
}

// The countdown reached zero: a happy robot until Knob 4 is pressed or held
static void showCountdownAlert() {
    closeAlert();
    timerAlert = alertCloseOnly = true;
    const ThemeColors &th = theme();
    alertLayer = card(lv_layer_top(), 40, 50, 400, 220);
    lv_obj_set_style_border_color(alertLayer, col(th.warn), 0);
    lv_obj_set_style_border_width(alertLayer, 3, 0);
    alertRobot = robotCreate(alertLayer, RB_HAPPY, 125, 4, 0.31f, th.accent, th.surface, 0);
    text(alertLayer, F28, th.ink, LV_ALIGN_TOP_MID, 0, 80, "Time's up!");
    char buf[48];
    snprintf(buf, sizeof(buf), "Your %d min countdown has finished.", cdMin);
    text(alertLayer, F14, th.muted, LV_ALIGN_TOP_MID, 0, 118, buf);
    lv_obj_t *b = box(alertLayer, 16, 150, 362, 42, th.warn);
    text(b, F20, th.bg, LV_ALIGN_CENTER, 0, 0, "Press Knob 4 to close");
}

// ---- Reminders ----

static lv_obj_t *remindIconAt(lv_obj_t *parent, int icon, int size, uint32_t color, int x, int y) {
    static lv_image_dsc_t dsc[2][RI_COUNT];
    if (icon < 0 || icon >= RI_COUNT) icon = RI_BELL;
    lv_image_dsc_t &d = dsc[size == 36][icon];
    if (!d.data) {
        d.header.magic = LV_IMAGE_HEADER_MAGIC;
        d.header.cf = LV_COLOR_FORMAT_A8;
        d.header.w = d.header.h = d.header.stride = size;
        d.data_size = size * size;
        d.data = size == 36 ? REMIND_ICONS_36[icon] : REMIND_ICONS_24[icon];
    }
    return tinted(parent, &d, color, x, y);
}

static uint32_t dayStamp(time_t at) {
    struct tm t;
    localtime_r(&at, &t);
    return (uint32_t)(t.tm_year + 1900) * 1000 + t.tm_yday;
}

static bool remindPaused() { return remindSt.pausedDay && remindSt.pausedDay == dayStamp(time(nullptr)); }

// Between its two times, on one of its days? (8 PM to 1 AM: after midnight still counts as the day before)
static bool remindInWindow(const Remind &e, time_t at) {
    struct tm t;
    localtime_r(&at, &t);
    int m = t.tm_hour * 60 + t.tm_min, wd = (t.tm_wday + 6) % 7;
    if (e.from <= e.to) return (e.days & (1 << wd)) && m >= e.from && m <= e.to;
    if (m >= e.from) return e.days & (1 << wd);
    return m <= e.to && (e.days & (1 << ((wd + 6) % 7)));
}

// When it's due next, counting from `after` (0: never)
static uint32_t remindNextFrom(const Remind &e, time_t after) {
    if (!e.days) return 0;
    if (!e.daily && remindInWindow(e, after + e.every * 60)) return after + e.every * 60;
    struct tm t0;
    localtime_r(&after, &t0);
    for (int add = 0; add < 9; add++) {   // else the next time its hours start (or its set time)
        struct tm t = t0;
        t.tm_mday += add;
        t.tm_hour = e.from / 60;
        t.tm_min = e.from % 60;
        t.tm_sec = 0;
        t.tm_isdst = -1;
        time_t at = mktime(&t);
        if (at > after && (e.days & (1 << ((t.tm_wday + 6) % 7)))) return at;
    }
    return 0;
}

// "9 AM", or "9:30 AM"
static void shortTime(char *b, size_t n, int m) {
    if (m % 60) minutesText(b, n, m);
    else hourText(b, n, m / 60);
}

// "Every 45 min, 9 AM - 6 PM", "Mon to Fri at 6:00 PM"
static void remindWhen(const Remind &e, char *b, size_t n) {
    char f[16], t[16], d[32];
    if (e.daily) {
        minutesText(f, sizeof(f), e.from);
        schedDaysText(d, sizeof(d), e.days);
        snprintf(b, n, "%s at %s", d, f);
        return;
    }
    shortTime(f, sizeof(f), e.from);
    shortTime(t, sizeof(t), e.to);
    if (e.every < 60) snprintf(d, sizeof(d), "%d min", e.every);
    else if (e.every % 60) snprintf(d, sizeof(d), "%d h %d min", e.every / 60, e.every % 60);
    else snprintf(d, sizeof(d), "%d h", e.every / 60);
    snprintf(b, n, "Every %s, %s - %s", d, f, t);
}

// "3:17 PM", with the day when it isn't today
static void remindAt(char *b, size_t n, uint32_t at) {
    time_t when = at;
    struct tm t;
    localtime_r(&when, &t);
    char hm[16];
    minutesText(hm, sizeof(hm), t.tm_hour * 60 + t.tm_min);
    if (dayStamp(when) == dayStamp(time(nullptr))) snprintf(b, n, "%s", hm);
    else snprintf(b, n, "%s %s", SHORT_DAYS[t.tm_wday], hm);
}

static void remindNextText(char *b, size_t n) {
    if (!remindCount) { snprintf(b, n, "Add them in the PC app"); return; }
    if (remindPaused()) { snprintf(b, n, "Paused for today"); return; }
    int on = 0;
    uint32_t next = 0;
    for (int i = 0; i < remindCount; i++) {
        if (!reminds[i].on || !reminds[i].days) continue;
        on++;
        if (remindSt.next[i] && (!next || remindSt.next[i] < next)) next = remindSt.next[i];
    }
    if (!on) { snprintf(b, n, "All off"); return; }
    char at[24];
    if (next) remindAt(at, sizeof(at), next);
    if (next) snprintf(b, n, "%d on, next %s", on, at);
    else snprintf(b, n, "%d on", on);
}

static void remindSaveState() {
    File f = LittleFS.open("/remindst.bin", "w");
    if (!f) return;
    f.write((const uint8_t *)&remindSt, sizeof(remindSt));
    f.close();
}

static void remindSave() {
    File f = LittleFS.open("/remind.bin", "w");
    if (f) {
        uint8_t n = remindCount;
        f.write(&n, 1);
        f.write((const uint8_t *)reminds, sizeof(Remind) * remindCount);
        f.close();
    }
    remindSaveState();
}

static void remindLoad() {
    reminds = (Remind *)ps_calloc(REMIND_MAX + 1, sizeof(Remind));
    remindIn = (Remind *)ps_calloc(REMIND_MAX, sizeof(Remind));
    if (!reminds || !remindIn) return;
    File f = LittleFS.exists("/remind.bin") ? LittleFS.open("/remind.bin", "r") : File();
    if (f) {
        uint8_t n = 0;
        if (f.read(&n, 1) == 1 && n <= REMIND_MAX && f.size() == 1 + sizeof(Remind) * n) {
            f.read((uint8_t *)reminds, sizeof(Remind) * n);
            remindCount = n;
            for (int i = 0; i < n; i++) reminds[i].name[23] = reminds[i].note[100] = 0;
        }
        f.close();
    }
    f = LittleFS.exists("/remindst.bin") ? LittleFS.open("/remindst.bin", "r") : File();
    if (f) {
        if (f.size() == sizeof(remindSt)) f.read((uint8_t *)&remindSt, sizeof(remindSt));
        f.close();
    }
}

// The list, for the PC app's window ("!rm" lines, then "!rme <n>")
static void remindSendList() {
    for (int i = 0; i < remindCount; i++) {
        const Remind &e = reminds[i];
        pcPrintf("!rm %d on=%u ic=%u daily=%u days=%u every=%u from=%u to=%u next=%lu done=%u | %s | %s\n", i, e.on, e.icon, e.daily,
                 e.days, e.every, e.from, e.to, (unsigned long)remindSt.next[i], remindSt.done[i], e.name, e.note);
    }
    pcPrintf("!rme %d paused=%d\n", remindCount, remindPaused() ? 1 : 0);
}

static void remindChanged() {
    remindSaveState();
    if (pcConnected()) remindSendList();
}

// A press in Settings, Reminders: row 0 pauses them all for today
static void remindToggle(int row) {
    if (row == 0) {
        if (!remindCount) return;
        remindSt.pausedDay = remindPaused() ? 0 : dayStamp(time(nullptr));
        Serial.printf("ui: reminders %s\n", remindPaused() ? "paused for today" : "back on");
        remindChanged();
        return;
    }
    if (row > remindCount) return;
    Remind &e = reminds[row - 1];
    e.on = !e.on;
    remindSt.next[row - 1] = e.on ? remindNextFrom(e, time(nullptr)) : 0;
    remindSave();
    if (pcConnected()) remindSendList();
    Serial.printf("ui: reminder %d %s\n", row - 1, e.on ? "on" : "off");
}

static void remindClose() {
    if (remindBig) closeAlert();   // clears remindUp too
    else if (remindCard) closeToast();
    remindUp = -1;
}

// White edge on the big card's highlighted button
static void remindMark() {
    for (int i = 0; i < 3; i++) lv_obj_set_style_border_width(remindBtn[i], i == remindSel ? 3 : 0, 0);
}

static void remindHead(char *b, size_t n) {
    char at[24];
    remindAt(at, sizeof(at), remindDueAt);
    snprintf(b, n, "Reminder, %s", at);
}

static void remindBigCard() {
    const Remind &e = reminds[remindUp];
    const ThemeColors &th = theme();
    timerAlert = true;
    alertLayer = card(lv_layer_top(), 20, 34, 440, 256);
    lv_obj_set_style_border_color(alertLayer, col(th.accent), 0);
    lv_obj_set_style_border_width(alertLayer, 3, 0);
    lv_obj_t *badge = box(alertLayer, 13, 13, 56, 56, th.bg, 12);
    remindIconAt(badge, e.icon, 36, th.accent, 10, 10);
    char head[40], line[64];
    remindHead(head, sizeof(head));
    text(alertLayer, F14, th.accent, LV_ALIGN_TOP_LEFT, 83, 16, head);
    lv_obj_t *n = text(alertLayer, F28, th.ink, LV_ALIGN_TOP_LEFT, 83, 34, e.name);
    oneLine(n);
    lv_obj_set_width(n, 236);
    alertRobot = robotCreate(alertLayer, RB_LOOK, 326, 14, 0.2f, th.accent, th.surface, 0);
    lv_obj_t *t = text(alertLayer, F20, th.ink, LV_ALIGN_TOP_LEFT, 13, 80, e.note);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_set_size(t, 408, 3 * lv_font_get_line_height(F20));
    int done = remindUp < REMIND_MAX ? remindSt.done[remindUp] : 0;
    if (remindUp == REMIND_TRY) {
        snprintf(line, sizeof(line), "Just a try from the PC app");
    } else {
        remindWhen(e, line, sizeof(line));
        char *comma = strchr(line, ',');   // "Every 45 min", without its hours
        if (comma && !e.daily) *comma = 0;
        size_t l = strlen(line);
        if (done) snprintf(line + l, sizeof(line) - l, ". Done %d time%s today.", done, done == 1 ? "" : "s");
    }
    lv_obj_t *f = text(alertLayer, F14, th.muted, LV_ALIGN_TOP_LEFT, 13, 164, line);
    oneLine(f);
    lv_obj_set_width(f, 408);
    static const char *NAMES[3] = {LV_SYMBOL_OK " Done", "In 10 min", "Skip"};
    for (int i = 0; i < 3; i++) {
        remindBtn[i] = box(alertLayer, 13 + i * 139, 188, 130, 48, i ? th.line : th.ok);
        lv_obj_set_style_border_color(remindBtn[i], col(th.ink), 0);
        lv_obj_t *l = text(remindBtn[i], F20, i ? th.ink : th.bg, LV_ALIGN_CENTER, 0, 0, NAMES[i]);
        if (i == 1) setFitted(l, 116, {"In 10 min", "10 min"});
    }
    remindMark();
}

// During a game: along the top, so the page stays visible. Another card can replace it; it comes back.
static void remindSmallCard() {
    const Remind &e = reminds[remindUp];
    closeToast();
    const ThemeColors &th = theme();
    toastLayer = card(lv_layer_top(), 40, 6, 400, 80);
    lv_obj_set_style_border_color(toastLayer, col(th.accent), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    lv_obj_t *badge = box(toastLayer, 10, 14, 48, 48, th.bg, 12);
    remindIconAt(badge, e.icon, 24, th.accent, 12, 12);
    char head[40];
    remindHead(head, sizeof(head));
    const struct { const lv_font_t *f; uint32_t c; int y; const char *s; } L[] = {{F14, th.accent, 6, head}, {F20, th.ink, 24, e.name}, {F14, th.muted, 50, e.note}};
    for (auto &l : L) {
        lv_obj_t *o = text(toastLayer, l.f, l.c, LV_ALIGN_TOP_LEFT, 70, l.y, l.s);
        oneLine(o);
        lv_obj_set_width(o, 220);
    }
    lv_obj_t *b = box(toastLayer, 304, 12, 80, 52, th.ok);
    text(b, F20, th.bg, LV_ALIGN_CENTER, 0, 0, "Done");
    toastUntil = remindShownMs + REMIND_WAIT_MS + 5000;   // checkReminds closes it before this
    remindCard = toastLayer;
}

static void remindShow(int i) {
    pendingLockAt = 0;
    closeOverlay();
    if (!gameActive()) closeAlert();
    remindUp = i;
    remindSel = 0;
    remindShownMs = millis();
    remindDueAt = (uint32_t)time(nullptr);
    remindBig = !gameActive();
    if (remindBig) remindBigCard();
    else remindSmallCard();
    Serial.printf("ui: reminder %d due (%s card)\n", i, remindBig ? "big" : "small");
}

// Done (0), again in 10 min (1) or skip (2)
static void remindAct(int what) {
    if (remindUp < 0) return;
    int i = remindUp;
    bool big = remindBig, real = i != REMIND_TRY;
    const Remind &e = reminds[i];
    time_t now = time(nullptr);
    remindClose();
    if (real) {
        if (what == 0) remindSt.done[i]++;
        remindSt.next[i] = what == 1 ? (uint32_t)now + REMIND_SNOOZE_MIN * 60 : remindNextFrom(e, now);
        remindChanged();
    }
    if (big && !(locked && sleepShown)) rebuild();   // the sleeping robot isn't disturbed
    Serial.printf("ui: reminder %d %s\n", i, what == 0 ? "done" : what == 1 ? "in 10 min" : "skipped");
    if (what == 2) return;
    closeToast();   // a notification that came over it
    const ThemeColors &th = theme();
    uint32_t tone = what == 0 ? th.ok : th.accent;
    toastLayer = card(lv_layer_top(), 40, 6, 400, 80);
    lv_obj_set_style_border_color(toastLayer, col(tone), 0);
    lv_obj_set_style_border_width(toastLayer, 2, 0);
    toastRobot = robotCreate(toastLayer, what == 0 ? RB_HAPPY : RB_WINK, 10, 12, 0.2f, th.accent, th.surface, TOAST_MS);
    char a[40], b[40], c[48], at[24] = "";
    if (real && remindSt.next[i]) remindAt(at, sizeof(at), remindSt.next[i]);
    snprintf(a, sizeof(a), what == 0 ? "%s done" : "%s", e.name);
    if (what == 1) snprintf(b, sizeof(b), "Again in %d min", REMIND_SNOOZE_MIN);
    else if (!real) snprintf(b, sizeof(b), "Nice!");
    else if (remindSt.done[i] == 1) snprintf(b, sizeof(b), "First one today, nice!");
    else snprintf(b, sizeof(b), "%d today, nice!", remindSt.done[i]);
    if (at[0]) snprintf(c, sizeof(c), "%s %s", what == 0 ? "Next one:" : "At", at);
    else snprintf(c, sizeof(c), "%s", real ? "" : "Just a try");
    const struct { const lv_font_t *f; uint32_t c; int y; const char *s; } L[] = {{F14, tone, 6, a}, {F20, th.ink, 24, b}, {F14, th.muted, 50, c}};
    for (auto &l : L) {
        lv_obj_t *o = text(toastLayer, l.f, l.c, LV_ALIGN_TOP_LEFT, 118, l.y, l.s);
        oneLine(o);
        lv_obj_set_width(o, 270);
    }
    toastUntil = millis() + TOAST_MS;
}

// Nobody answered for 2 minutes: it goes to the notifications, and the next one counts from when it came
static void remindMissed() {
    int i = remindUp;
    char head[40];
    remindHead(head, sizeof(head));
    remindClose();
    Serial.printf("ui: reminder %d not answered\n", i);
    if (i != REMIND_TRY) {
        remindSt.next[i] = remindNextFrom(reminds[i], remindDueAt);
        remindChanged();
        notesAdd("rem", head, reminds[i].name, reminds[i].note);
    }
    if (!controlsUp && !timerAlert && !(locked && sleepShown)) rebuild();
}

// The deck has no clock chip: until the internet sets it, the time is the firmware's build time.
// A jump against millis() means it's been set; without Wi-Fi, reminders start after 3 minutes anyway.
static bool remindClockSet() {
    static bool ok = false;
    static int64_t base = 0;
    int64_t off = (int64_t)time(nullptr) - millis() / 1000;
    if (!base) base = off;
    if (!ok) ok = llabs(off - base) > 90 || millis() > 180000;
    return ok;
}

// Polled from appUpdate, once a second
static void checkReminds() {
    if (!reminds || !remindIn) return;
    if (remindUp >= 0) {
        if (millis() - remindShownMs > REMIND_WAIT_MS) remindMissed();
        else if (!remindBig && !toastLayer && !controlsUp) remindSmallCard();
        return;
    }
    if (!remindClockSet()) return;
    time_t now = time(nullptr);
    uint32_t day = dayStamp(now);
    bool changed = false;
    if (remindSt.day != day) {   // a new day: the counts start again
        remindSt.day = day;
        memset(remindSt.done, 0, sizeof(remindSt.done));
        changed = true;
    }
    static const char *tz = nullptr;
    if (tz && tz != city().tz) memset(remindSt.next, 0, sizeof(remindSt.next));   // another city: work the times out again
    tz = city().tz;
    bool paused = remindPaused(), quiet = paused || nightHours();
    for (int i = 0; i < remindCount; i++) {
        const Remind &e = reminds[i];
        uint32_t &next = remindSt.next[i];
        if (!e.on || !e.days) continue;
        if (!next || next > (uint32_t)now + 9 * 86400) {
            next = remindNextFrom(e, now);
            changed = true;
        } else if (next <= (uint32_t)now) {
            if (quiet || now - next > 15 * 60) {   // night, paused, or the deck was off when it was due
                if (!quiet && e.daily) {
                    char at[24], head[40];
                    remindAt(at, sizeof(at), next);
                    snprintf(head, sizeof(head), "Reminder missed, %s", at);
                    notesAdd("rem", head, e.name, e.note);
                }
                next = remindNextFrom(e, now);
                changed = true;
            } else if (!timerAlert && !controlsUp && !toastLayer) {   // else it waits for that to go
                remindShow(i);
                break;
            }
        }
    }
    if (changed) remindChanged();
}

// One "@rm" or "@rmtry" line from the PC app
static void remindLine(int i, char *fields, char *text, bool tryIt) {
    if (!reminds || !remindIn) return;
    Remind e = {};
    e.on = 1;
    e.days = 127;
    e.every = 60;
    e.from = 9 * 60;
    e.to = 18 * 60;
    char *save = nullptr;
    for (char *kv = strtok_r(fields, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
        char *eq = strchr(kv, '=');
        if (!eq) continue;
        *eq = 0;
        int v = atoi(eq + 1);
        if (!strcmp(kv, "on")) e.on = v ? 1 : 0;
        else if (!strcmp(kv, "ic")) e.icon = v >= 0 && v < RI_PAUSE ? v : RI_BELL;
        else if (!strcmp(kv, "daily")) e.daily = v ? 1 : 0;
        else if (!strcmp(kv, "days")) e.days = v & 127;
        else if (!strcmp(kv, "every")) e.every = constrain(v, 5, 720);
        else if (!strcmp(kv, "from")) e.from = constrain(v, 0, 1439);
        else if (!strcmp(kv, "to")) e.to = constrain(v, 0, 1439);
    }
    if (text) {
        char *bar = strchr(text, '|');
        if (bar) *bar = 0;
        char *end = text + strlen(text);
        while (end > text && end[-1] == ' ') *--end = 0;
        strlcpy(e.name, text, sizeof(e.name));
        if (bar) strlcpy(e.note, bar[1] == ' ' ? bar + 2 : bar + 1, sizeof(e.note));
    }
    if (!tryIt) {
        if (i >= 0 && i < REMIND_MAX) remindIn[i] = e;
        return;
    }
    if ((remindUp >= 0 && remindUp != REMIND_TRY) || controlsUp || (timerAlert && !remindBig)) return;   // a real one is up
    remindClose();
    closeToast();
    reminds[REMIND_TRY] = e;
    remindShow(REMIND_TRY);
}

// "@rme <n>": the new list is complete. One that kept its name keeps today's count, and its next
// time too if its schedule is the same.
static void remindTake(int n) {
    if (!reminds || !remindIn) return;
    n = constrain(n, 0, REMIND_MAX);
    if (remindUp >= 0) remindClose();
    time_t now = time(nullptr);
    uint32_t next[REMIND_MAX] = {};
    uint16_t done[REMIND_MAX] = {};
    for (int i = 0; i < n; i++) {
        const Remind &e = remindIn[i];
        for (int k = 0; k < remindCount; k++) {
            const Remind &o = reminds[k];
            if (strcmp(o.name, e.name)) continue;
            done[i] = remindSt.done[k];
            if (o.on && o.daily == e.daily && o.days == e.days && o.from == e.from && (e.daily || (o.every == e.every && o.to == e.to)))
                next[i] = remindSt.next[k];
            break;
        }
        if (!e.on) next[i] = 0;
        else if (!next[i]) next[i] = remindNextFrom(e, now);
    }
    memcpy(reminds, remindIn, sizeof(Remind) * n);
    memcpy(remindSt.next, next, sizeof(next));
    memcpy(remindSt.done, done, sizeof(done));
    remindCount = n;
    if (listKind == LIST_REMIND) listSel = min(listSel, n);
    remindSave();
    remindSendList();
    Serial.printf("ui: %d reminders\n", n);
    if (!locked && !controlsUp && !timerAlert) rebuild();
}

// Shown when a phase ends; Knob 4 press starts the next one, hold just closes it
static void showAlert(bool focusEnded) {
    closeAlert();
    timerAlert = true;
    alertShownMs = millis();
    const ThemeColors &th = theme();
    uint32_t next = phaseColor(phase);
    alertLayer = card(lv_layer_top(), 40, 50, 400, 220);
    lv_obj_set_style_border_color(alertLayer, col(next), 0);
    lv_obj_set_style_border_width(alertLayer, 3, 0);
    alertRobot = robotCreate(alertLayer, RB_HAPPY, 125, 4, 0.31f, th.accent, th.surface, 0);
    text(alertLayer, F28, th.ink, LV_ALIGN_TOP_MID, 0, 80, focusEnded ? "Focus done!" : "Break over");
    char buf[64];
    if (focusEnded) {
        snprintf(buf, sizeof(buf), "Session %d of %d. Time for a %d min break.", sessionsDone, SESSIONS_PER_ROUND, (int)(phaseMs(phase) / 60000));
    } else {
        snprintf(buf, sizeof(buf), "Ready for focus session %d of %d.", sessionsDone + 1, SESSIONS_PER_ROUND);
    }
    text(alertLayer, F14, th.muted, LV_ALIGN_TOP_MID, 0, 118, buf);
    lv_obj_t *b = alertBtn = box(alertLayer, 16, 144, 362, 42, next);
    text(b, F20, th.bg, LV_ALIGN_CENTER, 0, 0, focusEnded ? "Press to start break" : "Press to start focus");
    text(alertLayer, F14, th.muted, LV_ALIGN_TOP_MID, 0, 192, "Hold Knob 4 to skip");
}

// by: what asked for it, for the PC app's log
static void timerStartPause(const char *by) {
    if (timerRunning) {
        timerLeft = timerRemaining();
        if (timerLeft == 0) timerLeft = 1;
        timerRunning = false;
    } else {
        pomodoroEnd = millis() + (timerLeft ? timerLeft : phaseMs(phase));
        timerRunning = true;
    }
    Serial.printf("timer: %s %s (%s)\n", phaseName(phase), timerRunning ? "started" : "paused", by);
    pcPrintf("!timer %s %s | %s\n", phase == PH_FOCUS ? "focus" : "break", timerRunning ? "start" : "pause", by);
}

static void timerReset() {
    timerRunning = false;
    timerLeft = 0;
    phase = PH_FOCUS;
    sessionsDone = 0;
}

static void phaseComplete() {
    bool focusEnded = phase == PH_FOCUS;
    timerRunning = false;
    timerLeft = 0;
    if (focusEnded) {
        sessionsDone++;
        phase = sessionsDone >= SESSIONS_PER_ROUND ? PH_LONG : PH_SHORT;
    } else {
        if (phase == PH_LONG) sessionsDone = 0;   // a new round of four
        phase = PH_FOCUS;
    }
    Serial.printf("timer: %s finished, next %s\n", focusEnded ? "focus" : "break", phaseName(phase));
    locked = false;   // the finish card wakes the deck from its clock
    robotShowing = false;
    showAlert(focusEnded);
}

// Mostly random, nudged by the hour and the weather
static RobotExpr pickRobotExpr() {
    char hm[8];
    bool pm;
    struct tm t;
    clockText(hm, sizeof(hm), pm, t);
    if ((t.tm_hour >= 23 || t.tm_hour < 6) && random(10) < 7) return RB_SLEEPY;
    WeatherData w = weatherGet();
    if (w.valid) {
        WeatherKind k = weatherKind(w.code, w.day);
        if ((k == WX_RAIN || k == WX_DRIZZLE || k == WX_STORM) && random(10) < 3) return RB_SAD;
        if (k == WX_SUNNY && random(10) < 3) return RB_HAPPY;
    }
    static const RobotExpr DAYTIME[] = {RB_NEUTRAL, RB_HAPPY, RB_WINK, RB_LOVE, RB_LOOK, RB_LOOK, RB_SURPRISED, RB_NEUTRAL};
    return DAYTIME[random(COUNT(DAYTIME))];
}

static void hideControls() {
    controlsUp = false;
    if (controlsLayer) lv_obj_delete(controlsLayer);
    controlsLayer = nullptr;
}

// ---- Knob 4 flow ----

static const char *modeName() {
    switch (mode) {
        case MODE_HIGHLIGHT: return "highlight";
        case MODE_FOCUS: return "focus";
        case MODE_LIST: return "list";
        case MODE_WIFI: return "wifi";
        case MODE_REMOTE: return "remote";
        case MODE_KEYS: return "keys";
        case MODE_PAIR: return "pair";
        case MODE_FORECAST: return forecastDays ? "forecast-days" : "forecast-hours";
        case MODE_NOTES: return "notes";
        case MODE_NOTE: return "note";
        case MODE_ABOUT: return "about";
        default: return "none";
    }
}

static void logState(const char *why) {
    char tb[16];
    timerText(tb, sizeof(tb));
    char sw[16], cd[16];
    swText(sw, sizeof(sw), nullptr, 0, swElapsed());
    msText(cd, sizeof(cd), cdRemaining());
    Serial.printf("ui: %s -> page=%s mode=%s sel=%d list=%d/%d locked=%d controls=%d theme=%d timer=%s/%s/%s/%d alert=%d robot=%d "
                  "tk=%s sw=%s/%s/%d cd=%s/%s/%d heap=%u\n",
                  why, PAGE_NAMES[page], modeName(), sel, listKind, listSel, locked, controlsUp, themeIndex(),
                  phaseName(phase), timerRunning ? "run" : timerActive() ? "paused" : "idle", tb, sessionsDone, timerAlert, robotShowing,
                  TK_NAMES[timerKind], swRunning ? "run" : "stop", sw, swLapCount, cdRunning ? "run" : cdActive() ? "paused" : "idle", cd, cdMin,
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}

static int highlightCount() {
    if (page == PAGE_SETTINGS) return SET_COUNT;
    findStops();
    return stopCount;
}

static int wrap(int v, int n) { return ((v % n) + n) % n; }

static void sendWallInfo() {
    if (pcConnected()) pcPrintf("!wpinfo glass=%d cur=%s op=%d fog=%d | %s\n", themeIsGlass(), glassId(glassFind(wallChoice)), cardOpacity, cardFog, theme().name);
}

static void sendWalls() {
    sendWallInfo();
    for (int s = 0; s < GLASS_OWN_MAX; s++)
        if (glassOwnUsed(s)) pcPrintf("!wp %d %s | %s\n", s, glassOwnPicId(s), glassOwnName(s));
    pcPrintf("!wpend\n");
}

static void savePrefs() {
    Preferences p;
    p.begin("ui", false);
    p.putInt("theme", themeIndex());
    p.putInt("font", fontChoice);
    p.putString("wall", wallChoice);
    p.putInt("opacity", cardOpacity);
    p.putInt("fog", cardFog);
    p.putInt("clockMin", clockAfterMin);
    p.putString("country", regionCountry(regionCountryIdx).name);
    p.putString("city", city().name);
    p.putBool("fahrenheit", useFahrenheit);
    p.putInt("robotFreq", robotFreq);
    p.putBool("bluetooth", bluetoothOn);
    p.putInt("sleep", sleepChoice);
    p.putInt("focusMin", focusMin);
    p.putInt("breakMin", breakMin);
    p.putInt("timerKind", timerKind);
    p.putInt("cdMin", cdMin);
    auto put = [&](const char *key, const WorldClock &w) {
        if (w.country < 0) p.putString(key, "");
        else p.putString(key, String(regionCountry(w.country).name) + "|" + clockCity(w));
    };
    for (int i = 0; i < WORLD_MAX; i++) {
        char key[4] = {'w', (char)('0' + i), 0};
        put(key, world[i]);
    }
    p.putInt("worldCount", worldCount);
    p.putInt("lockClocks", lockClocks);
    p.putInt("lockLayout", lockLayout);
    put("lock2", lock2);
    p.end();
    static int sentTheme = -1, sentOpacity = -1, sentFog = -1;
    static char sentWall[12] = "";
    if (sentTheme != themeIndex() || sentOpacity != cardOpacity || sentFog != cardFog || strcmp(sentWall, wallChoice)) {   // the PC app's Wallpapers page follows
        sentTheme = themeIndex();
        sentOpacity = cardOpacity;
        sentFog = cardFog;
        strlcpy(sentWall, wallChoice, sizeof(sentWall));
        sendWallInfo();
    }
}

static void loadPrefs() {
    Preferences p;
    p.begin("ui", false);
    themeSelect(p.getInt("theme", 0));
    fontChoice = constrain((int)p.getInt("font", -1), -1, themeFontCount() - 1);
    if (p.isKey("wall")) strlcpy(wallChoice, p.getString("wall", "soft").c_str(), sizeof(wallChoice));
    cardOpacity = constrain((int)p.getInt("opacity", 40), 0, 100) / 10 * 10;
    cardFog = constrain((int)p.getInt("fog", 100), 0, 100) / 10 * 10;
    clockAfterMin = p.getInt("clockMin", CLOCK_AFTER_DEFAULT_MIN);
    String country = p.getString("country", REGION_DEFAULT_COUNTRY);
    String cityName = p.getString("city", REGION_DEFAULT_CITY);
    useFahrenheit = p.getBool("fahrenheit", false);
    // "robot" was the old setting, from before Very often was added at the top of the list
    bluetoothOn = p.getBool("bluetooth", true);
    sleepChoice = constrain(p.getInt("sleep", 2), 0, COUNT(SLEEP_CHOICES) - 1);
    int oldFreq = p.getInt("robot", -1);
    robotFreq = constrain(p.getInt("robotFreq", oldFreq >= 0 ? oldFreq + 1 : 2), 0, COUNT(ROBOT_CHOICES) - 1);
    focusMin = p.getInt("focusMin", 25);
    breakMin = p.getInt("breakMin", 5);
    timerKind = constrain(p.getInt("timerKind", TK_POMODORO), 0, TK_COUNT - 1);
    cdMin = p.getInt("cdMin", 10);
    notifyOn = p.getBool("nOn", true);
    calRemindMin = p.getInt("nCal", 10);
    notifyNight = p.getBool("nNight", false);
    schedCount = p.getUChar("schedN", 0);
    if (schedCount > SCHED_MAX) schedCount = 0;
    if (schedCount && p.getBytesLength("sched") != sizeof(SchedKey) * schedCount) schedCount = 0;
    if (schedCount) p.getBytes("sched", sched, sizeof(SchedKey) * schedCount);
    // World clocks: a city for every slot until changed ("" = a slot left empty); three shown at first
    static const char *DEF[WORLD_MAX][2] = {{"United Kingdom", "London"}, {"United States", "New York"}, {"Japan", "Tokyo"},
                                            {"Australia", "Sydney"}, {"United Arab Emirates", "Dubai"}, {"France", "Paris"},
                                            {"Singapore", "Singapore"}, {"United States", "Los Angeles"}};
    auto get = [&](const char *key, const char *defCountry, const char *defCity, WorldClock &w) {
        w = WorldClock();
        String v = p.isKey(key) ? p.getString(key, "") : String(defCountry) + "|" + defCity;
        int bar = v.indexOf('|');
        if (bar > 0) regionFind(v.substring(0, bar).c_str(), v.substring(bar + 1).c_str(), w.country, w.city);
    };
    for (int i = 0; i < WORLD_MAX; i++) {
        char key[4] = {'w', (char)('0' + i), 0};
        get(key, DEF[i][0], DEF[i][1], world[i]);
    }
    worldCount = constrain(p.getInt("worldCount", 3), 1, WORLD_MAX);
    lockClocks = p.getInt("lockClocks", 1) == 2 ? 2 : 1;
    lockLayout = p.getInt("lockLayout", LAYOUT_SIDE) == LAYOUT_STACK ? LAYOUT_STACK : LAYOUT_SIDE;
    get("lock2", "United Kingdom", "London", lock2);
    p.end();
    if (!regionFind(country.c_str(), cityName.c_str(), regionCountryIdx, regionCityIdx) &&
        !regionFind(REGION_DEFAULT_COUNTRY, REGION_DEFAULT_CITY, regionCountryIdx, regionCityIdx)) {
        regionCountryIdx = regionCityIdx = 0;
    }
}

static void setSoundNote(const char *msg) {
    strlcpy(soundNote, msg, sizeof(soundNote));
    soundNoteUntil = millis() + 4000;
}

// The PC plays it: "!sound <i>", answered with "@sndplay <i> dur=<s>" (or err=nofile)
static void startSound(int i) {
    if (i < 0 || i >= SOUND_COUNT) return;
    if (!pcConnected()) {
        playing = -1;
        setSoundNote("Open the PC app to play sounds");
        Serial.printf("ui: sound %d (%s), but the PC app isn't running\n", i, SOUND_NAMES[i]);
        return;
    }
    playing = i;
    playStart = millis();
    pcPrintf("!sound %d\n", i);
}

static void openList(ListKind k, int current) {
    mode = MODE_LIST;
    listKind = k;
    listSel = current;
}

static void mainTurn(int delta) {
    if (remindBig) {   // the reminder's buttons
        remindSel = constrain(remindSel + delta, 0, 2);
        remindMark();
        return;
    }
    if (locked || controlsUp || timerAlert) return;
    touchFirst = -1;
    switch (mode) {
        case MODE_NONE:
            // Page switching kept its feel when the rest of Knob 4 was reversed, so it now runs the
            // same way as lists. The strip itself stays Home, Monitor, Sounds, Timer, Settings.
            page = (Page)wrap(page + delta, PAGE_COUNT);
            rebuild();
            showPageSwitcher();
            break;
        case MODE_HIGHLIGHT:
            if (highlightCount()) sel = wrap(sel + delta, highlightCount());
            rebuild();
            break;
        case MODE_LIST:
            listSel = wrap(listSel + delta, listCount());
            rebuild();
            break;
        case MODE_FORECAST:   // two views, so either direction switches
            forecastDays = !forecastDays;
            rebuild();
            break;
        case MODE_NOTES:
        case MODE_NOTE:   // the list's highlight (Clear all is before the first), or the next one to read
            if (mode == MODE_NOTES && noteCount && (noteClr ? true : noteSel == 0 && delta < 0)) {
                noteClr = delta < 0 ? NC_PICKED : NC_NO;
                if (delta > 0) noteSel = 0;
                rebuild();
            } else if (noteCount) {
                noteSel = constrain(noteSel + delta, 0, noteCount - 1);
                rebuild();
            }
            break;
        default:
            break;
    }
    logState("turn");
}

static void mainPress() {
    touchFirst = -1;
    int row = 0;   // Settings: which row the highlight is on
    if (remindBig || remindCard) {   // a reminder: the highlighted button, or Done on the small card
        if (millis() - remindShownMs > 500) remindAct(remindBig ? remindSel : 0);   // not a press meant for the page
        return;
    }
    if (timerAlert && alertCloseOnly) {
        closeAlert();
        rebuild();
        logState("alert: closed");
        return;
    }
    if (timerAlert) {   // start the next phase
        if (millis() - alertShownMs < ALERT_GUARD_MS) return;   // that press was meant for the page
        closeAlert();
        timerStartPause(touchPress ? "touch on the finish card" : "Knob 4 on the finish card");
        rebuild();
        logState("alert: start next");
        return;
    }
    if (locked && sleepShown && lockRobot) {
        // Asleep: wake up first (eyes open, a look around); appUpdate unlocks when that's done
        if (!robotWaking(lockRobot)) {
            robotWake(lockRobot);
            Serial.println("robot: waking up");
        }
        return;
    }
    if (locked) {
        locked = false;
        robotShowing = false;
        rebuild();
        logState("unlock");
        return;
    }
    switch (mode) {
        case MODE_NONE:
            if (page == PAGE_HOME) {
                if (pendingLockAt) {   // second quick press: the forecast instead of the clock
                    pendingLockAt = 0;
                    mode = MODE_FORECAST;
                    forecastDays = false;
                } else {               // appUpdate locks if no second press comes
                    pendingLockAt = millis() + DOUBLE_PRESS_MS;
                    if (!pendingLockAt) pendingLockAt = 1;
                    logState("press: waiting for a second press");
                    return;
                }
            } else {
                mode = highlightCount() ? MODE_HIGHLIGHT : MODE_NONE;
                sel = 0;
            }
            break;
        case MODE_HIGHLIGHT:
            if (page != PAGE_SETTINGS) {
                findStops();
                if (sel < 0 || sel >= stopCount) break;
                Stop st = stops[sel];
                int it = st.idx;
                if (st.kind == ST_SOUND) {
                    toggleSound(it);
                } else if (st.kind == ST_MON) {
                    focusItem = it;
                    mode = MODE_FOCUS;
                } else if (st.kind == ST_NOTES) {
                    mode = MODE_NOTES;
                    noteSel = 0;
                } else if (st.kind == ST_FORECAST) {
                    mode = MODE_FORECAST;
                    forecastDays = false;
                } else if (st.kind == ST_TPAGE) {
                    page = PAGE_TIMER;
                    mode = MODE_NONE;
                    sel = 0;
                } else if (it == TM_TITLE) {
                    openList(LIST_TIMER, timerKind);
                } else if (timerKind == TK_STOPWATCH) {
                    if (it == SW_START) swStartPause();
                    else if (it == SW_LAP) swLap();
                    else swReset();
                } else if (timerKind == TK_COUNTDOWN) {
                    if (it == CD_START) cdStartPause();
                    else if (it == CD_RESET) cdReset();
                    else {
                        int cur = 0;
                        for (int i = 0; i < COUNT(CD_CHOICES); i++) if (CD_CHOICES[i] == cdMin) cur = i;
                        openList(LIST_COUNTDOWN, cur);
                    }
                } else if (it == TM_START) timerStartPause(touchPress ? "touch on the Timer page" : "Knob 4 on the Timer page");
                else if (it == TM_RESET) timerReset();
                else if (it == TM_FOCUS) {
                    int cur = 0;
                    for (int i = 0; i < COUNT(FOCUS_CHOICES); i++) if (FOCUS_CHOICES[i] == focusMin) cur = i;
                    openList(LIST_FOCUS, cur);
                } else {
                    int cur = 0;
                    for (int i = 0; i < COUNT(BREAK_CHOICES); i++) if (BREAK_CHOICES[i] == breakMin) cur = i;
                    openList(LIST_BREAK, cur);
                }
                break;
            }
            row = setOrder[sel];
            if (row == SET_ROBOT) {
                openList(LIST_ROBOT, robotFreq);
            } else if (row == SET_THEME) {
                openList(LIST_THEME, themeIndex());
            } else if (row == SET_FONT) {
                openList(LIST_FONT, fontChoice + 1);
            } else if (row == SET_WALL) {
                openList(LIST_WALL, glassFind(wallChoice));
            } else if (row == SET_OPACITY) {
                openList(LIST_OPACITY, cardOpacity / 10);
            } else if (row == SET_FOG) {
                openList(LIST_FOG, cardFog / 10);
            } else if (row == SET_CLOCK) {
                int cur = 0;
                for (int i = 0; i < CLOCK_CHOICE_COUNT; i++) {
                    if (CLOCK_CHOICES[i] == clockAfterMin) cur = i;
                }
                openList(LIST_CLOCK, cur);
            } else if (row == SET_SLEEP) {
                openList(LIST_SLEEP, sleepChoice);
            } else if (row == SET_WORLD) {
                openList(LIST_WORLD, 0);
            } else if (row == SET_LOCKCLK) {
                openList(LIST_LOCKCLK, lockClocks - 1);
            } else if (row == SET_BLE) {
                openList(LIST_BLE, bluetoothOn ? 0 : 1);
            } else if (row == SET_SCHED) {
                openList(LIST_SCHED, 0);
            } else if (row == SET_REMIND) {
                openList(LIST_REMIND, remindCount ? 1 : 0);
            } else if (row == SET_NOTES) {
                mode = MODE_NOTES;
                noteSel = 0;
            } else if (row == SET_ABOUT) {
                mode = MODE_ABOUT;
            } else if (row == SET_PAIR) {
                mode = MODE_PAIR;
                pairNotice = 0;
                bluetoothOn = true;   // pairing needs it on
                savePrefs();
                bleStartPairing(PAIR_WINDOW_MS);
            } else if (row == SET_KEYS || row == SET_CAL) {
                keysForCalendar = row == SET_CAL;   // the same phone page has the calendar link
                mode = MODE_KEYS;   // without Wi-Fi the screen says so instead
                lastSavedKey = -1;
                keysWebStart();
                shownKeyChanges = keysWebChanges();
                for (int i = 0; i < KEY_COUNT; i++) keysBefore[i] = hidKeyConfig(i);
            } else if (row == SET_WIFI) {
                mode = MODE_WIFI;
                wifiStartPortal();
            } else if (row == SET_REGION) {
                openList(LIST_COUNTRY, regionCountryIdx);
            } else if (row == SET_UNIT) {
                openList(LIST_UNIT, useFahrenheit ? 1 : 0);
            } else if (row == SET_SERVER) {
                mode = MODE_REMOTE;
            } else if (row == SET_TOUCH) {
                disableLoopWDT();   // calibration waits for taps
                touchCalibrate();
                enableLoopWDT();
            }
            break;
        case MODE_FOCUS:
            break;
        case MODE_LIST:
            switch (listKind) {
                case LIST_THEME:
                    themeSelect(listSel);
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_FONT:
                    fontChoice = listSel - 1;
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_WALL:
                    strlcpy(wallChoice, glassId(listSel), sizeof(wallChoice));
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_OPACITY:
                    cardOpacity = listSel * 10;
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_FOG:
                    cardFog = listSel * 10;
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_CLOCK:
                    clockAfterMin = CLOCK_CHOICES[listSel];
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_COUNTRY:
                    listCountry = listSel;
                    if (pickSlot()) openList(LIST_CITY, listCountry == pickSlot()->country ? pickSlot()->city : 0);
                    else openList(LIST_CITY, listCountry == regionCountryIdx ? regionCityIdx : 0);
                    break;
                case LIST_CITY:
                    if (pickSlot()) {
                        pickSlot()->country = listCountry;
                        pickSlot()->city = listSel;
                        PickTarget done = pickTarget;
                        pickTarget = PICK_REGION;
                        if (done == PICK_WORLD) openList(LIST_WORLD, worldSlot + 1);
                        else openList(LIST_LOCKCLK, 2);
                        break;
                    }
                    regionCountryIdx = listCountry;
                    regionCityIdx = listSel;
                    applyRegion();
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_UNIT:
                    useFahrenheit = listSel == 1;
                    applyRegion();   // refetches in the new unit
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_FOCUS:
                    focusMin = FOCUS_CHOICES[listSel];
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_BREAK:
                    breakMin = BREAK_CHOICES[listSel];
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_SLEEP:
                    sleepChoice = listSel;
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_SCHED:   // a tap turns one on or off; the list stays open
                    if (listSel < schedCount) {
                        sched[listSel].on = !sched[listSel].on;
                        schedSave();
                        if (pcConnected()) schedSendList();
                        Serial.printf("ui: scheduled key %s %s\n", sched[listSel].name, sched[listSel].on ? "on" : "off");
                    }
                    break;
                case LIST_REMIND:   // a press turns one on or off (or pauses them all today); the list stays open
                    remindToggle(listSel);
                    break;
                case LIST_BLE:
                    bluetoothOn = listSel == 0;
                    bleSetEnabled(bluetoothOn);
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_ROBOT:
                    robotFreq = listSel;
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_TIMER:
                    timerKind = listSel;
                    findStops();
                    sel = max(0, stopIndex(ST_TIMER, TM_TITLE));
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_COUNTDOWN:
                    cdMin = CD_CHOICES[listSel];
                    if (!cdRunning) cdLeft = 0;   // a paused or idle countdown starts again at the new length
                    mode = MODE_HIGHLIGHT;
                    break;
                case LIST_WORLD:
                    if (listSel == 0) {
                        openList(LIST_WORLD_COUNT, worldCount - 1);
                    } else {
                        worldSlot = listSel - 1;
                        pickTarget = PICK_WORLD;
                        openList(LIST_COUNTRY, world[worldSlot].country >= 0 ? world[worldSlot].country : regionCountryIdx);
                    }
                    break;
                case LIST_WORLD_COUNT:
                    worldCount = listSel + 1;
                    openList(LIST_WORLD, 0);
                    break;
                case LIST_LOCKCLK:
                    if (listSel == 0) lockClocks = 1;
                    else if (listSel == 1) lockClocks = 2;
                    else if (listSel == 2) {
                        pickTarget = PICK_LOCK2;
                        openList(LIST_COUNTRY, lock2.country >= 0 ? lock2.country : regionCountryIdx);
                    } else {
                        openList(LIST_LOCKLAYOUT, lockLayout);
                    }
                    break;
                case LIST_LOCKLAYOUT:
                    lockLayout = listSel;
                    openList(LIST_LOCKCLK, 3);
                    break;
            }
            savePrefs();
            break;
        case MODE_PAIR: {
            // Two presses within 5 s forget every paired device
            static uint32_t armedAt = 0;
            if (pairNotice == 1 && millis() - armedAt < 5000) {
                bleForgetAll();
                pairNotice = 2;
                rebuild();   // the paired count changes
            } else {
                armedAt = millis();
                pairNotice = 1;
                refreshPairStatus();
            }
            logState("pair: forget");
            return;
        }
        case MODE_KEYS: {
            // Two presses within 5 s clear the deck password: someone holding the deck owns it
            static uint32_t armedAt = 0;
            if (lastSavedKey == -3 && millis() - armedAt < 5000) {
                authClearPassword();
                keysWebSignOut();
                lastSavedKey = -4;
            } else if (keysWebActive()) {
                armedAt = millis();
                lastSavedKey = -3;
            }
            refreshKeysStatus();
            logState("keys: password reset");
            return;   // no rebuild: just the status line changes
        }
        case MODE_WIFI:
            break;   // the phone does the work; hold closes
        case MODE_FORECAST:
            mode = MODE_NONE;
            break;
        case MODE_NOTES:
            if (noteClr) {
                noteClearPress();
            } else if (noteCount) {
                mode = MODE_NOTE;
                noteOpenAt = millis();
            }
            break;
        case MODE_NOTE:
            if (millis() - noteOpenAt < 700) return;
            noteClearOne();
            break;
        case MODE_ABOUT:
            break;
    }
    rebuild();
    logState("press");
}

static void mainHold() {
    touchFirst = -1;
    if (remindBig || remindCard) {
        remindAct(2);   // skip
        return;
    }
    if (timerAlert && alertCloseOnly) {
        closeAlert();
        rebuild();
        logState("alert: closed");
        return;
    }
    if (timerAlert) {   // skip: the next phase waits on the Timer page
        closeAlert();
        rebuild();
        logState("alert: skip");
        return;
    }
    if (locked) return;
    switch (mode) {
        case MODE_FOCUS:
            mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_LIST:
            if (listKind == LIST_CITY) openList(LIST_COUNTRY, listCountry);   // back to the countries
            else if (listKind == LIST_COUNTRY && pickTarget == PICK_WORLD) {
                pickTarget = PICK_REGION;
                openList(LIST_WORLD, worldSlot + 1);
            } else if (listKind == LIST_COUNTRY && pickTarget == PICK_LOCK2) {
                pickTarget = PICK_REGION;
                openList(LIST_LOCKCLK, 2);
            } else if (listKind == LIST_WORLD_COUNT) openList(LIST_WORLD, 0);
            else if (listKind == LIST_LOCKLAYOUT) openList(LIST_LOCKCLK, 3);
            else mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_PAIR:
            bleStopPairing();
            mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_KEYS:
            keysWebStop();
            mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_WIFI:
            wifiStopPortal();
            mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_REMOTE:
        case MODE_ABOUT:
            mode = MODE_HIGHLIGHT;
            rebuild();
            break;
        case MODE_NOTE:
            mode = MODE_NOTES;
            rebuild();
            break;
        case MODE_NOTES:
            mode = page == PAGE_SETTINGS ? MODE_HIGHLIGHT : MODE_NONE;
            rebuild();
            break;
        case MODE_HIGHLIGHT:
        case MODE_FORECAST:
            mode = MODE_NONE;
            rebuild();
            break;
        case MODE_NONE:
            pendingLockAt = 0;   // holding isn't a press: don't lock behind the controls
            showControls();
            break;
    }
    logState("hold");
}

// ---- Touch: swipe between pages, tap what Knob 4 could highlight, drag lists ----

// The page slide: the old page (moved to the top layer) slides out while the new one slides in
static lv_obj_t *slideOld = nullptr;
static int slideDir = 0;
static bool slideOver = false;   // glass: the old page slides off the new one, whose cards are in its picture
static const int SLIDE_MS = 240;

static void slideStep(void *, int32_t v) {   // v: 0 -> SCREEN_W
    if (slideOld) lv_obj_set_style_translate_x(slideOld, -slideDir * v, 0);
    if (slideOver) return;
    int32_t in = slideDir * (SCREEN_W - v);
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) lv_obj_set_style_translate_x(lv_obj_get_child(scr, i), in, 0);
}

static void slideEnd(lv_anim_t *) {
    if (slideOld) lv_obj_delete(slideOld);
    slideOld = nullptr;
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) lv_obj_set_style_translate_x(lv_obj_get_child(scr, i), 0, 0);
}

static void slideToPage(Page to, int dir) {
    lv_anim_delete(&slideOld, nullptr);
    if (slideOld) slideEnd(nullptr);
    closeOverlay();
    // Keep the old page's look: move its objects into a plain layer above the screen
    slideOld = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(slideOld);
    lv_obj_remove_flag(slideOld, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(slideOld, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(slideOld, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_color(slideOld, col(theme().bg), 0);
    lv_obj_set_style_bg_opa(slideOld, LV_OPA_COVER, 0);
    slideOver = glassy;
    if (glassy) lv_obj_set_style_bg_image_src(slideOld, glassFlip(), 0);
    lv_obj_move_background(slideOld);
    while (lv_obj_get_child_count(scr)) lv_obj_set_parent(lv_obj_get_child(scr, 0), slideOld);
    page = to;
    mode = MODE_NONE;
    sel = 0;
    slideDir = dir;
    rebuild();   // the new page, on the screen under the old one
    slideStep(nullptr, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &slideOld);
    lv_anim_set_values(&a, 0, SCREEN_W);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_custom_exec_cb(&a, [](lv_anim_t *an, int32_t v) { slideStep(an->var, v); });
    lv_anim_set_completed_cb(&a, slideEnd);
    lv_anim_start(&a);
    logState("swipe");
}

// Swipe: dir +1 = the finger moved left (next page), -1 = right (previous page, or back)
static void touchSwipe(int dir) {
    if (locked || controlsUp || timerAlert) return;
    switch (mode) {
        case MODE_NONE:
        case MODE_HIGHLIGHT: {
            // Pages in the strip's order; a swipe stops at the ends instead of wrapping around
            int slot = 0;
            for (int i = 0; i < PAGE_COUNT; i++) if (pageInSlot(i) == page) slot = i;
            int next = slot + dir;
            if (next < 0 || next >= PAGE_COUNT) return;
            touchFirst = -1;
            slideToPage((Page)pageInSlot(next), dir);
            break;
        }
        case MODE_FORECAST:   // two views: either way switches, like turning Knob 4
            forecastDays = !forecastDays;
            rebuild();
            break;
        default:
            if (dir < 0) mainHold();   // swiping right goes back
            break;
    }
}

static bool touchHit(const TouchTarget &t, int x, int y) {
    const int slop = 4;   // a little extra round each target: fingers are wide
    if (t.obj) {
        lv_area_t a;
        lv_obj_get_coords(t.obj, &a);
        return x >= a.x1 - slop && x <= a.x2 + slop && y >= a.y1 - slop && y <= a.y2 + slop;
    }
    return x >= t.x - slop && x < t.x + t.w + slop && y >= t.y - slop && y < t.y + t.h + slop;
}

static void deckMedia(int which) {
    static const char *CMD[3] = {"prev", "play", "next"};
    if (which < 0 || which > 2) return;
    if (pcConnected()) pcPrintf("!media %s\n", CMD[which]);
    else hidMediaKey(which);
    if (which == 1 && music.known) {   // show the change at once; the PC's next line confirms it
        music.pos = musicPosNow();
        music.at = millis();
        music.playing = !music.playing;
        if (music.playing) musicPlayedMs = millis();
        musicDirty = true;
    }
    Serial.printf("ui: music %s\n", CMD[which]);
}

static void touchTap(int x, int y) {
    if (controlsUp) return;
    if (toastLayer) {   // a tap on a notification (or any card along the top) closes it
        lv_area_t a;
        lv_obj_get_coords(toastLayer, &a);
        if (x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) {
            if (schedPending >= 0 && toastLayer == schedCard) {
                Serial.printf("ui: scheduled key %s cancelled\n", sched[schedPending].name);
                schedPending = -1;
            }
            if (remindCard) remindAct(x >= a.x2 - 104 ? 0 : 2);   // Done, or just close it
            else closeToast();
            return;
        }
    }
    if (remindBig) {   // only its buttons answer it
        for (int i = 0; i < 3; i++) {
            lv_area_t a;
            lv_obj_get_coords(remindBtn[i], &a);
            if (x < a.x1 - 3 || x > a.x2 + 4 || y < a.y1 - 8 || y > a.y2 + 12) continue;
            if (millis() - remindShownMs > 500) remindAct(i);
            return;
        }
        return;
    }
    if (timerAlert && alertBtn) {   // focus or break is over: only the button starts the next one, a tap elsewhere closes it
        if (millis() - alertShownMs < ALERT_GUARD_MS) return;
        lv_area_t a;
        lv_obj_get_coords(alertBtn, &a);
        if (x >= a.x1 - 4 && x <= a.x2 + 4 && y >= a.y1 - 6 && y <= a.y2 + 6) mainPress();
        else mainHold();
        return;
    }
    const TouchTarget *hit = nullptr;
    for (int i = touchTargetCount - 1; i >= 0 && !hit; i--)   // later targets are drawn on top
        if (touchHit(touchTargets[i], x, y)) hit = &touchTargets[i];
    if (locked || timerAlert) {   // a tap anywhere is a Knob 4 press: wakes, unlocks, answers the alert
        if (locked && !timerAlert && hit && hit->kind == TT_MEDIA) deckMedia(hit->idx);   // the song line's buttons
        else mainPress();
        return;
    }
    if (!hit) return;
    TouchTarget t = *hit;   // the rebuild below clears the list
    Serial.printf("touch: tap %d,%d kind %d item %d\n", x, y, t.kind, t.idx);
    switch (t.kind) {
        case TT_SEL:
            pendingLockAt = 0;
            mode = MODE_HIGHLIGHT;
            sel = t.idx;
            mainPress();
            break;
        case TT_LIST:
            listSel = t.idx;
            mainPress();
            break;
        case TT_SOUND:
            if (mode == MODE_HIGHLIGHT) sel = max(0, stopIndex(ST_SOUND, t.idx));
            toggleSound(t.idx);
            rebuild();
            break;
        case TT_PRESS:
            mainPress();
            break;
        case TT_BACK:
            mainHold();
            break;
        case TT_MEDIA:
            deckMedia(t.idx);
            break;
        case TT_SONG:
            pendingLockAt = 0;
            page = PAGE_SOUNDS;
            mode = MODE_NONE;
            rebuild();
            break;
        case TT_NOTES:
            pendingLockAt = 0;
            mode = MODE_NOTES;
            noteSel = 0;
            rebuild();
            break;
        case TT_NOTE:
            noteSel = t.idx;
            mode = MODE_NOTE;
            noteOpenAt = millis();
            rebuild();
            break;
        case TT_NOTES_CLEAR:
            noteClearPress();
            rebuild();
            break;
        case TT_NOTE_DEL:
            if (millis() - noteOpenAt < 700) break;
            noteClearOne();
            rebuild();
            break;
        case TT_FORECAST:
            if (page == PAGE_HOME && mode == MODE_NONE) {
                pendingLockAt = 0;
                mode = MODE_FORECAST;
                forecastDays = false;
                rebuild();
            }
            break;
    }
}

// Lists that a finger drags: an open list, and the Settings rows
static bool touchCanDrag() {
    if (locked || controlsUp || timerAlert) return false;
    return mode == MODE_LIST || (page == PAGE_SETTINGS && (mode == MODE_NONE || mode == MODE_HIGHLIGHT));
}
static int touchDragFirst() { return mode == MODE_LIST ? listFirst() : settingsFirst(); }
static int touchDragMax() { return mode == MODE_LIST ? max(0, listCount() - listRows()) : SET_COUNT - VISIBLE_ROWS; }

// Polled from appUpdate. The XPT2046 has no interrupt line wired, so it's read every 20 ms.
static void touchLoop() {
    if (!touchActive()) return;
    static uint32_t lastPoll = 0;
    uint32_t now = millis();
    if (now - lastPoll < 20) return;
    lastPoll = now;
    static bool down = false, dragging = false;
    static int16_t x0, y0, lx, ly;
    static uint32_t t0;
    static int upCount = 0, dragBase = 0;
    const int ROW = mode == MODE_LIST ? listPitch() : 46, TAP_MOVE = 14, SWIPE_MIN = 50;
    int16_t x, y;
    if (touchReadPoint(x, y)) {
        upCount = 0;
        lastInput = now;
        if (!down) {
            down = true;
            dragging = false;
            x0 = lx = x;
            y0 = ly = y;
            t0 = now;
            return;
        }
        lx = x;
        ly = y;
        int dx = x - x0, dy = y - y0;
        if (!dragging && abs(dy) > 16 && abs(dy) > abs(dx) && touchCanDrag()) {
            dragging = true;
            dragBase = touchDragFirst();
        }
        if (dragging) {
            // The rows follow the finger, one row per row height moved
            int steps = (-dy + (dy < 0 ? ROW / 2 : -ROW / 2)) / ROW;
            int f = constrain(dragBase + steps, 0, touchDragMax());
            if (f != touchDragFirst()) {
                touchFirst = f;
                rebuild();
            }
        }
        return;
    }
    if (!down) return;
    if (++upCount < 2) return;   // one empty reading can be a flicker of the panel, not a lift
    down = false;
    if (dragging || slideOld) return;
    int dx = lx - x0, dy = ly - y0;
    if (abs(dx) >= SWIPE_MIN && abs(dx) > 2 * abs(dy) && now - t0 < 900) {
        touchSwipe(dx < 0 ? 1 : -1);
    } else if (abs(dx) < TAP_MOVE && abs(dy) < TAP_MOVE && now - t0 < 800) {
        touchPress = true;
        touchTap(x0, y0);
        touchPress = false;
    }
}

static void handleEvent(const InputEvent &e) {
    crumb(CR_EVENT);
    lastInput = millis();
    // While asleep, using a key or Knobs 1-3 makes the robot stir (the action still goes out)
    bool stirs = e.type == INPUT_KEY_DOWN || ((e.type == INPUT_KNOB_TURN || e.type == INPUT_KNOB_PRESS) && e.index != KNOB_MAIN);
    if (stirs && locked && sleepShown) robotPoke(lockRobot);
    switch (e.type) {
        case INPUT_KEY_DOWN:
            Serial.printf("input: key %d down\n", e.index + 1);
            // Keys are always shortcuts, on every page and on the clock. Sounds are played with
            // Knob 4 on the Sounds page until the PC app can play them for real.
            hidKey(e.index);
            break;
        case INPUT_KEY_UP:
            Serial.printf("input: key %d up\n", e.index + 1);
            break;
        case INPUT_KNOB_TURN:
            Serial.printf("input: knob %d turn %+d\n", e.index + 1, e.delta);
            if (e.index == KNOB_MAIN) {
                // Knob 4 moves one step every few clicks, so it doesn't overshoot in lists.
                // Reversing or pausing starts the count again.
                static int clicks = 0;
                static uint32_t lastClick = 0;
                uint32_t t = millis();
                if (t - lastClick > KNOB4_CLICK_RESET_MS || (clicks > 0) != (e.delta > 0)) clicks = 0;
                lastClick = t;
                clicks += e.delta;
                if (abs(clicks) >= KNOB4_CLICKS_PER_STEP) {
                    mainTurn((clicks > 0 ? 1 : -1) * KNOB4_DIRECTION);
                    clicks = 0;
                }
            } else {
                KnobTurnFn fn = knobTurnFn(e.index);
                if (fn == KT_PC) pcPrintf("!knob %d %d\n", e.index, e.delta);   // the PC answers with the level
                else hidKnobAction(fn, e.delta);
                if (!locked && !controlsUp && !timerAlert) showKnobReadout(e.index, e.delta);
            }
            break;
        case INPUT_KNOB_DOWN:
            Serial.printf("input: knob %d down\n", e.index + 1);
            break;
        case INPUT_KNOB_UP:
            Serial.printf("input: knob %d up\n", e.index + 1);
            if (e.index == KNOB_MAIN && controlsUp) {
                hideControls();
                logState("release");
            }
            break;
        case INPUT_KNOB_PRESS:
            Serial.printf("input: knob %d press\n", e.index + 1);
            if (e.index == KNOB_MAIN) mainPress();
            else if (knobPressFn(e.index) == KPF_PC) pcPrintf("!knobpress %d\n", e.index);
            else hidKnobPressAction(knobPressFn(e.index));
            break;
        case INPUT_KNOB_HOLD:
            Serial.printf("input: knob %d hold\n", e.index + 1);
            if (e.index == KNOB_MAIN) mainHold();
            break;
    }
}

static void logNet(const char *why) {
    WeatherData w = weatherGet();
    char hm[8];
    bool pm;
    struct tm t;
    clockText(hm, sizeof(hm), pm, t);
    Serial.printf("net: %s -> wifi=%s ssid=%s ip=%s portal=%d region=%s/%s tz=%s time=%04d-%02d-%02d %s %s weather=%s %.1f code=%d\n",
                  why, wifiConnected() ? "up" : "down", wifiSsid().c_str(), WiFi.localIP().toString().c_str(), wifiPortalState(),
                  regionCountry(regionCountryIdx).name, city().name, city().tz, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, hm,
                  pm ? "PM" : "AM", w.valid ? "ok" : "none", w.temp, w.code);
}

// ---- The PC companion app (companion/PROTOCOL.md) ----

static const char *buildId() {
    static char id[24] = "";
    if (!id[0]) {   // "Nov  7 2026" + "10:30:00" -> "2026-11-07.1030"
        static const char *M = "JanFebMarAprMayJunJulAugSepOctNovDec";
        char mon[4] = {};
        int d = 0, y = 0, h = 0, mi = 0;
        sscanf(__DATE__, "%3s %d %d", mon, &d, &y);
        sscanf(__TIME__, "%d:%d", &h, &mi);
        snprintf(id, sizeof(id), "%04d-%02d-%02d.%02d%02d", y, (int)((strstr(M, mon) - M) / 3 + 1), d, h, mi);
    }
    return id;
}

static float pcValue(const char *v) { return (v[0] == '-' && v[1] == 0) ? -1 : atof(v); }

static void sendLoad();

// "!lay <page> <blocks>" for one page, or the Settings rows' order
static void sendLayout(int p) {
    char b[300];
    if (p < LAY_PAGES) layoutText(p, b, sizeof(b));
    else setOrderText(b, sizeof(b));
    pcPrintf("!lay %s %s\n", p < LAY_PAGES ? layoutPageName(p) : "settings", b);
}

// A wallpaper on its way from the PC app
static const int WP_CHUNKS = (GLASS_PIC_BYTES + 674) / 675;
static uint8_t *wpIn = nullptr, wpGot[(WP_CHUNKS + 7) / 8];
static int wpSlot = -1;
static char wpId[12], wpName[48];

static void handlePcLine(char *line) {
    pcLastMs = millis();
    char *text = strchr(line, '|');   // free text (names) after the bar
    if (text) {
        *text++ = 0;
        while (*text == ' ') text++;
    }
    char *save = nullptr;
    char *cmd = strtok_r(line, " ", &save);
    if (!cmd) return;
    if (!strcmp(cmd, "note")) {   // "note kind=app|dl | app | title | body": a notification card
        char *kv = strtok_r(nullptr, " ", &save);
        const char *kind = (kv && !strncmp(kv, "kind=", 5)) ? kv + 5 : "app";
        char *f[3] = {nullptr, nullptr, nullptr};
        char *rest = text;
        for (int i = 0; i < 3 && rest; i++) {
            char *bar = strchr(rest, '|');
            if (bar) *bar = 0;
            while (*rest == ' ') rest++;
            for (char *e = rest + strlen(rest); e > rest && e[-1] == ' '; ) *--e = 0;
            f[i] = rest;
            rest = bar ? bar + 1 : nullptr;
        }
        if (!controlsUp) showNote(kind, f[0] ? f[0] : "", f[1] ? f[1] : "", f[2] ? f[2] : "");
    } else if (!strcmp(cmd, "front")) {   // "front | <app>": the app in front changed
        if (text && *text) showAppSwitch(text);
    } else if (!strcmp(cmd, "sk") || !strcmp(cmd, "sktry")) {   // "sk <i> on= h= m= days= cd= kind= mods= code= key= | name | text"
        char *is = strtok_r(nullptr, " ", &save);
        int i = is ? atoi(is) : -1;
        SchedKey e = {};
        e.on = 1;
        e.days = 127;
        e.key = -1;
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            char *eq = strchr(kv, '=');
            if (!eq) continue;
            *eq = 0;
            int v = atoi(eq + 1);
            if (!strcmp(kv, "on")) e.on = v ? 1 : 0;
            else if (!strcmp(kv, "h")) e.h = constrain(v, 0, 23);
            else if (!strcmp(kv, "m")) e.m = constrain(v, 0, 59);
            else if (!strcmp(kv, "days")) e.days = v & 127;
            else if (!strcmp(kv, "cd")) e.cd = v ? 1 : 0;
            else if (!strcmp(kv, "kind")) e.kind = v < KK_KIND_COUNT ? v : KK_NONE;
            else if (!strcmp(kv, "mods")) e.mods = v & 15;
            else if (!strcmp(kv, "code")) e.code = (uint16_t)v;
            else if (!strcmp(kv, "key")) e.key = (v >= 0 && v < KEY_COUNT) ? v : -1;
        }
        if (text) {
            char *bar = strchr(text, '|');
            if (bar) *bar = 0;
            char *end = text + strlen(text);
            while (end > text && end[-1] == ' ') *--end = 0;
            strlcpy(e.name, text, sizeof(e.name));
            if (bar) strlcpy(e.text, bar[1] == ' ' ? bar + 2 : bar + 1, sizeof(e.text));
        }
        if (!strcmp(cmd, "sktry")) {
            schedTry = e;
            schedRun(-1);
        } else if (i >= 0 && i < SCHED_MAX) {
            schedIn[i] = e;
        }
    } else if (!strcmp(cmd, "ske")) {   // "ske <n>": the list is complete; keep it
        char *t = strtok_r(nullptr, " ", &save);
        int n = constrain(t ? atoi(t) : 0, 0, SCHED_MAX);
        for (int i = 0; i < n; i++) sched[i] = schedIn[i];
        schedCount = n;
        schedPending = -1;
        schedSave();
        Serial.printf("ui: %d scheduled keys\n", n);
        if (page == PAGE_SETTINGS && !locked && !controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "skget")) {
        schedSendList();
    } else if (!strcmp(cmd, "rm") || !strcmp(cmd, "rmtry")) {   // "rm <i> on= ic= daily= days= every= from= to= | name | note"
        char *is = strtok_r(nullptr, " ", &save);
        remindLine(is ? atoi(is) : -1, save, text, !strcmp(cmd, "rmtry"));
    } else if (!strcmp(cmd, "rme")) {   // "rme <n>": the list is complete; keep it
        char *t = strtok_r(nullptr, " ", &save);
        remindTake(t ? atoi(t) : 0);
    } else if (!strcmp(cmd, "rmget")) {
        remindSendList();
    } else if (!strcmp(cmd, "rmpause")) {   // "rmpause 1": quiet until tomorrow
        char *t = strtok_r(nullptr, " ", &save);
        if (remindPaused() != (t && *t == '1')) remindToggle(0);
        if (page == PAGE_SETTINGS && !locked && !controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "notecount")) {   // notifications held while a game is in front
        char *t = strtok_r(nullptr, " ", &save);
        int n = t ? atoi(t) : 0;
        if (n != heldNotes) {
            heldNotes = n;
            if (!locked && !controlsUp && !timerAlert) rebuild();
        }
    } else if (!strcmp(cmd, "nopt")) {   // "nopt on=1 cal=10 night=0": notification options, kept in flash
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "on=", 3)) notifyOn = atoi(kv + 3) == 1;
            else if (!strncmp(kv, "cal=", 4)) calRemindMin = constrain(atoi(kv + 4), 0, 120);
            else if (!strncmp(kv, "night=", 6)) notifyNight = atoi(kv + 6) == 1;
        }
        Preferences p;
        p.begin("ui", false);
        p.putBool("nOn", notifyOn);
        p.putInt("nCal", calRemindMin);
        p.putBool("nNight", notifyNight);
        p.end();
    } else if (!strcmp(cmd, "remote")) {   // the relay details and key: only ever accepted over the cable
        if (!lineFromRemote) {
            remoteConfigure(save ? save : "");
            if (page == PAGE_SETTINGS && !locked) rebuild();
        }
    } else if (!strcmp(cmd, "ping")) {   // the PC app measures the round trip through the relay
        char *t = strtok_r(nullptr, " ", &save);
        pcPrintf("!pong %s\n", t ? t : "0");
    } else if (!strcmp(cmd, "rtt")) {
        char *t = strtok_r(nullptr, " ", &save);
        if (t) remoteSetRtt(atoi(t));
    } else if (!strcmp(cmd, "load")) {   // the PC app's window asks how the deck is doing
        sendLoad();
    } else if (!strcmp(cmd, "hi")) {
        pcPrintf("!deck 1 fw=%s batt=%d\n", buildId(), batteryVolts < 2.5f ? -1 : batteryPercent());
    } else if (!strcmp(cmd, "s")) {
        float hc[10], hg[10], hf[10];
        int nc = 0, ng = 0, nf = 0;
        bool wasGame = gameActive();
        bool wasMic = micKnown && micMuted;
        micKnown = false;   // a line without 'mic=': no microphone
        stats.gameFps = stats.gameFt = stats.gameLow = stats.gameAvg = stats.gameHz = -1;   // a line without them: no game
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            char *eq = strchr(kv, '=');
            if (!eq) continue;
            *eq = 0;
            const char *k = kv;
            if (!strcmp(k, "hc") || !strcmp(k, "hg") || !strcmp(k, "hf")) {   // "12,15,9": the graph's samples, oldest first
                float *dst = k[1] == 'c' ? hc : k[1] == 'g' ? hg : hf;
                int &n = k[1] == 'c' ? nc : k[1] == 'g' ? ng : nf;
                for (char *p = eq + 1; *p && n < 10; ) {
                    char *comma = strchr(p, ',');
                    if (comma) *comma = 0;
                    dst[n++] = pcValue(p);
                    if (!comma) break;
                    p = comma + 1;
                }
                continue;
            }
            float v = pcValue(eq + 1);
            if (!strcmp(k, "cpu")) stats.cpu = v;
            else if (!strcmp(k, "cput")) stats.cpuTemp = v;
            else if (!strcmp(k, "cpumhz")) stats.cpuMhz = v;
            else if (!strcmp(k, "gpu")) stats.gpu = v;
            else if (!strcmp(k, "gput")) stats.gpuTemp = v;
            else if (!strcmp(k, "gpumhz")) stats.gpuMhz = v;
            else if (!strcmp(k, "gpuw")) stats.gpuW = v;
            else if (!strcmp(k, "cpuw")) stats.cpuW = v;
            else if (!strcmp(k, "mic")) { micKnown = true; micMuted = v > 0.5f; }
            else if (!strcmp(k, "fps")) stats.gameFps = v;
            else if (!strcmp(k, "ft")) stats.gameFt = v;
            else if (!strcmp(k, "low")) stats.gameLow = v;
            else if (!strcmp(k, "avg")) stats.gameAvg = v;
            else if (!strcmp(k, "hz")) stats.gameHz = v;
            else if (!strcmp(k, "ram")) stats.ram = v;
            else if (!strcmp(k, "ramu")) stats.ramUsed = v;
            else if (!strcmp(k, "ramt")) stats.ramTotal = v;
            else if (!strcmp(k, "down")) stats.down = v;
            else if (!strcmp(k, "up")) stats.up = v;
            else if (!strcmp(k, "vramu")) stats.vramUsed = v;
            else if (!strcmp(k, "vramt")) stats.vramTotal = v;
        }
        strlcpy(stats.gameName, stats.gameFps >= 0 && text ? text : "", sizeof(stats.gameName));
        if (stats.gameFps >= 0 && !wasGame) memset(fpsHistory, 0, sizeof(fpsHistory));   // a new game: a fresh graph
        for (int i = 0; i < nf; i++) {
            memmove(fpsHistory, fpsHistory + 1, (HISTORY - 1) * sizeof(fpsHistory[0]));
            fpsHistory[HISTORY - 1] = hf[i] >= 0 ? (uint16_t)LV_MIN(hf[i] + 0.5f, 9999.0f) : 0;
            if (wFpsChart && wFpsSeries) lv_chart_set_next_value(wFpsChart, wFpsSeries, fpsHistory[HISTORY - 1]);
        }
        // A game starting or stopping: the frame-rate card and its detail view change
        if (gameActive() != wasGame && !locked && !controlsUp && (shows(BK_FPS) || (mode == MODE_FOCUS && focusItem == MON_FPS))) rebuild();
        if ((micKnown && micMuted) != wasMic && !controlsUp && !timerAlert) rebuild();   // the Mic off light
        if (nc > 0) {   // each second's sample becomes one point, so none is missed or doubled
            for (int i = 0; i < nc; i++) pushHistory(hc[i], i < ng ? hg[i] : stats.gpu);
            pcHistoryAt = millis();
            if (!pcHistoryAt) pcHistoryAt = 1;
        }
    } else if (!strcmp(cmd, "m")) {
        // "m state=play pos=102 dur=238 cover=<id> | app | title | artist | album"
        bool wasKnown = music.known, wasPlaying = music.playing;
        char oldTitle[64], oldCover[12];
        strlcpy(oldTitle, music.title, sizeof(oldTitle));
        strlcpy(oldCover, music.coverId, sizeof(oldCover));
        bool none = false;
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            char *eq = strchr(kv, '=');
            if (!eq) continue;
            *eq = 0;
            const char *v = eq + 1;
            if (!strcmp(kv, "state")) {
                none = !strcmp(v, "none");
                music.playing = !strcmp(v, "play");
                if (music.playing) musicPlayedMs = millis();
            } else if (!strcmp(kv, "pos")) music.pos = atoi(v);
            else if (!strcmp(kv, "dur")) music.dur = atoi(v);
            else if (!strcmp(kv, "cover")) strlcpy(music.coverId, v, sizeof(music.coverId));
        }
        music.known = !none;
        music.at = millis();
        if (!none && text) {
            char *fields[4] = {};
            char *rest = text;
            for (int i = 0; i < 4 && rest; i++) {
                char *bar = strchr(rest, '|');
                if (bar) *bar = 0;
                char *f = rest;
                while (*f == ' ') f++;
                for (char *e = f + strlen(f); e > f && e[-1] == ' '; ) *--e = 0;
                fields[i] = f;
                rest = bar ? bar + 1 : nullptr;
            }
            strlcpy(music.app, fields[0] ? fields[0] : "", sizeof(music.app));
            strlcpy(music.title, fields[1] ? fields[1] : "", sizeof(music.title));
            strlcpy(music.artist, fields[2] ? fields[2] : "", sizeof(music.artist));
            strlcpy(music.album, fields[3] ? fields[3] : "", sizeof(music.album));
        }
        if (music.known != wasKnown || music.playing != wasPlaying || strcmp(oldTitle, music.title) || strcmp(oldCover, music.coverId)) {
            musicDirty = true;
        }
        // A cover we don't have: from the cache if seen before, else ask for it, now and then
        if (music.known && strcmp(music.coverId, "0") && strcmp(music.coverId, coverShown) && coverCacheShow(music.coverId)) {
            Serial.printf("pc: cover %s from the cache\n", coverShown);
        } else if (music.known && strcmp(music.coverId, "0") && strcmp(music.coverId, coverShown) && strcmp(music.coverId, coverInId) &&
            millis() - coverAskedAt > 5000) {
            coverAskedAt = millis();
            pcPrintf("!coverneed %s\n", music.coverId);
        }
    } else if (!strcmp(cmd, "cv")) {
        // "cv id=<id> w=120 h=120 n=<chunks>": a cover follows in n 'cd' lines
        int w = 0, h = 0, n = 0;
        char id[12] = "";
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "id=", 3)) strlcpy(id, kv + 3, sizeof(id));
            else if (!strncmp(kv, "w=", 2)) w = atoi(kv + 2);
            else if (!strncmp(kv, "h=", 2)) h = atoi(kv + 2);
            else if (!strncmp(kv, "n=", 2)) n = atoi(kv + 2);
        }
        if (!coverPixels) coverPixels = (uint8_t *)heap_caps_malloc(COVER_PX * COVER_PX * 2, MALLOC_CAP_SPIRAM);
        if (!coverIncoming) coverIncoming = (uint8_t *)heap_caps_malloc(COVER_PX * COVER_PX * 2, MALLOC_CAP_SPIRAM);
        if (w == COVER_PX && h == COVER_PX && n > 0 && n <= 64 && coverIncoming) {
            strlcpy(coverInId, id, sizeof(coverInId));
            coverInChunks = n;
            coverInGot = 0;
        } else {
            coverInId[0] = 0;
        }
    } else if (!strcmp(cmd, "cd")) {
        // "cd <i> <base64>": chunk i, 900 base64 characters = 675 bytes each (the last is shorter)
        char *idx = strtok_r(nullptr, " ", &save), *b64 = strtok_r(nullptr, " ", &save);
        if (!coverInId[0] || !idx || !b64) return;
        int i = atoi(idx);
        if (i < 0 || i >= coverInChunks) return;
        size_t off = (size_t)i * 675, cap = COVER_PX * COVER_PX * 2, outLen = 0;
        if (off >= cap) return;
        if (mbedtls_base64_decode(coverIncoming + off, cap - off, &outLen, (const unsigned char *)b64, strlen(b64)) == 0) {
            coverInGot |= 1ULL << i;
        }
    } else if (!strcmp(cmd, "ce")) {
        // "ce id=<id>": the cover is complete if every chunk arrived; otherwise ask again
        char *kv = strtok_r(nullptr, " ", &save);
        const char *id = (kv && !strncmp(kv, "id=", 3)) ? kv + 3 : "";
        uint64_t all = coverInChunks >= 64 ? ~0ULL : ((1ULL << coverInChunks) - 1);
        if (coverInId[0] && !strcmp(id, coverInId) && coverInGot == all && coverPixels) {
            uint8_t *t = coverPixels;
            coverPixels = coverIncoming;
            coverIncoming = t;
            strlcpy(coverShown, coverInId, sizeof(coverShown));
            coverDescribe();
            coverCachePut(coverShown, coverPixels);
            musicDirty = true;
            Serial.printf("pc: cover %s\n", coverShown);
        } else if (id[0]) {
            pcPrintf("!coverneed %s\n", id);
            coverAskedAt = millis();
        }
        coverInId[0] = 0;
    } else if (!strcmp(cmd, "spv")) {
        // "spv i=<sound> id=<id> n=<chunks>": a sound's picture follows in n 'spd' lines
        int i = -1, n = 0;
        char id[12] = "";
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "i=", 2)) i = atoi(kv + 2);
            else if (!strncmp(kv, "id=", 3)) strlcpy(id, kv + 3, sizeof(id));
            else if (!strncmp(kv, "n=", 2)) n = atoi(kv + 2);
        }
        if (!spIn) spIn = (uint8_t *)heap_caps_malloc(SPIC_BYTES, MALLOC_CAP_SPIRAM);
        if (spIn && i >= 0 && i < 12 && id[0] && n > 0 && n <= 64) {
            spInSlot = i;
            strlcpy(spInId, id, sizeof(spInId));
            spInChunks = n;
            spInGot = 0;
        } else {
            spInSlot = -1;
        }
    } else if (!strcmp(cmd, "spd")) {
        // "spd <i> <base64>": chunk i, 900 base64 characters = 675 bytes (the last is shorter)
        char *idx = strtok_r(nullptr, " ", &save), *b64 = strtok_r(nullptr, " ", &save);
        if (spInSlot < 0 || !idx || !b64) return;
        int i = atoi(idx);
        if (i < 0 || i >= spInChunks) return;
        size_t off = (size_t)i * SPIC_CHUNK, outLen = 0;
        if (off >= (size_t)SPIC_BYTES) return;
        if (mbedtls_base64_decode(spIn + off, SPIC_BYTES - off, &outLen, (const unsigned char *)b64, strlen(b64)) == 0) spInGot |= 1ULL << i;
    } else if (!strcmp(cmd, "spe")) {
        // "spe i=<sound> id=<id>": complete if every chunk arrived; saved, then shown
        int i = -1;
        char id[12] = "";
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "i=", 2)) i = atoi(kv + 2);
            else if (!strncmp(kv, "id=", 3)) strlcpy(id, kv + 3, sizeof(id));
        }
        uint64_t all = spInChunks >= 64 ? ~0ULL : ((1ULL << spInChunks) - 1);
        if (spInSlot >= 0 && i == spInSlot && !strcmp(id, spInId) && spInGot == all) {
            bool ok = sndPicSave(i, id, spIn);
            Serial.printf("sounds: picture for %d (%s) %s\n", i + 1, id, ok ? "saved" : "shown, NOT saved");
            spAskedAt = 0;   // the next missing one, if any
            if (shows(BK_SOUNDS) && !controlsUp && !timerAlert) rebuild();
        } else {
            Serial.printf("sounds: picture for %d broke on the way; asking again\n", i + 1);
        }
        spInSlot = -1;
    } else if (!strcmp(cmd, "mopt")) {
        // "mopt sounds=1 lock=1": where the music shows
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "sounds=", 7)) musicOnSoundsOn = kv[7] == '1';
            else if (!strncmp(kv, "lock=", 5)) musicOnLockOn = kv[5] == '1';
        }
        musicDirty = true;
    } else if (!strcmp(cmd, "keysget") || !strcmp(cmd, "keyreset")) {
        // the saved keys, for the PC app's key editor: "!key <i> kind= mods= code= icon=<name> | label | text"
        // "keyreset": first back to the original layout (the PC app's Deck keys page)
        if (!strcmp(cmd, "keyreset")) {
            hidResetKeys();
            Serial.println("keys: reset to the original layout (from the PC app)");
            if (!locked && !controlsUp && !timerAlert) rebuild();
        }
        for (int i = 0; i < KEY_COUNT; i++) {
            const KeyCfg &k = hidKeyConfig(i);
            pcPrintf("!key %d kind=%u mods=%u code=%u icon=%s | %s | %s\n", i, k.kind, k.mods, k.code, hidIconName(k.icon), k.label, k.text);
        }
    } else if (!strcmp(cmd, "notesget")) {
        sendNotesInfo();
    } else if (!strcmp(cmd, "notesclear")) {   // the PC app's Clear all
        notesClear();
        if (!locked && !controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "wpget")) {   // the PC app's Wallpapers page
        sendWalls();
    } else if (!strcmp(cmd, "wpuse") || !strcmp(cmd, "wpglass")) {   // "wpuse <id>"; "wpglass": switch to the Frosted glass theme
        char *id = strtok_r(nullptr, " ", &save);
        if (cmd[2] == 'g') themeSelect(themeCount() - 1);
        else if (id) strlcpy(wallChoice, glassId(glassFind(id)), sizeof(wallChoice));
        savePrefs();
        sendWallInfo();
        if (!controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "wpop") || !strcmp(cmd, "wpfog")) {   // "wpop <0-100>": how solid the glass cards are; "wpfog": how blurred
        char *v = strtok_r(nullptr, " ", &save);
        if (v) (cmd[2] == 'f' ? cardFog : cardOpacity) = constrain((atoi(v) + 5) / 10 * 10, 0, 100);
        savePrefs();
        sendWallInfo();
        if (!controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "wpdel")) {
        char *ss = strtok_r(nullptr, " ", &save);
        if (ss && !glassSaving()) {
            glassOwnDelete(atoi(ss));
            strlcpy(wallChoice, glassId(glassFind(wallChoice)), sizeof(wallChoice));   // back to the first when it was in use
            if (listKind == LIST_WALL) listSel = min(listSel, glassCount() - 1);
            savePrefs();
            if (!controlsUp && !timerAlert) rebuild();
        }
        sendWalls();
    } else if (!strcmp(cmd, "wpv")) {
        // "wpv slot=<0-5> id=<id> n=<chunks> | <name>": a picture follows in n 'wpd' lines
        wpSlot = -1;
        int slot = -1, n = 0;
        wpId[0] = 0;
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "slot=", 5)) slot = atoi(kv + 5);
            else if (!strncmp(kv, "id=", 3)) strlcpy(wpId, kv + 3, sizeof(wpId));
            else if (!strncmp(kv, "n=", 2)) n = atoi(kv + 2);
        }
        if (glassSaving()) return;   // its picture is still being written; the PC gives up and says so
        if (!wpIn) wpIn = (uint8_t *)heap_caps_malloc(GLASS_PIC_BYTES, MALLOC_CAP_SPIRAM);
        if (!wpIn || slot < 0 || slot >= GLASS_OWN_MAX || !wpId[0] || n != WP_CHUNKS) return;
        strlcpy(wpName, text ? text : "", sizeof(wpName));
        for (char *e = wpName + strlen(wpName); e > wpName && e[-1] == ' '; ) *--e = 0;
        memset(wpGot, 0, sizeof(wpGot));
        wpSlot = slot;
    } else if (!strcmp(cmd, "wpd")) {   // "wpd <i> <base64>": 675 bytes each, as for covers
        char *idx = strtok_r(nullptr, " ", &save), *b64 = strtok_r(nullptr, " ", &save);
        int i = idx ? atoi(idx) : -1;
        if (wpSlot < 0 || !b64 || i < 0 || i >= WP_CHUNKS) return;
        size_t off = (size_t)i * 675, outLen = 0;
        if (mbedtls_base64_decode(wpIn + off, GLASS_PIC_BYTES - off, &outLen, (const unsigned char *)b64, strlen(b64)) == 0) wpGot[i / 8] |= 1 << (i % 8);
    } else if (!strcmp(cmd, "wpe")) {
        // "wpe id=<id>": when chunks are missing, "!wpmiss <id> <i,i,...>" (the first ones) and the PC sends those
        // again; else it's saved over the next second or so, then "!wpok <slot> <1|0>"
        char *kv = strtok_r(nullptr, " ", &save);
        if (wpSlot < 0 || !kv || strcmp(kv + 3, wpId)) {
            pcPrintf("!wpok %d 0\n", wpSlot);
            return;
        }
        char miss[400] = "";
        size_t at = 0;
        for (int i = 0; i < WP_CHUNKS && at < sizeof(miss) - 8; i++)
            if (!(wpGot[i / 8] & (1 << (i % 8)))) at += snprintf(miss + at, sizeof(miss) - at, "%s%d", at ? "," : "", i);
        if (at) {
            pcPrintf("!wpmiss %s %s\n", wpId, miss);
            return;
        }
        int slot = wpSlot;
        wpSlot = -1;
        auto done = [](int s, bool ok) {
            heap_caps_free(wpIn);
            wpIn = nullptr;
            Serial.printf("wallpapers: %s %s\n", wpName, ok ? "saved" : "NOT saved");
            pcPrintf("!wpok %d %d\n", s, ok);
            if (ok && themeIsGlass() && !controlsUp && !timerAlert) rebuild();
        };
        if (!glassOwnSave(slot, wpId, wpName, wpIn, done)) done(slot, false);
    } else if (!strcmp(cmd, "layget")) {   // the PC app's Deck layout page asks what's where
        for (int i = 0; i <= LAY_PAGES; i++) sendLayout(i);
    } else if (!strcmp(cmd, "lay")) {
        // "lay home clock:0,0,4,2;weather:4,0,2,2" or "lay settings theme,wifi,...": kept in flash;
        // the answer is what the deck has now, or "!layerr <page>"
        char *pg = strtok_r(nullptr, " ", &save), *v = strtok_r(nullptr, " ", &save);
        if (!pg || !v) return;
        int p = layoutPageByName(pg);
        bool ok = false;
        if (p >= 0) {
            ok = layoutSet(p, v);
        } else if (!strcmp(pg, "settings")) {
            p = LAY_PAGES;
            setOrderFrom(v);
            char b[300];
            setOrderText(b, sizeof(b));
            Preferences pr;
            pr.begin("layout", false);
            ok = pr.putString("settings", b) > 0;
            pr.end();
        }
        Serial.printf("layout: %s %s\n", pg, ok ? "saved" : "NOT saved");
        if (!ok) {
            pcPrintf("!layerr %s\n", pg);
            return;
        }
        sendLayout(p);
        if (!locked && !controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "pcinfo")) {   // "pcinfo ver=2026.11.27": the PC app's version, for About
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save))
            if (!strncmp(kv, "ver=", 4)) strlcpy(pcVersion, kv + 4, sizeof(pcVersion));
    } else if (!strcmp(cmd, "iconput")) {
        // "iconput <slot> <base64 of 576 bytes> | <name>": an icon uploaded in the PC app (24x24 alpha mask)
        char *ss = strtok_r(nullptr, " ", &save), *b64 = strtok_r(nullptr, " ", &save);
        int slot = ss ? atoi(ss) : -1;
        static uint8_t px[KEY_ICON_PX];
        size_t len = 0;
        bool ok = b64 && slot >= 0 && slot < KEY_ICON_USER_MAX &&
                  mbedtls_base64_decode(px, sizeof(px), &len, (const unsigned char *)b64, strlen(b64)) == 0 && len == KEY_ICON_PX;
        char name[24] = "";
        if (text) {
            strlcpy(name, text, sizeof(name));
            for (char *e = name + strlen(name); e > name && e[-1] == ' '; ) *--e = 0;
        }
        ok = ok && hidIconPut(slot, px, name);
        pcPrintf("!iconok %d %d\n", slot, ok ? 1 : 0);
        Serial.printf("icons: slot %d %s (%s)\n", slot, ok ? "saved" : "NOT saved", name);
    } else if (!strcmp(cmd, "icondel")) {
        char *ss = strtok_r(nullptr, " ", &save);
        if (ss) hidIconDelete(atoi(ss));
    } else if (!strcmp(cmd, "iconsget")) {   // the uploaded icons' slots and names: "!icon <slot> | <name>", then "!iconsend"
        for (int s = 0; s < KEY_ICON_USER_MAX; s++) {
            const char *n = hidIconUserName(s);
            if (n) pcPrintf("!icon %d | %s\n", s, n);
        }
        pcPrintf("!iconsend\n");
    } else if (!strcmp(cmd, "keyset") || !strcmp(cmd, "keytry")) {
        // "keyset <i> kind= mods= code= icon=<name> | label | text": save one of the 14 keys (PC app's Deck keys)
        // "keytry kind= mods= code= | label | text": press that action once, to try it
        int i = -1;
        if (!strcmp(cmd, "keyset")) {
            char *is = strtok_r(nullptr, " ", &save);
            i = is ? atoi(is) : -1;
            if (i < 0 || i >= KEY_COUNT) return;
        }
        KeyCfg k = {};
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            char *eq = strchr(kv, '=');
            if (!eq) continue;
            *eq = 0;
            if (!strcmp(kv, "kind")) k.kind = atoi(eq + 1) < KK_KIND_COUNT ? atoi(eq + 1) : KK_NONE;
            else if (!strcmp(kv, "mods")) k.mods = atoi(eq + 1) & 15;
            else if (!strcmp(kv, "code")) k.code = (uint16_t)atoi(eq + 1);
            else if (!strcmp(kv, "icon")) k.icon = max(0, hidIconByName(eq + 1));
        }
        if (text) {
            char *bar = strchr(text, '|');
            if (bar) *bar = 0;
            for (char *e = text + strlen(text); e > text && e[-1] == ' '; ) *--e = 0;
            strlcpy(k.label, text, sizeof(k.label));
            if (bar) strlcpy(k.text, bar[1] == ' ' ? bar + 2 : bar + 1, sizeof(k.text));
        }
        if (i < 0) {
            hidRunConfig(k);
        } else {
            hidSetKeyConfig(i, k);
            hidSaveKeys();
            const KeyCfg &s = hidKeyConfig(i);
            pcPrintf("!key %d kind=%u mods=%u code=%u icon=%s | %s | %s\n", i, s.kind, s.mods, s.code, hidIconName(s.icon), s.label, s.text);
            Serial.printf("keys: key %d saved from the PC app (%s)\n", i + 1, s.label);
            if (!locked && !controlsUp && !timerAlert) rebuild();
        }
    } else if (!strcmp(cmd, "kp")) {
        // "kp | <name>": a key set starts ("kp |" alone: back to the usual keys); 'kk' lines follow
        char *f = text ? text : (char *)"";
        while (*f == ' ') f++;
        for (char *e = f + strlen(f); e > f && e[-1] == ' '; ) *--e = 0;
        strlcpy(keysProfileNext, f, sizeof(keysProfileNext));
        keysProfileIncoming = true;
        hidClearKeyOverrides();
    } else if (!strcmp(cmd, "kk") && keysProfileIncoming) {
        // "kk <key> kind=1 mods=1 code=116 icon=Plus | <label> | <text>"
        char *ks = strtok_r(nullptr, " ", &save);
        int key = ks ? atoi(ks) : -1;
        if (key < 0 || key >= KEY_COUNT) return;
        KeyCfg k = {};
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "kind=", 5)) k.kind = atoi(kv + 5);
            else if (!strncmp(kv, "mods=", 5)) k.mods = atoi(kv + 5) & 0x0F;
            else if (!strncmp(kv, "code=", 5)) k.code = atoi(kv + 5);
            else if (!strncmp(kv, "icon=", 5)) { int i = hidIconByName(kv + 5); k.icon = i < 0 ? 0 : i; }
        }
        if (text) {
            char *bar = strchr(text, '|');
            if (bar) *bar = 0;
            char *l = text;
            while (*l == ' ') l++;
            for (char *e = l + strlen(l); e > l && e[-1] == ' '; ) *--e = 0;
            strlcpy(k.label, l, sizeof(k.label));
            if (bar) {
                char *t = bar + 1;
                while (*t == ' ') t++;
                strlcpy(k.text, t, sizeof(k.text));
            }
        }
        hidSetKeyOverride(key, k);
    } else if (!strcmp(cmd, "ke") && keysProfileIncoming) {
        // the set is complete: show its name
        keysProfileIncoming = false;
        bool changed = strcmp(keysProfile, keysProfileNext) != 0;
        strlcpy(keysProfile, keysProfileNext, sizeof(keysProfile));
        Serial.printf("pc: keys %s\n", keysProfile[0] ? keysProfile : "(usual)");
        if (changed) {
            // "ke quiet": back to the usual keys because another app came to the front; the PC
            // app sends "Switched to <app>" next, so no "Usual keys again" card first
            char *q = strtok_r(nullptr, " ", &save);
            bool quiet = q && !strcmp(q, "quiet") && !keysProfile[0];
            if (!controlsUp && !timerAlert && !locked && !quiet) showKeysToast(keysProfile);
            if (!controlsUp && !timerAlert && !locked) rebuild();   // the status bar's name
        }
    } else if (!strcmp(cmd, "knobs")) {
        // "knobs t=pc,scroll,zoom p=pc,middle,zoomreset | PC volume | Scroll | Zoom"
        static const char *TURN[] = {"vol", "scroll", "zoom", "tracks", "pc"};
        static const char *PRESS[] = {"mute", "middle", "zoomreset", "play", "none", "pc"};
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            bool isTurn = !strncmp(kv, "t=", 2), isPress = !strncmp(kv, "p=", 2);
            if (!isTurn && !isPress) continue;
            char *ls = nullptr;
            int k = 0;
            for (char *v = strtok_r(kv + 2, ",", &ls); v && k < 3; v = strtok_r(nullptr, ",", &ls), k++) {
                if (isTurn) {
                    for (int i = 0; i < 5; i++) if (!strcmp(v, TURN[i])) pcKnobTurn[k] = (KnobTurnFn)i;
                } else {
                    for (int i = 0; i < 6; i++) if (!strcmp(v, PRESS[i])) pcKnobPress[k] = (KnobPressFn)i;
                }
            }
        }
        char *rest = text;
        for (int k = 0; k < 3; k++) {
            pcKnobLabel[k][0] = 0;
            if (!rest) continue;
            char *bar = strchr(rest, '|');
            if (bar) *bar = 0;
            char *f = rest;
            while (*f == ' ') f++;
            for (char *e = f + strlen(f); e > f && e[-1] == ' '; ) *--e = 0;
            strlcpy(pcKnobLabel[k], f, sizeof(pcKnobLabel[k]));
            rest = bar ? bar + 1 : nullptr;
        }
        pcKnobsSet = true;
        Serial.printf("pc: knobs %s / %s / %s\n", pcKnobLabel[0], pcKnobLabel[1], pcKnobLabel[2]);
    } else if (!strcmp(cmd, "lvl")) {
        // "lvl <k> <pct> mute=0|1 [n=<apps> i=<which>] | <name> [| <why>]": a PC-handled knob's level
        // after a turn or press; n/i/why when the knob is on recent apps
        char *ks = strtok_r(nullptr, " ", &save), *ps = strtok_r(nullptr, " ", &save), *ms = strtok_r(nullptr, " ", &save);
        int k = ks ? atoi(ks) : -1, n = 0, idx = 0;
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "n=", 2)) n = atoi(kv + 2);
            else if (!strncmp(kv, "i=", 2)) idx = atoi(kv + 2);
        }
        const char *why = "";
        if (text) {
            char *bar2 = strchr(text, '|');
            if (bar2) {
                *bar2 = 0;
                why = bar2 + 1;
                while (*why == ' ') why++;
            }
            for (char *e = text + strlen(text); e > text && e[-1] == ' '; ) *--e = 0;
        }
        if (k >= 0 && k < 3 && ps && !locked && !controlsUp && !timerAlert) {
            if (n > 0) showKnobRecent(k, atoi(ps), ms && !strcmp(ms, "mute=1"), text ? text : "", why, n, idx);
            else showKnobLevel(k, atoi(ps), ms && !strcmp(ms, "mute=1"), text ? text : "");
        }
    } else if (!strcmp(cmd, "snd")) {
        // "snd d=3.0,2.1,... | Airhorn | Laugh | ...": the PC's 12 sounds (length 0 = no file)
        // "p=<id>,<id>,...": each sound's picture ("0": none); the deck asks for any it doesn't have
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "d=", 2)) {
                char *ds = nullptr;
                int i = 0;
                for (char *d = strtok_r(kv + 2, ",", &ds); d && i < SOUND_COUNT; d = strtok_r(nullptr, ",", &ds)) SOUND_SECONDS[i++] = atof(d);
            } else if (!strncmp(kv, "p=", 2)) {
                char *ps = nullptr;
                int i = 0;
                for (char *d = strtok_r(kv + 2, ",", &ps); d && i < 12; d = strtok_r(nullptr, ",", &ps), i++) {
                    strlcpy(sndPicWant[i], d, sizeof(sndPicWant[i]));
                    if (!strcmp(d, "0") && sndPicId[i][0]) sndPicDrop(i);   // removed in the PC app
                }
                spAskedAt = 0;   // ask for missing ones straight away
            }
        }
        if (text) {
            char *rest = text;
            for (int i = 0; i < SOUND_COUNT && rest; i++) {
                char *bar = strchr(rest, '|');
                if (bar) *bar = 0;
                char *f = rest;
                while (*f == ' ') f++;
                for (char *e = f + strlen(f); e > f && e[-1] == ' '; ) *--e = 0;
                if (*f) strlcpy(SOUND_NAMES[i], f, sizeof(SOUND_NAMES[i]));
                rest = bar ? bar + 1 : nullptr;
            }
        }
        soundsFromPc = true;
        if (shows(BK_SOUNDS) && !controlsUp && !timerAlert) rebuild();
    } else if (!strcmp(cmd, "sndplay")) {
        // "sndplay <i> dur=<s> [err=nofile]": the PC's answer to a sound press
        char *idx = strtok_r(nullptr, " ", &save);
        int i = idx ? atoi(idx) : -1;
        bool noFile = false;
        float dur = 0;
        for (char *kv = strtok_r(nullptr, " ", &save); kv; kv = strtok_r(nullptr, " ", &save)) {
            if (!strncmp(kv, "dur=", 4)) dur = atof(kv + 4);
            else if (!strcmp(kv, "err=nofile")) noFile = true;
        }
        if (i >= 0 && i < SOUND_COUNT) {
            if (noFile) {
                char m[64];
                snprintf(m, sizeof(m), "No file on the PC for %s", SOUND_NAMES[i]);
                setSoundNote(m);
                if (playing == i) playing = -1;
            } else {
                SOUND_SECONDS[i] = dur;
            }
            if (shows(BK_SOUNDS) && !controlsUp && !timerAlert) rebuild();
        }
    } else if (!strcmp(cmd, "n") && text) {
        // "<cpu> | <gpu> | <cpu short> | <gpu short>"
        char *fields[6] = {};
        char *rest = text;
        for (int i = 0; i < 6 && rest; i++) {
            char *bar = strchr(rest, '|');
            if (bar) *bar = 0;
            char *f = rest;
            while (*f == ' ') f++;
            for (char *e = f + strlen(f); e > f && e[-1] == ' '; ) *--e = 0;
            fields[i] = f;
            rest = bar ? bar + 1 : nullptr;
        }
        if (fields[0]) strlcpy(stats.cpuName, fields[0], sizeof(stats.cpuName));
        if (fields[1]) strlcpy(stats.gpuName, fields[1], sizeof(stats.gpuName));
        if (fields[2]) strlcpy(stats.cpuShort, fields[2], sizeof(stats.cpuShort));
        if (fields[3]) strlcpy(stats.gpuShort, fields[3], sizeof(stats.gpuShort));
        if (fields[4]) strlcpy(stats.ramType, fields[4], sizeof(stats.ramType));   // "DDR5" (may be empty)
        if (fields[5]) stats.ramMts = fields[5][0] ? atof(fields[5]) : -1;         // "4800"
    }
}

// Lets the flow be tested over USB serial without touching the hardware, and reads the PC
// app's lines: a line starting with '@' is the app's; any other character is a test command.
// Test commands work only after "@test 1" (for 10 minutes after the last one). They used to work
// always, so a cut-off line from the PC app (a song title with a line break in it) was read as key
// presses: 'f' started focus, 'c' opened the touch calibration.
static uint32_t testKeysUntil = 0;
static bool testKeysOn() { return testKeysUntil && (int32_t)(testKeysUntil - millis()) > 0; }
static void testKeysSet(bool on) { testKeysUntil = on ? (millis() + 600000) | 1 : 0; }

static void pollSerial() {
    static char line[1024];
    static int len = -1;   // -1: not inside an '@' line
    while (Serial.available()) {
        char c = Serial.read();
        if (len >= 0) {
            if (c == '\n' || c == '\r') {
                line[len] = 0;
                if (len) {
                    pcUsbMs = millis();
                    if (!pcUsbMs) pcUsbMs = 1;
                    if (!strncmp(line, "test ", 5)) {
                        testKeysSet(line[5] == '1');
                        Serial.printf("test: keys %s\n", testKeysOn() ? "on" : "off");
                    } else {
                        handlePcLine(line);
                    }
                }
                len = -1;
            } else if (len < (int)sizeof(line) - 1) {
                line[len++] = c;
            }
            continue;
        }
        if (c == '@') {
            len = 0;
            continue;
        }
        if (!testKeysOn()) continue;
        testKeysSet(true);
        InputEvent e{INPUT_KNOB_TURN, KNOB_MAIN, 0};
        switch (c) {
            case 'a': e.delta = -1; inputInject(e); break;
            case 'd': e.delta = 1; inputInject(e); break;
            case 'p': e.type = INPUT_KNOB_PRESS; inputInject(e); break;
            case 'h': e.type = INPUT_KNOB_HOLD; inputInject(e); break;
            case 'r': e.type = INPUT_KNOB_UP; inputInject(e); break;
            case 'i': lastInput = millis() - 60UL * 60UL * 1000UL; break;   // pretend idle for an hour
            case 's': logState("status"); break;
            case 'w': logNet("status"); break;
            case 'o': {   // the forecast data, as the forecast screen sees it
                WeatherData w = weatherGet();
                Serial.printf("forecast: valid=%d now=%.1f feels=%.1f hi=%.0f lo=%.0f rain=%d sun=%d-%d aqi=%d fetched=%ld\n", w.valid, w.temp, w.feels,
                              w.hi, w.lo, w.rainToday, w.sunrise, w.sunset, w.aqi, (long)w.fetchedAt);
                for (int i = 0; i < FORECAST_N; i++)
                    Serial.printf("forecast: hour %d: %dh code %d %.1f rain %d | day wday %d code %d %.0f/%.0f rain %d\n", i, w.hours[i].hour, w.hours[i].code,
                                  w.hours[i].temp, w.hours[i].rain, w.days[i].wday, w.days[i].code, w.days[i].hi, w.days[i].lo, w.days[i].rain);
                break;
            }
            case 't': Serial.printf("ui: date label = \"%s\"\n", wDate ? lv_label_get_text(wDate) : "(not on Home)"); break;
            case 'c': disableLoopWDT(); touchCalibrate(); enableLoopWDT(); rebuild(); break;
            case 'R': crumbsPrint(); break;
            case 'M': appPrintLoad(); break;
            case 'H':
                memMarksPrint();
                Serial.printf("mem: bluetooth %s, %s; stack never used: weather %u, calendar %u bytes (of 12288)\n", bleEnabled() ? "on" : "off",
                              bleConnected() ? "connected" : "not connected", (unsigned)weatherStackSpare(), (unsigned)calStackSpare());
                break;
            case 'T':   // test: Bluetooth off or on (not saved), to see what its connection costs
                bleSetEnabled(!bleEnabled());
                memMark(bleEnabled() ? "test: Bluetooth on" : "test: Bluetooth off");
                break;
            case '!': Serial.println("test: restarting"); Serial.flush(); delay(100); ESP.restart(); break;
            case 'f':   // fast-forward: the running phase ends in 3 s
                if (!timerRunning) timerStartPause("test key");
                pomodoroEnd = millis() + 3000;
                logState("timer fast-forward");
                break;
            case 'F':   // fast-forward: the countdown ends in 3 s
                if (!cdRunning) cdStartPause();
                cdEnd = millis() + 3000;
                logState("countdown fast-forward");
                break;
            case 'g': robotDebug(lockRobot, millis()); break;
            case 'S': displayShot(); break;   // the screen as a picture (tools/screenshot.py)
            case 'L':   // pretend the battery is at 8% (again to go back to the real reading)
                fakeBattPct = fakeBattPct < 0 ? 8 : -1;
                if (fakeBattPct < 0) lowBattArmed = true;
                readBattery();
                Serial.printf("battery: %s\n", fakeBattPct < 0 ? "real reading" : "pretending 8%");
                break;
            case 'Y': calSelfTest(); break;
            case 'C': {
                static CalData cd;
                calGet(cd);
                Serial.printf("calendar: linked=%d host=%s state=%d events=%d error=\"%s\"\n", calLinked(), calHost().c_str(), cd.state, cd.count, cd.error);
                time_t now = time(nullptr);
                for (int i = 0; i < cd.count; i++)
                    Serial.printf("calendar:   %+ld min, %ld min long: %s\n", (long)(cd.ev[i].start - now) / 60, (long)(cd.ev[i].end - cd.ev[i].start) / 60, cd.ev[i].title);
                break;
            }
            case 'U': {   // test: link a public calendar (Bangladesh holidays) to check the download
                String problem;
                calSetUrl("https://calendar.google.com/calendar/ical/en.bd%23holiday%40group.v.calendar.google.com/public/basic.ics", problem);
                break;
            }
            case '-': calClear(); break;
            case 'B': showBluetoothToast(); Serial.println("ui: bluetooth toast (test)"); break;
            case 'K': showKnobReadout(0, 1); Serial.println("ui: knob readout (test)"); break;
            case 'k': hidTestF13(); break;
            case 'x': hidTestCtrl(); break;
            case 'n':   // pretend it's night, to test sleep mode in the daytime
                forceNight = !forceNight;
                Serial.printf("robot: night %s\n", forceNight ? "forced on" : "back to the clock");
                if (locked) rebuild();
                break;
            case 'b':   // show the next robot expression now (on the lock screen)
                if (!locked) lockScreen();
                robotTest = (robotTest + 1) % RB_COUNT;
                robotExpr = (RobotExpr)robotTest;
                robotShowing = true;
                rebuild();
                Serial.printf("robot: showing %s\n", robotName(robotExpr));
                break;
            default: break;
        }
    }
}

// ---- Public ----

// ---- Load: how busy the main loop is, and how much memory is left (serial 'M') ----
static uint64_t loadBusyUs = 0, loadTotalUs = 0;   // since the last report
static uint32_t loadWorstUs = 0;                    // the longest single pass

void appLoopTime(uint32_t busyUs, uint32_t totalUs) {
    loadBusyUs += busyUs;
    loadTotalUs += totalUs;
    if (busyUs > loadWorstUs) loadWorstUs = busyUs;
}

// For the PC app's window: "!load ifree= itotal= imin= iblk= pfree= ptotal= pmin= busy= worst= up= | <page>"
// (bytes, percent, ms, seconds). Like 'M', it starts the busy count afresh.
static void sendLoad() {
    float busy = loadTotalUs ? 100.0f * loadBusyUs / loadTotalUs : -1;
    pcPrintf("!load ifree=%u itotal=%u imin=%u iblk=%u pfree=%u ptotal=%u pmin=%u busy=%.1f worst=%u up=%u | %s\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM), busy, (unsigned)(loadWorstUs / 1000),
                  (unsigned)(millis() / 1000), locked ? "Lock screen" : PAGE_NAMES[page]);
    loadBusyUs = loadTotalUs = 0;
    loadWorstUs = 0;
}

void appPrintLoad() {
    uint32_t inFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL), inTotal = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    uint32_t inMin = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), inBig = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    uint32_t psFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM), psTotal = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    uint32_t psMin = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
    float busy = loadTotalUs ? 100.0f * loadBusyUs / loadTotalUs : 0;
    Serial.printf("load: internal RAM %u of %u KB free (lowest %u, biggest block %u) | PSRAM %u of %u KB free (lowest %u) | "
                  "main loop busy %.1f%% over %.1f s, longest pass %u ms | page=%s\n",
                  (unsigned)(inFree / 1024), (unsigned)(inTotal / 1024), (unsigned)(inMin / 1024), (unsigned)(inBig / 1024),
                  (unsigned)(psFree / 1024), (unsigned)(psTotal / 1024), (unsigned)(psMin / 1024),
                  busy, loadTotalUs / 1e6, (unsigned)(loadWorstUs / 1000), PAGE_NAMES[page]);
    loadBusyUs = loadTotalUs = 0;
    loadWorstUs = 0;
}

void appBegin() {
    loadPrefs();
    layoutLoad();
    setOrderLoad();
    setTz(city().tz);
    setBuildTime();
    readBattery();
    for (int i = 0; i < HISTORY; i++) {
        cpuHistory[i] = 30;
        gpuHistory[i] = 60;
    }
    memMark("prefs");
    bleBegin(bluetoothOn);
    memMark("Bluetooth stack");
    remoteBegin();
    hidSetRemote([]() { return remoteLinkActive(); }, pcSendLine);
    notesLoad();   // the hub's notifications from before the restart
    remindLoad();
    sndPicsLoad();   // the sounds' pictures
    glassBegin();    // the user's wallpapers
    hidSetSoundHandler([](int i) {   // a key set to a sound plays it, as the Sounds page does
        startSound(i);
        if (shows(BK_SOUNDS) && !controlsUp && !timerAlert) rebuild();
    });
    weatherBegin();
    calBegin();
    memMark("weather, calendar tasks");
    wifiBegin();
    memMark("Wi-Fi started");
    applyRegion();
    scr = themeScreen(nullptr);
    lv_screen_load(scr);
    lastInput = millis();
    lockScreen();   // boots into the sleeping robot; one Knob 4 press wakes it
    rebuild();
    memMark("first screen");
    logState("start");
}

void appUpdate() {
    crumb(CR_SERIAL);
    pollSerial();
    glassTick();
    crumb(CR_WIFI);
    wifiLoop();
    crumb(CR_KEYSWEB);
    keysWebLoop();
    crumb(CR_BLE);
    bleLoop();
    crumb(CR_INPUT);
    InputEvent e;
    static uint32_t lastPass = millis();
    bool stale = millis() - lastPass > 2000;   // the screen was stuck: what was pressed meanwhile was for another moment
    while (inputPoll(e)) {
        if (stale && e.type != INPUT_KEY_UP && e.type != INPUT_KNOB_UP) continue;
        handleEvent(e);
    }
    lastPass = millis();
    crumb(CR_REMOTE);
    {
        static char rl[1024];
        while (remotePoll(rl, sizeof(rl))) {
            if (rl[0] != '@') continue;
            remoteHeardPc();
            lineFromRemote = true;
            handlePcLine(rl + 1);
            lineFromRemote = false;
        }
        // The relay only when the PC app isn't on USB (and not in the first seconds after start,
        // before a plugged-in PC app has had time to say hello)
        static RemoteState shown = RS_OFF;
        remoteLoop(millis() > 8000 && !usbPcAlive());
        RemoteState now = remoteState();
        if (now != shown) {   // the status bar's globe and the From anywhere screen follow it
            shown = now;
            if (!locked && !controlsUp) rebuild();
        }
    }
    crumb(CR_TOUCH);
    touchLoop();
    crumb(CR_TIMERS);

    uint32_t now = millis();
    if (pendingLockAt && (int32_t)(now - pendingLockAt) >= 0) {
        pendingLockAt = 0;
        if (!locked && !controlsUp && !timerAlert && page == PAGE_HOME && mode == MODE_NONE) {
            lockScreen();
            rebuild();
            logState("press");
        }
    }
    crumb(CR_OVERLAY);
    if (overlay && now > overlayUntil) closeOverlay();
    crumb(CR_TOAST);
    if (toastLayer && (int32_t)(now - toastUntil) >= 0) closeToast();
    if (playing >= 0 && (now - playStart) / 1000.0f >= (SOUND_SECONDS[playing] > 0 ? SOUND_SECONDS[playing] : 3.0f)) {
        playing = -1;
        if (shows(BK_SOUNDS) && !controlsUp && !timerAlert) rebuild();
    }

    // Wi-Fi came up: set the clock from the internet and fetch the weather
    bool connected = wifiConnected();
    if (connected != wasConnected) {
        wasConnected = connected;
        if (connected) {
            crumb(CR_NET_TIME);
            startInternetTime();
            weatherRefresh();
            calRefresh();
        }
        crumb(CR_NET_LOG);
        memMark(connected ? "Wi-Fi connected" : "Wi-Fi lost");
        logNet(connected ? "wifi up" : "wifi down");
        if (!controlsUp) rebuild();
    }

    // Setup page progress on the Wi-Fi screen; close it a moment after a successful join
    crumb(CR_PORTAL);
    PortalState ps = wifiPortalState();
    if (ps != shownPortal) {
        shownPortal = ps;
        if (ps == PORTAL_DONE) portalDoneAt = now;
        refreshWifiStatus();
    }
    if (ps == PORTAL_DONE && now - portalDoneAt > 2500) {
        wifiStopPortal();
        if (mode == MODE_WIFI) {
            mode = MODE_HIGHLIGHT;
            if (!controlsUp) rebuild();
        }
        logState("wifi saved");
    }

    // A key was saved from the phone: say so on the Keys screen
    crumb(CR_KEYS_SAVED);
    if (keysWebChanges() != shownKeyChanges) {
        shownKeyChanges = keysWebChanges();
        int changed = 0, which = -1;
        for (int i = 0; i < KEY_COUNT; i++) {
            if (memcmp(&keysBefore[i], &hidKeyConfig(i), sizeof(KeyCfg)) != 0) {
                changed++;
                which = i;
            }
            keysBefore[i] = hidKeyConfig(i);
        }
        if (changed == 1) lastSavedKey = which;
        else if (changed > 1) lastSavedKey = -2;   // a reset
        refreshKeysStatus();
    }

    // The PC's track changed (or a cover arrived, or the music stopped): redraw what shows it
    static bool wasMusic = false;
    if (musicActive() != wasMusic) {
        wasMusic = musicActive();
        musicDirty = true;
    }
    if (musicDirty && !controlsUp && !timerAlert) {
        musicDirty = false;
        bool onSounds = shows(BK_SONG) || (!locked && page == PAGE_HOME && mode == MODE_NONE);
        bool onLock = locked && !sleepShown && !robotShowing;
        if (onSounds || onLock) rebuild();
    }

    static uint32_t spTickAt = 0;
    if (now - spTickAt >= 1000) {
        spTickAt = now;
        if (pcConnected()) sndPicTick();
    }
    static uint32_t schedCheckedAt = 0;
    if (now - schedCheckedAt >= 200) {
        schedCheckedAt = now;
        checkSched();
    }
    static uint32_t remindCheckedAt = 0;
    if (now - remindCheckedAt >= 1000) {
        remindCheckedAt = now;
        checkReminds();
    }

    crumb(CR_CAL);
    static uint32_t calCheckedAt = 0;
    if (now - calCheckedAt > 10000) {   // calendar reminders, every 10 s
        calCheckedAt = now;
        checkCalReminders();
    }
    // New calendar data: redraw Home (and Settings, whose Calendar row says how it went)
    if (calVersion() != shownCal) {
        shownCal = calVersion();
        if (!locked && !controlsUp && !timerAlert && (shows(BK_CAL) || (page == PAGE_SETTINGS && mode == MODE_HIGHLIGHT))) rebuild();
    }

    crumb(CR_WEATHER_UI);
    // New weather: redraw the pages that show it (the night screen updates its own line, so the robot sleeps on)
    if (weatherVersion() != shownWeather && !controlsUp && (locked ? !sleepShown : shows(BK_WEATHER) || mode == MODE_FORECAST)) rebuild();

    // Auto clock: everywhere except Monitor and the Wi-Fi setup screen. Only a Knob 4 press brings the page back.
    if (!locked && !controlsUp && !timerAlert && clockAfterMin > 0 && page != PAGE_MONITOR && mode != MODE_WIFI && mode != MODE_KEYS && mode != MODE_PAIR &&
        now - lastInput >= (uint32_t)clockAfterMin * 60000UL) {
        lockScreen();
        rebuild();
        logState("auto clock");
    }

    // Countdown finished
    if (cdRunning && (int32_t)(cdEnd - now) <= 0) {
        cdRunning = false;
        cdLeft = 0;
        Serial.println("timer: countdown finished");
        locked = false;   // the card wakes the deck from its clock
        robotShowing = false;
        showCountdownAlert();
        if (!controlsUp) rebuild();
        logState("countdown done");
    }

    // World clocks: redraw when the minute changes
    static time_t shownMinute = 0;
    time_t minuteNow = time(nullptr) / 60;
    if (minuteNow != shownMinute) {
        shownMinute = minuteNow;
        if (!locked && !controlsUp && !timerAlert && page == PAGE_TIMER && timerKind == TK_WORLD && mode != MODE_LIST) rebuild();
        if (!locked && !controlsUp && !timerAlert && shows(BK_CAL) && calLinked()) rebuild();   // "in 28 min" 
    }

    // Timer phase finished
    if (timerRunning && (int32_t)(pomodoroEnd - now) <= 0) {
        phaseComplete();
        if (!controlsUp) rebuild();
        logState("timer done");
    }

    crumb(CR_NIGHT);
    // Night sleep: switch the lock screen when night starts or ends, and unlock once awake
    if (locked && sleepShown && lockRobot && robotDone(lockRobot, now)) {
        bootSleep = false;   // awake for the day: night sleep takes over from here
        locked = false;
        robotShowing = false;
        rebuild();
        logState("awake: unlock");
    } else if (locked && !controlsUp && !timerAlert && !(lockRobot && robotWaking(lockRobot))) {
        static uint32_t lastNightCheck = 0;
        if (now - lastNightCheck > 1000) {
            lastNightCheck = now;
            if (nightNow() != sleepShown) {
                robotShowing = false;
                rebuild();
                Serial.printf("robot: %s\n", sleepShown ? "night: falling asleep" : "morning: back to the clock");
            }
        }
    }

    crumb(CR_ROBOT_FACE);
    // Robot face: appears on the lock screen now and then, then hands back to the clock (not at night)
    if (locked && !sleepShown && !robotShowing && nextRobotAt && now >= nextRobotAt) {
        robotExpr = pickRobotExpr();
        robotShowing = true;
        rebuild();
        Serial.printf("robot: showing %s\n", robotName(robotExpr));
    }
    crumb(CR_ROBOT_TICK);
    static uint32_t lastFrame = 0;
    if (now - lastFrame >= 33) {   // about 30 frames a second while a face is up
        lastFrame = now;
        if (lockRobot) robotTick(lockRobot, now);
        if (alertRobot) robotTick(alertRobot, now);
        if (overlayRobot) robotTick(overlayRobot, now);
        if (toastRobot) robotTick(toastRobot, now);
        static uint32_t lastTenth = 0;
        if (wTimerTenth && swRunning && now - lastTenth >= 100) {   // the stopwatch's tenths
            lastTenth = now;
            refreshTimerView();
        }
    }
    if (robotShowing && lockRobot && robotDone(lockRobot, now)) {
        robotShowing = false;
        scheduleRobot(now);
        Serial.printf("robot: hidden, next in %u s\n", (unsigned)((nextRobotAt - now) / 1000));
        rebuild();
    }

    crumb(CR_STATS);
    static uint32_t lastTick = 0;
    if (now - lastTick >= 1000) {
        lastTick = now;
        simulateStats();
        static int batt = 0;
        if (++batt >= 5) {
            batt = 0;
            readBattery();
            if (batteryVolts >= 2.5f) {
                int pct = batteryPercent();
                bleSetBattery(pct);
                if (pct >= LOW_BATT_REARM_PCT) lowBattArmed = true;
                if (lowBattArmed && pct <= LOW_BATT_PCT && !timerAlert && !controlsUp) {
                    lowBattArmed = false;
                    locked = false;   // shown over Home, as a page would be
                    robotShowing = false;
                    rebuild();
                    showBatteryAlert();
                    logState("battery low");
                }
            }
        }
        crumb(CR_REFRESH);
        // The PC app came or went: the status bar and stat cards change
        static bool wasPc = false;
        bool pcNow = pcConnected();
        if (pcNow != wasPc) {
            wasPc = pcNow;
            Serial.printf("pc: app %s\n", pcNow ? "connected" : "gone");
            if (!pcNow && keysProfile[0]) {   // the app's keys only while it's running
                hidClearKeyOverrides();
                keysProfile[0] = 0;
            }
            if (!controlsUp && !timerAlert) rebuild();
        }
        // Our sending to the PC stuck while it still talks to us: unstick it (see safe_serial.h)
        static int shownRecoveries = 0;
        Serial.healthTick(pcNow);
        if (Serial.recoveries() != shownRecoveries) {
            shownRecoveries = Serial.recoveries();
            Serial.printf("usb: sending was stuck, reconnected (%d so far)\n", shownRecoveries);
        }
        static int battTick = 0;
        if (pcNow && ++battTick >= 10) {
            battTick = 0;
            pcPrintf("!batt %d\n", batteryVolts < 2.5f ? -1 : batteryPercent());
        }
        refreshValues();
        refreshPairStatus();   // the pairing countdown
    }

    crumb(CR_BLE_CHANGE);
    // A Bluetooth device connected or dropped: redraw so the status bar icon and rows update
    bool bleNow = bleConnected();
    if (bleNow != wasBleConnected) {
        wasBleConnected = bleNow;
        Serial.printf("ui: bluetooth %s\n", bleNow ? "connected" : "disconnected");
        if (!controlsUp && !timerAlert && !robotShowing) rebuild();
        if (bleNow && !controlsUp && !(locked && sleepShown)) showBluetoothToast();
    }
}
