#include "layout.h"
#include <Preferences.h>
#include <stdio.h>
#include <string.h>

static const char *PAGES[LAY_PAGES] = {"home", "monitor", "sounds", "timer"};
static const char *DEFAULTS[LAY_PAGES] = {
    "clock:0,0,4,2;weather:4,0,2,2;notes:0,2,3,2;cal:3,2,3,2",
    "cpu:0,0,2,3;gpu:2,0,2,3;ram:4,0,2,3;net:0,3,3,1;fps:3,3,3,1",
    "song:0,0,6,1;sounds:0,1,6,3",
    "timer:0,0,6,3;tbtns:0,3,6,1",
};
// The sizes each block can draw itself at (also in companion/streamdeck_companion/layout.py)
static const struct { const char *name; uint8_t sizes[3][2]; } KINDS[BK_COUNT] = {
    {"clock", {{3, 2}, {4, 2}, {6, 2}}},
    {"weather", {{2, 2}, {3, 2}}},
    {"notes", {{3, 1}, {3, 2}, {6, 2}}},
    {"cal", {{3, 1}, {3, 2}, {6, 2}}},
    {"song", {{3, 1}, {6, 1}}},
    {"cpu", {{2, 2}, {2, 3}}},
    {"gpu", {{2, 2}, {2, 3}}},
    {"ram", {{2, 2}, {2, 3}}},
    {"net", {{3, 1}, {3, 2}}},
    {"fps", {{3, 1}, {3, 2}}},
    {"sounds", {{6, 2}, {6, 3}, {6, 4}}},
    {"timer", {{3, 1}, {3, 2}, {6, 3}}},
    {"tbtns", {{6, 1}, {6, 2}}},
};

static PageLayout layouts[LAY_PAGES];

static bool sizeOk(int kind, int w, int h) {
    for (auto &s : KINDS[kind].sizes) if (s[0] == w && s[1] == h) return w > 0;
    return false;
}

static bool parse(const char *text, PageLayout &out) {
    out.n = 0;
    if (!text || !*text) return false;
    if (!strcmp(text, "-")) return true;   // an empty page
    bool used[LAY_ROWS][LAY_COLS] = {};
    for (const char *p = text; *p;) {
        char name[12];
        int c, r, w, h, len = 0;
        if (sscanf(p, "%11[a-z]:%d,%d,%d,%d%n", name, &c, &r, &w, &h, &len) != 5 || !len) return false;
        p += len;
        if (*p == ';') p++;
        else if (*p) return false;
        int kind = -1;
        for (int i = 0; i < BK_COUNT; i++) if (!strcmp(name, KINDS[i].name)) kind = i;
        if (kind < 0 || !sizeOk(kind, w, h) || c < 0 || r < 0 || c + w > LAY_COLS || r + h > LAY_ROWS || out.n >= BK_COUNT) return false;
        for (int i = 0; i < out.n; i++) if (out.b[i].kind == kind) return false;
        for (int y = r; y < r + h; y++)
            for (int x = c; x < c + w; x++) {
                if (used[y][x]) return false;
                used[y][x] = true;
            }
        int at = out.n++;   // in reading order: Knob 4's highlighter follows it
        while (at > 0 && out.b[at - 1].r * LAY_COLS + out.b[at - 1].c > r * LAY_COLS + c) {
            out.b[at] = out.b[at - 1];
            at--;
        }
        out.b[at] = {(uint8_t)kind, (uint8_t)c, (uint8_t)r, (uint8_t)w, (uint8_t)h};
    }
    return true;
}

void layoutLoad() {
    Preferences p;
    p.begin("layout", false);
    for (int i = 0; i < LAY_PAGES; i++) {
        String s = p.isKey(PAGES[i]) ? p.getString(PAGES[i], "") : String();
        if (!parse(s.c_str(), layouts[i])) parse(DEFAULTS[i], layouts[i]);
    }
    p.end();
}

const PageLayout &layoutOf(int page) { return layouts[page]; }

bool layoutHas(int page, int kind) {
    if (page < 0 || page >= LAY_PAGES) return false;
    for (int i = 0; i < layouts[page].n; i++) if (layouts[page].b[i].kind == kind) return true;
    return false;
}

int layoutPageByName(const char *name) {
    for (int i = 0; i < LAY_PAGES; i++) if (!strcmp(name, PAGES[i])) return i;
    return -1;
}
const char *layoutPageName(int page) { return PAGES[page]; }

bool layoutSet(int page, const char *text) {
    if (page < 0 || page >= LAY_PAGES) return false;
    PageLayout l;
    if (!parse(text, l)) return false;
    Preferences p;
    p.begin("layout", false);
    bool ok = p.putString(PAGES[page], text) > 0;
    p.end();
    if (ok) layouts[page] = l;
    return ok;
}

void layoutText(int page, char *out, size_t n) {
    const PageLayout &l = layouts[page];
    if (!l.n) {
        snprintf(out, n, "-");
        return;
    }
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < l.n && at < n; i++)
        at += snprintf(out + at, n - at, "%s%s:%d,%d,%d,%d", i ? ";" : "", KINDS[l.b[i].kind].name, l.b[i].c, l.b[i].r, l.b[i].w, l.b[i].h);
}
