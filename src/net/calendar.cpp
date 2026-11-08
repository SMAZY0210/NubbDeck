#include "calendar.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "ca_roots.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static const uint32_t CAL_REFRESH_MS = 10UL * 60UL * 1000UL, CAL_RETRY_MS = 2UL * 60UL * 1000UL;
static const size_t URL_MAX = 480;

static SemaphoreHandle_t lock, tzMutex;
static TaskHandle_t task;
static CalData data;
static volatile uint32_t version = 0;
static String url;   // guarded by lock

void calTzLock() { if (tzMutex) xSemaphoreTakeRecursive(tzMutex, portMAX_DELAY); }
void calTzUnlock() { if (tzMutex) xSemaphoreGiveRecursive(tzMutex); }

// ---- Dates ----

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm)
static long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static long localDay(time_t t) {
    struct tm lt;
    localtime_r(&t, &lt);
    return daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}

static time_t localMidnight(time_t t) {
    struct tm lt;
    localtime_r(&t, &lt);
    lt.tm_hour = lt.tm_min = lt.tm_sec = 0;
    lt.tm_isdst = -1;
    return mktime(&lt);
}

// "20261106T150000Z", "20261106T150000" or "20261106". false if it can't be read.
static bool parseTime(const char *v, bool dateOnlyParam, time_t &out, bool &allDay) {
    int y, mo, d, h = 0, mi = 0, s = 0;
    size_t n = strlen(v);
    if (n < 8 || sscanf(v, "%4d%2d%2d", &y, &mo, &d) != 3) return false;
    allDay = dateOnlyParam || n == 8;
    if (!allDay && (n < 15 || v[8] != 'T' || sscanf(v + 9, "%2d%2d%2d", &h, &mi, &s) != 3)) return false;
    if (!allDay && v[n - 1] == 'Z') {
        out = (time_t)daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
        return true;
    }
    struct tm lt = {};
    lt.tm_year = y - 1900;
    lt.tm_mon = mo - 1;
    lt.tm_mday = d;
    lt.tm_hour = h;
    lt.tm_min = mi;
    lt.tm_sec = s;
    lt.tm_isdst = -1;
    out = mktime(&lt);   // floating or TZID times: read as the deck's zone
    return true;
}

// "PT1H30M", "P1D", "PT45M" -> seconds
static long parseDuration(const char *v) {
    long sign = 1, total = 0, num = 0;
    bool inTime = false;
    for (; *v; v++) {
        char c = *v;
        if (c == '-') sign = -1;
        else if (c == 'T') inTime = true;
        else if (c >= '0' && c <= '9') num = num * 10 + (c - '0');
        else {
            if (c == 'W') total += num * 604800;
            else if (c == 'D') total += num * 86400;
            else if (c == 'H' && inTime) total += num * 3600;
            else if (c == 'M' && inTime) total += num * 60;
            else if (c == 'S' && inTime) total += num;
            num = 0;
        }
    }
    return sign * total;
}

