#pragma once
#include <stdint.h>
#include <stddef.h>

// What's on each deck page and where: blocks on a 6 x 4 grid under the status bar. The PC app's
// Deck layout page edits them ('@lay' lines, companion/PROTOCOL.md); kept in flash.

enum BlockKind : uint8_t {
    BK_CLOCK, BK_WEATHER, BK_NOTES, BK_CAL, BK_SONG, BK_CPU, BK_GPU, BK_RAM, BK_NET, BK_FPS,
    BK_SOUNDS, BK_TIMER, BK_TBTNS, BK_COUNT
};
static const int LAY_COLS = 6, LAY_ROWS = 4;
static const int LAY_PAGES = 4;   // Home, Monitor, Sounds, Timer (in app.cpp's Page order)

struct LayBlock { uint8_t kind, c, r, w, h; };
struct PageLayout { int n; LayBlock b[BK_COUNT]; };   // in reading order; a block is on a page at most once

void layoutLoad();                                   // from flash, else the original layouts
const PageLayout &layoutOf(int page);
bool layoutHas(int page, int kind);
int layoutPageByName(const char *name);              // "home" ... -1: none
const char *layoutPageName(int page);
bool layoutSet(int page, const char *text);          // "clock:0,0,4,2;weather:4,0,2,2" ("-": empty). false: not valid, nothing changed
void layoutText(int page, char *out, size_t n);
