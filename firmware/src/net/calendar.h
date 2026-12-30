// Calendar: the next events from a private iCal (.ics) link, such as Google Calendar's
// "Secret address in iCal format" or an Outlook published calendar.
//
// The link is set from the phone page (behind the deck password) and checked every 10 minutes
// in the background. Only today's and tomorrow's timed events are kept; all-day events are
// skipped. Repeats are understood for simple daily, weekly, monthly and yearly rules.
// Event times with a TZID are read as the deck's own time zone.
#pragma once
#include <Arduino.h>
#include <time.h>

enum CalState : uint8_t { CAL_OFF, CAL_LOADING, CAL_OK, CAL_ERROR };

struct CalEvent {
    time_t start, end;
    char title[48];
};

static const int CAL_MAX = 16;

struct CalData {
    CalState state = CAL_OFF;
    char error[64] = "";   // the last problem, also kept when older events are still shown
    int count = 0;
    CalEvent ev[CAL_MAX];  // sorted by start
    time_t fetchedAt = 0;
};

void calBegin();
void calRefresh();                // fetch soon (after Wi-Fi connects)
uint32_t calStackSpare();   // stack bytes never used so far (serial 'H')
bool calLinked();
String calHost();                        // the link's host, for showing (never the secret path)
bool calSetUrl(const String &url, String &problem);   // https:// or webcal://
void calClear();
void calGet(CalData &out);
uint32_t calVersion();                   // goes up when the events or state change

// The time zone is process-wide. Anything that switches TZ for a moment (world clocks) takes
// this lock, so the calendar task never reads local time in the wrong zone.
void calTzLock();
void calTzUnlock();

void calSelfTest();                      // serial 'Y': runs a built-in sample through the reader
