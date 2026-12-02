// The Frosted glass theme's picture: a wallpaper with the page's cards painted into it as frosted glass.
// The blur is worked out when a page is built, never while it's on screen, so drawing stays as fast as
// showing one picture.
#pragma once
#include <lvgl.h>

static const int GLASS_OWN_MAX = 6;      // the user's own pictures, kept in flash storage
static const int GLASS_PIC_BYTES = 480 * 320 * 2;

void glassBegin();                       // finds the user's pictures in flash storage (mounted before this)

// Wallpapers: the built-in ones first, then the user's. Their place in the list moves as own pictures
// come and go; the id ("soft", "own2") doesn't.
int glassCount();
int glassBuiltinCount();
const char *glassName(int i);
const char *glassId(int i);
int glassFind(const char *id);           // 0 (the first) when it isn't there

// The user's pictures, by slot
bool glassOwnUsed(int slot);
const char *glassOwnName(int slot);
const char *glassOwnPicId(int slot);     // the PC app's own name for the picture
void glassOwnDelete(int slot);
// Saves a received picture (GLASS_PIC_BYTES, RGB565) bit by bit from glassTick; px must stay put until
// done(ok) is called.
bool glassOwnSave(int slot, const char *picId, const char *name, const uint8_t *px, void (*done)(int slot, bool ok));
bool glassSaving();
void glassTick();

// Painting
bool glassUse(const char *id);           // loads and blurs this wallpaper unless it's the one in use
uint32_t glassAccent();
void glassOpacity(int percent);          // how solid the cards are: 0 clear, 100 the plain dark card
void glassFog(int percent);              // how blurred the wallpaper is behind them: 0 sharp. Set before glassUse
void glassStart();                       // a new page: the bare wallpaper
void glassPane(int x, int y, int w, int h, int radius, bool highlighted);
const lv_image_dsc_t *glassImage();      // the page's picture
const lv_image_dsc_t *glassFlip();       // a new buffer for the next page; returns the old page's picture