static uint32_t hashStr(const char *s) {   // FNV-1a, to match overrides to their series
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

// ---- Collected events (only the window: today and tomorrow) ----

struct Occ {
    time_t start, end;
    char title[48];
    uint32_t uid;
    bool fromRule;
};
struct Override { uint32_t uid; time_t at; };

static const int OCC_MAX = 24, OVR_MAX = 24;
static Occ occ[OCC_MAX];
static int occCount;
static Override ovr[OVR_MAX];
static int ovrCount;
static time_t winStart, winEnd;
static int eventsSeen;

static void addOcc(time_t s, time_t e, const char *title, uint32_t uid, bool fromRule) {
    if (e <= winStart || s >= winEnd) return;
    // Keep the earliest OCC_MAX, sorted by start
    int at = occCount;
    while (at > 0 && occ[at - 1].start > s) at--;
    if (at >= OCC_MAX) return;
    int last = occCount < OCC_MAX ? occCount : OCC_MAX - 1;
    for (int i = last; i > at; i--) occ[i] = occ[i - 1];
    occ[at].start = s;
    occ[at].end = e;
    strlcpy(occ[at].title, title, sizeof(occ[at].title));
    occ[at].uid = uid;
    occ[at].fromRule = fromRule;
    if (occCount < OCC_MAX) occCount++;
}

// ---- One VEVENT ----

struct Ev {
    char summary[48], uid[96], rrule[160], dtstart[24], dtend[24], recurId[24], duration[24];
    char exdate[6][24];
    int exCount;
    bool startDate, endDate, recurDate, cancelled;
};
static Ev ev;
static bool inEvent, inAlarm;

static const char *ruleValue(const char *rule, const char *key, char *buf, size_t n) {
    // "FREQ=WEEKLY;BYDAY=MO,WE;UNTIL=..." -> the value for key, or nullptr
    size_t kl = strlen(key);
    const char *p = rule;
    while (p && *p) {
        if (strncmp(p, key, kl) == 0 && p[kl] == '=') {
            const char *v = p + kl + 1, *e = strchr(v, ';');
            size_t l = e ? (size_t)(e - v) : strlen(v);
            if (l >= n) l = n - 1;
            memcpy(buf, v, l);
            buf[l] = 0;
            return buf;
        }
        p = strchr(p, ';');
        if (p) p++;
    }
    return nullptr;
}

static bool excluded(time_t t) {
    for (int i = 0; i < ev.exCount; i++) {
        time_t x;
        bool ad;
        if (parseTime(ev.exdate[i], false, x, ad) && (ad ? localDay(x) == localDay(t) : llabs((long long)(x - t)) < 60)) return true;
    }
    return false;
}

static void finishEventLocked();
static void finishEvent() {
    calTzLock();
    finishEventLocked();
    calTzUnlock();
}

static void finishEventLocked() {
    if (ev.cancelled && !ev.recurId[0]) return;
    eventsSeen++;
    time_t s, e = 0;
    bool allDay, endAllDay;
    if (!parseTime(ev.dtstart, ev.startDate, s, allDay)) return;
    uint32_t uid = hashStr(ev.uid);
    if (ev.recurId[0]) {   // one changed (or cancelled) occurrence of a series
        time_t r;
        bool rd;
        if (parseTime(ev.recurId, ev.recurDate, r, rd) && ovrCount < OVR_MAX) ovr[ovrCount++] = {uid, r};
        if (ev.cancelled) return;
    }
    if (allDay) return;   // all-day events don't get a countdown
    if (ev.dtend[0] && parseTime(ev.dtend, ev.endDate, e, endAllDay)) {
    } else if (ev.duration[0]) {
        e = s + parseDuration(ev.duration);
    } else {
        e = s;
    }
    if (e < s) e = s;
    long len = e - s;
    const char *title = ev.summary[0] ? ev.summary : "(no title)";

    if (!ev.rrule[0] || ev.recurId[0]) {
        addOcc(s, e, title, uid, false);
        return;
    }

    char b[64];
    const char *freq = ruleValue(ev.rrule, "FREQ", b, sizeof(b));
    if (!freq) return;
    char f = 0;
    if (!strcmp(freq, "DAILY")) f = 'D';
    else if (!strcmp(freq, "WEEKLY")) f = 'W';
    else if (!strcmp(freq, "MONTHLY")) f = 'M';
    else if (!strcmp(freq, "YEARLY")) f = 'Y';
    else return;   // hourly and finer: not shown
    int interval = 1, count = 0;
    char ib[16];
    if (ruleValue(ev.rrule, "INTERVAL", ib, sizeof(ib))) interval = max(1, atoi(ib));
    if (ruleValue(ev.rrule, "COUNT", ib, sizeof(ib))) count = atoi(ib);
    time_t until = 0;
    char ub[24];
    if (ruleValue(ev.rrule, "UNTIL", ub, sizeof(ub))) {
        bool ad;
        if (parseTime(ub, false, until, ad) && ad) until += 86399;   // a date: the whole day
    }
    // BYDAY: weekday names; numbered ones ("2TU", monthly) aren't supported
    bool days[7] = {};
    bool byDay = false;
    char db[64];
    if (ruleValue(ev.rrule, "BYDAY", db, sizeof(db))) {
        static const char *W[7] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
        char *save = nullptr;
        for (char *tok = strtok_r(db, ",", &save); tok; tok = strtok_r(nullptr, ",", &save)) {
            if ((*tok >= '0' && *tok <= '9') || *tok == '-' || *tok == '+') return;
            for (int i = 0; i < 7; i++) if (!strcmp(tok, W[i])) days[i] = byDay = true;
        }
    }
    if (ruleValue(ev.rrule, "BYMONTHDAY", ib, sizeof(ib)) || ruleValue(ev.rrule, "BYSETPOS", ib, sizeof(ib))) {
        if (f != 'M' || atoi(ib) <= 0) return;
    }

    struct tm st;
    localtime_r(&s, &st);
    if (!byDay) days[st.tm_wday] = true;
    long sDay = daysFromCivil(st.tm_year + 1900, st.tm_mon + 1, st.tm_mday);
    long sMonday = sDay - ((st.tm_wday + 6) % 7);

    // Every day the window touches (an event that started yesterday can still be running)
    for (time_t day = localMidnight(winStart - 86400); day < winEnd; day = localMidnight(day + 90000)) {
        struct tm dt;
        localtime_r(&day, &dt);
        long dDay = daysFromCivil(dt.tm_year + 1900, dt.tm_mon + 1, dt.tm_mday);
        if (dDay < sDay) continue;
        bool match = false;
        long index = -1;   // which occurrence this is, for COUNT (-1 = not worked out)
        switch (f) {
            case 'D':
                match = (dDay - sDay) % interval == 0;
                index = (dDay - sDay) / interval;
                break;
            case 'W': {
                long dMonday = dDay - ((dt.tm_wday + 6) % 7);
                match = days[dt.tm_wday] && ((dMonday - sMonday) / 7) % interval == 0;
                if (match && count) {   // count the matching days from the start
                    index = 0;
                    for (long x = sDay; x < dDay && index < count; x++) {
                        int wd = (int)((x + 4) % 7 + 7) % 7;   // 1970-01-01 was a Thursday
                        long xm = x - ((wd + 6) % 7);
                        if (days[wd] && ((xm - sMonday) / 7) % interval == 0) index++;
                    }
                }
                break;
            }
            case 'M': {
                long months = (dt.tm_year - st.tm_year) * 12L + (dt.tm_mon - st.tm_mon);
                match = dt.tm_mday == st.tm_mday && months % interval == 0;
                index = months / interval;
                break;
            }
            case 'Y': {
                long years = dt.tm_year - st.tm_year;
                match = dt.tm_mon == st.tm_mon && dt.tm_mday == st.tm_mday && years % interval == 0;
                index = years / interval;
                break;
            }
        }
        if (!match || (count && index >= count)) continue;
        struct tm ot = dt;
        ot.tm_hour = st.tm_hour;
        ot.tm_min = st.tm_min;
        ot.tm_sec = st.tm_sec;
        ot.tm_isdst = -1;
        time_t o = mktime(&ot);
        if (o < s || (until && o > until) || excluded(o)) continue;
        addOcc(o, o + len, title, uid, true);
    }
}

// ---- Lines ----

static void unescapeInto(char *dst, size_t n, const char *src) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < n; i++) {
        char c = src[i];
        if (c == '\\' && src[i + 1]) {
            char x = src[++i];
            c = (x == 'n' || x == 'N') ? ' ' : x;
        }
        dst[j++] = c;
    }
    dst[j] = 0;
}

static void handleLine(char *line) {
    // NAME;PARAM=..;PARAM="a:b":VALUE
    char *colon = nullptr;
    bool quoted = false;
    for (char *p = line; *p; p++) {
        if (*p == '"') quoted = !quoted;
        else if (*p == ':' && !quoted) { colon = p; break; }
    }
    if (!colon) return;
    *colon = 0;
    const char *value = colon + 1;
    char *semi = strchr(line, ';');
    const char *params = "";
    if (semi) { *semi = 0; params = semi + 1; }
    const char *name = line;
    bool dateParam = strstr(params, "VALUE=DATE") && !strstr(params, "VALUE=DATE-TIME");

    if (!strcmp(name, "BEGIN")) {
        if (!strcmp(value, "VEVENT")) { memset(&ev, 0, sizeof(ev)); inEvent = true; inAlarm = false; }
        else if (!strcmp(value, "VALARM")) inAlarm = true;
        return;
    }
    if (!strcmp(name, "END")) {
        if (!strcmp(value, "VALARM")) inAlarm = false;
        else if (!strcmp(value, "VEVENT") && inEvent) { inEvent = false; finishEvent(); }
        return;
    }
    if (!inEvent || inAlarm) return;
    if (!strcmp(name, "SUMMARY")) unescapeInto(ev.summary, sizeof(ev.summary), value);
    else if (!strcmp(name, "UID")) strlcpy(ev.uid, value, sizeof(ev.uid));
    else if (!strcmp(name, "RRULE")) strlcpy(ev.rrule, value, sizeof(ev.rrule));
    else if (!strcmp(name, "DTSTART")) { strlcpy(ev.dtstart, value, sizeof(ev.dtstart)); ev.startDate = dateParam; }
    else if (!strcmp(name, "DTEND")) { strlcpy(ev.dtend, value, sizeof(ev.dtend)); ev.endDate = dateParam; }
    else if (!strcmp(name, "DURATION")) strlcpy(ev.duration, value, sizeof(ev.duration));
    else if (!strcmp(name, "RECURRENCE-ID")) { strlcpy(ev.recurId, value, sizeof(ev.recurId)); ev.recurDate = dateParam; }
    else if (!strcmp(name, "STATUS")) ev.cancelled = !strcmp(value, "CANCELLED");
    else if (!strcmp(name, "EXDATE")) {
        char tmp[200];
        strlcpy(tmp, value, sizeof(tmp));
        char *save = nullptr;
        for (char *tok = strtok_r(tmp, ",", &save); tok && ev.exCount < 6; tok = strtok_r(nullptr, ",", &save))
            strlcpy(ev.exdate[ev.exCount++], tok, sizeof(ev.exdate[0]));
    }
}

// Unfolds lines ("a continuation starts with a space") as the bytes stream in
class IcsReader : public Stream {
  public:
    void reset() { len = 0; pending = false; skipLf = false; }
    size_t write(uint8_t c) override {
        if (pending) {
            if (c == '\r' || c == '\n') {   // the rest of this line ending (or a blank line)
                if (c == '\n' && skipLf) skipLf = false;
                return 1;
            }
            if (c == ' ' || c == '\t') { pending = false; return 1; }   // folded: carry on the same line
            buf[len] = 0;
            handleLine(buf);
            len = 0;
            pending = false;
        }
        if (c == '\r') { pending = true; skipLf = true; return 1; }
        if (c == '\n') {
            if (skipLf) { skipLf = false; return 1; }
            pending = true;
            return 1;
        }
        skipLf = false;
        if (len < sizeof(buf) - 1) buf[len++] = (char)c;
        return 1;
    }
    size_t write(const uint8_t *b, size_t n) override {
        for (size_t i = 0; i < n; i++) write(b[i]);
        return n;
    }
    void finish() {
        if (len) { buf[len] = 0; handleLine(buf); }
        reset();
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}

  private:
    char buf[320];
    size_t len = 0;
    bool pending = false, skipLf = false;
};
static IcsReader reader;

static void beginParse(time_t now) {
    calTzLock();
    winStart = localMidnight(now);
    winEnd = localMidnight(winStart + 2 * 86400 + 7200);   // the end of tomorrow
    calTzUnlock();
    occCount = ovrCount = eventsSeen = 0;
    inEvent = inAlarm = false;
    reader.reset();
}

static void endParse() {
    reader.finish();
    // A changed occurrence replaces the one its series would have made
    int j = 0;
    for (int i = 0; i < occCount; i++) {
        bool replaced = false;
        if (occ[i].fromRule)
            for (int k = 0; k < ovrCount; k++)
                if (ovr[k].uid == occ[i].uid && llabs((long long)(ovr[k].at - occ[i].start)) < 60) replaced = true;
        if (!replaced) occ[j++] = occ[i];
    }
    occCount = j;
}

static void publish(CalState st, const char *err, bool keepEvents) {
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!keepEvents) {
        data.count = min(occCount, CAL_MAX);
        for (int i = 0; i < data.count; i++) {
            data.ev[i].start = occ[i].start;
            data.ev[i].end = occ[i].end;
            strlcpy(data.ev[i].title, occ[i].title, sizeof(data.ev[i].title));
        }
        data.fetchedAt = time(nullptr);
    }
    // Older events stay up through a failed refresh
    data.state = (st == CAL_ERROR && data.fetchedAt) ? CAL_OK : st;
    strlcpy(data.error, err ? err : "", sizeof(data.error));
    xSemaphoreGive(lock);
    version++;
}

// ---- Fetching ----

static bool fetch() {
    String u;
    xSemaphoreTake(lock, portMAX_DELAY);
    u = url;
    xSemaphoreGive(lock);
    if (u.isEmpty()) return true;
    time_t now = time(nullptr);
    if (now < 1700000000) {   // the clock isn't set yet: "today" would be wrong
        publish(CAL_LOADING, "Waiting for the time", true);
        return false;
    }
    WiFiClientSecure client;
    client.setCACert(CA_ROOTS);   // a private link: only talk to a server that proves who it is
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(client, u)) {
        publish(CAL_ERROR, "That link can't be opened", true);
        return false;
    }
    int code = http.GET();
    if (code != 200) {
        char err[64];
        if (code < 0) {
            char tls[48] = "";
            int e = client.lastError(tls, sizeof(tls));
            if (e) snprintf(err, sizeof(err), "Secure connection failed (%d)", e);
            else snprintf(err, sizeof(err), "Couldn't connect (%s)", http.errorToString(code).c_str());
        } else if (code == 401 || code == 403 || code == 404) {
            snprintf(err, sizeof(err), "The link was refused (HTTP %d)", code);
        } else {
            snprintf(err, sizeof(err), "The server said HTTP %d", code);
        }
        Serial.printf("calendar: %s\n", err);
        http.end();
        publish(CAL_ERROR, err, true);
        return false;
    }
    uint32_t t0 = millis();
    // No TZ lock across the download: a slow server would hold up the world clocks. The few
    // places that read local time take it themselves (beginParse, finishEvent).
    beginParse(now);
    int got = http.writeToStream(&reader);
    endParse();
    http.end();
    if (got < 0) {
        Serial.printf("calendar: download broke off (%d)\n", got);
        publish(CAL_ERROR, "The download broke off", true);
        return false;
    }
    Serial.printf("calendar: %d bytes, %d events read, %d today or tomorrow, %u ms\n", got, eventsSeen, occCount, (unsigned)(millis() - t0));
    publish(CAL_OK, eventsSeen ? nullptr : "No events in this calendar", false);
    return true;
}

static void calTask(void *) {
    uint32_t wait = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
        if (!calLinked() || WiFi.status() != WL_CONNECTED) {
            wait = 30000;
            continue;
        }
        wait = fetch() ? CAL_REFRESH_MS : CAL_RETRY_MS;
    }
}

// ---- Public ----

void calBegin() {
    lock = xSemaphoreCreateMutex();
    tzMutex = xSemaphoreCreateRecursiveMutex();
    Preferences p;
    p.begin("cal", true);
    url = p.getString("url", "");
    p.end();
    data.state = url.isEmpty() ? CAL_OFF : CAL_LOADING;
    // TLS needs a large stack. Core 0, so a slow server never stalls the screen.
    xTaskCreatePinnedToCore(calTask, "calendar", 12288, nullptr, 1, &task, 0);
}

void calRefresh() {
    if (task) xTaskNotifyGive(task);
}

bool calLinked() {
    xSemaphoreTake(lock, portMAX_DELAY);
    bool l = !url.isEmpty();
    xSemaphoreGive(lock);
    return l;
}

String calHost() {
    xSemaphoreTake(lock, portMAX_DELAY);
    String u = url;
    xSemaphoreGive(lock);
    int s = u.indexOf("://");
    if (s < 0) return "";
    int e = u.indexOf('/', s + 3);
    return u.substring(s + 3, e < 0 ? u.length() : e);
}

bool calSetUrl(const String &in, String &problem) {
    String u = in;
    u.trim();
    if (u.startsWith("webcal://")) u = "https://" + u.substring(9);
    if (!u.startsWith("https://")) {
        problem = "Use the link that starts with https:// or webcal://";
        return false;
    }
    if (u.length() > URL_MAX) {
        problem = "That link is too long";
        return false;
    }
    for (size_t i = 0; i < u.length(); i++) {
        if ((uint8_t)u[i] <= ' ') {
            problem = "The link has spaces in it. Copy it again";
            return false;
        }
    }
    Preferences p;
    p.begin("cal", false);
    bool ok = p.putString("url", u) > 0;
    p.end();
    if (!ok) {
        problem = "Couldn't save the link";
        return false;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    url = u;
    data = CalData();
    data.state = CAL_LOADING;
    xSemaphoreGive(lock);
    version++;
    calRefresh();
    Serial.printf("calendar: linked (%s)\n", calHost().c_str());
    return true;
}

void calClear() {
    Preferences p;
    p.begin("cal", false);
    p.remove("url");
    p.end();
    xSemaphoreTake(lock, portMAX_DELAY);
    url = "";
    data = CalData();
    xSemaphoreGive(lock);
    version++;
    Serial.println("calendar: link removed");
}

void calGet(CalData &out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    out = data;
    xSemaphoreGive(lock);
}

uint32_t calVersion() { return version; }

// ---- Self-test ----

static void feed(const char *s) {
    reader.write((const uint8_t *)s, strlen(s));
}

static void fmtLocal(char *b, size_t n, time_t t, bool utc) {
    struct tm x;
    if (utc) gmtime_r(&t, &x);
    else localtime_r(&t, &x);
    snprintf(b, n, utc ? "%04d%02d%02dT%02d%02d%02dZ" : "%04d%02d%02dT%02d%02d%02d", x.tm_year + 1900, x.tm_mon + 1, x.tm_mday, x.tm_hour, x.tm_min, x.tm_sec);
}

void calSelfTest() {
    time_t now = time(nullptr);
    char a[24], b[24], c[24], d[24], e[24], f[24], g[24];
    fmtLocal(a, sizeof(a), now + 1800, false);           // in 30 min, floating
    fmtLocal(b, sizeof(b), now + 3600, false);
    fmtLocal(c, sizeof(c), now - 10 * 86400 + 7200, true);   // daily, from 10 days ago, in 2 h (UTC)
    fmtLocal(d, sizeof(d), now + 7200, true);             // today's daily occurrence: moved (override)
    fmtLocal(e, sizeof(e), now + 9000, true);
    fmtLocal(f, sizeof(f), now - 7 * 86400 + 5400, false);   // weekly, a week ago: today in 1.5 h, but excluded
    fmtLocal(g, sizeof(g), now + 5400, false);
    static char ics[2400];
    snprintf(ics, sizeof(ics),
             "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
             "BEGIN:VEVENT\r\nUID:one\r\nDTSTART:%s\r\nDTEND:%s\r\nSUMMARY:Design rev\r\n iew\\, with notes\r\n"
             "BEGIN:VALARM\r\nSUMMARY:not this\r\nTRIGGER:-PT10M\r\nEND:VALARM\r\nEND:VEVENT\r\n"
             "BEGIN:VEVENT\r\nUID:daily\r\nDTSTART:%s\r\nDURATION:PT15M\r\nRRULE:FREQ=DAILY\r\nSUMMARY:Standup\r\nEND:VEVENT\r\n"
             "BEGIN:VEVENT\r\nUID:daily\r\nRECURRENCE-ID:%s\r\nDTSTART:%s\r\nDURATION:PT15M\r\nSUMMARY:Standup (moved)\r\nEND:VEVENT\r\n"
             "BEGIN:VEVENT\r\nUID:weekly\r\nDTSTART;TZID=Asia/Dhaka:%s\r\nDURATION:PT1H\r\nRRULE:FREQ=WEEKLY\r\nEXDATE;TZID=Asia/Dhaka:%s\r\nSUMMARY:Skipped this week\r\nEND:VEVENT\r\n"
             "BEGIN:VEVENT\r\nUID:gone\r\nDTSTART:%s\r\nSTATUS:CANCELLED\r\nSUMMARY:Cancelled\r\nEND:VEVENT\r\n"
             "BEGIN:VEVENT\r\nUID:allday\r\nDTSTART;VALUE=DATE:20261106\r\nSUMMARY:Holiday\r\nEND:VEVENT\r\n"
             "END:VCALENDAR\r\n",
             a, b, c, d, e, f, g, a);
    calTzLock();
    beginParse(now);
    feed(ics);
    endParse();
    calTzUnlock();
    Serial.printf("calendar test: %d events read, %d kept (expect 5 read; kept: today's Standup if its time has come, \"Design review, with notes\" +30, \"Standup (moved)\" +150)\n", eventsSeen, occCount);
    for (int i = 0; i < occCount; i++)
        Serial.printf("calendar test:   +%ld min, %ld min long: %s\n", (long)(occ[i].start - now) / 60, (long)(occ[i].end - occ[i].start) / 60, occ[i].title);
}

// Bytes of the task's stack never used so far (for sizing it; serial 'H')
uint32_t calStackSpare() { return task ? (uint32_t)uxTaskGetStackHighWaterMark(task) : 0; }
