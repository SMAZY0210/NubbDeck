#include "glass.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

static const int W = 480, H = 320;
static const int Q = 4, QW = W / Q, QH = H / Q;   // the blur is worked out at a quarter of the size

// src/ui/wallpapers.bin, from tools/build_wallpapers.py (same order)
extern const uint8_t WALLS[] asm("_binary_src_ui_wallpapers_bin_start");
static const struct { const char *id, *name; uint32_t accent; } BUILTIN[] = {
    {"soft", "Soft glow", 0x9CCBFF},
    {"mountains", "Mountains", 0xFFC59A},
    {"waves", "Waves", 0x8FE3F5},
    {"lights", "City lights", 0xFFC27A},
    {"folds", "Dark folds", 0x9CCBFF},
};
static const int BUILTIN_COUNT = sizeof(BUILTIN) / sizeof(BUILTIN[0]);
static const uint32_t OWN_ACCENT = 0x9CCBFF;

// /wp<slot>.bin: this header, then the pixels
struct __attribute__((packed)) OwnHeader {
    char magic[4];
    char picId[12];
    char name[48];   // 16 characters, UTF-8
};
static OwnHeader own[GLASS_OWN_MAX];   // magic[0] == 0: an empty slot

static uint16_t *sharp = nullptr;      // the wallpaper (an own picture is read into this)
static const uint16_t *wall = nullptr; // the wallpaper in use: sharp, or a built-in one in flash
static uint16_t *page[2] = {};         // the page on screen, and the one sliding away
static int cur = 0;
static uint8_t (*frost)[3] = nullptr;  // the wallpaper blurred, QW x QH
static lv_image_dsc_t dsc[2];
static char inUse[12] = "";
static uint32_t accent = OWN_ACCENT;
static int tint = 102;                 // how much of the cards is TINT, of 256
static const int TINT[3] = {14, 18, 34};
static int fog = 100, frostFog = -1;   // percent: as set, and as frost was worked out (-1: not yet)

static void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

static void ownPath(char *b, size_t n, int slot, const char *ext = "bin") { snprintf(b, n, "/wp%d.%s", slot, ext); }

void glassBegin() {
    int n = 0;
    for (int s = 0; s < GLASS_OWN_MAX; s++) {
        own[s] = {};
        char path[16];
        ownPath(path, sizeof(path), s, "tmp");
        if (LittleFS.exists(path)) LittleFS.remove(path);   // cut off while saving
        ownPath(path, sizeof(path), s);
        if (!LittleFS.exists(path)) continue;
        File f = LittleFS.open(path, "r");
        if (!f) continue;
        OwnHeader h;
        if (f.size() == sizeof(h) + GLASS_PIC_BYTES && f.read((uint8_t *)&h, sizeof(h)) == sizeof(h) && !memcmp(h.magic, "WP1", 4)) {
            h.picId[sizeof(h.picId) - 1] = h.name[sizeof(h.name) - 1] = 0;
            own[s] = h;
            n++;
        }
        f.close();
    }
    Serial.printf("wallpapers: %d of your own\n", n);
}

// ---- The list ----

static int ownAt(int i) {   // the slot of list entry i, or -1
    i -= BUILTIN_COUNT;
    for (int s = 0; i >= 0 && s < GLASS_OWN_MAX; s++)
        if (own[s].magic[0] && i-- == 0) return s;
    return -1;
}

int glassBuiltinCount() { return BUILTIN_COUNT; }

int glassCount() {
    int n = BUILTIN_COUNT;
    for (auto &o : own) if (o.magic[0]) n++;
    return n;
}

const char *glassName(int i) {
    if (i >= 0 && i < BUILTIN_COUNT) return BUILTIN[i].name;
    int s = ownAt(i);
    return s >= 0 ? own[s].name : BUILTIN[0].name;
}

const char *glassId(int i) {
    static const char *OWN_IDS[GLASS_OWN_MAX] = {"own0", "own1", "own2", "own3", "own4", "own5"};
    if (i >= 0 && i < BUILTIN_COUNT) return BUILTIN[i].id;
    int s = ownAt(i);
    return s >= 0 ? OWN_IDS[s] : BUILTIN[0].id;
}

int glassFind(const char *id) {
    for (int i = 0, n = glassCount(); i < n; i++) if (!strcmp(glassId(i), id)) return i;
    return 0;
}

bool glassOwnUsed(int s) { return s >= 0 && s < GLASS_OWN_MAX && own[s].magic[0]; }
const char *glassOwnName(int s) { return own[s].name; }
const char *glassOwnPicId(int s) { return own[s].picId; }

void glassOwnDelete(int s) {
    if (!glassOwnUsed(s)) return;
    char path[16];
    ownPath(path, sizeof(path), s);
    LittleFS.remove(path);
    own[s] = {};
    inUse[0] = 0;   // the slot may hold another picture next time
}

// ---- Saving: writing the whole picture at once would stop the deck for seconds ----

static File saveFile;
static int saveSlot = -1;
static size_t saveAt;
static OwnHeader saveHead;
static const uint8_t *savePx;
static void (*saveDone)(int, bool);

bool glassSaving() { return saveSlot >= 0; }

bool glassOwnSave(int slot, const char *picId, const char *name, const uint8_t *px, void (*done)(int, bool)) {
    if (saveSlot >= 0 || slot < 0 || slot >= GLASS_OWN_MAX) return false;
    size_t room = LittleFS.totalBytes() - LittleFS.usedBytes();
    if (room < GLASS_PIC_BYTES + 64 * 1024) return false;   // leaves the notes and icons their space
    char path[16];
    ownPath(path, sizeof(path), slot, "tmp");
    saveFile = LittleFS.open(path, "w");
    if (!saveFile) return false;
    saveHead = {};
    memcpy(saveHead.magic, "WP1", 4);
    strlcpy(saveHead.picId, picId, sizeof(saveHead.picId));
    strlcpy(saveHead.name, name[0] ? name : "Picture", sizeof(saveHead.name));
    saveSlot = slot;
    saveAt = 0;
    savePx = px;
    saveDone = done;
    if (saveFile.write((const uint8_t *)&saveHead, sizeof(saveHead)) != sizeof(saveHead)) saveAt = GLASS_PIC_BYTES + 1;
    return true;
}

void glassTick() {
    if (saveSlot < 0) return;
    bool bad = saveAt > (size_t)GLASS_PIC_BYTES;
    if (!bad && saveAt < (size_t)GLASS_PIC_BYTES) {
        size_t n = LV_MIN((size_t)8192, (size_t)GLASS_PIC_BYTES - saveAt);
        if (saveFile.write(savePx + saveAt, n) == n) saveAt += n;
        else bad = true;
        if (!bad) return;
    }
    saveFile.close();
    int s = saveSlot;
    saveSlot = -1;
    char tmp[16], path[16];
    ownPath(tmp, sizeof(tmp), s, "tmp");
    ownPath(path, sizeof(path), s);
    if (!bad) {
        if (LittleFS.exists(path)) LittleFS.remove(path);
        bad = !LittleFS.rename(tmp, path);
    }
    if (bad) {
        LittleFS.remove(tmp);
    } else {
        own[s] = saveHead;
        inUse[0] = 0;
    }
    saveDone(s, !bad);
}

// ---- Painting ----

static inline void unpack(uint16_t c, int &r, int &g, int &b) {
    r = (c >> 8) & 0xF8;
    r |= r >> 5;
    g = (c >> 3) & 0xFC;
    g |= g >> 6;
    b = (c << 3) & 0xF8;
    b |= b >> 5;
}

// Ordered dither, so the soft gradients don't show steps in RGB565
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static inline uint16_t pack(int r, int g, int b, int d) {   // d: 0..15
    r = LV_MIN(255, r + (d >> 1));
    g = LV_MIN(255, g + (d >> 2));
    b = LV_MIN(255, b + (d >> 1));
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// One box blur along a line of n pixels, step apart (three of them come close to a real blur).
// r256: the radius, of 256: the pixels just outside the whole ones count for the rest of it.
static void boxBlur(uint8_t (*p)[3], int n, int step, int r256) {
    static uint8_t line[QW][3];
    int r = r256 >> 8, part = r256 & 255;
    for (int i = 0; i < n; i++) memcpy(line[i], p[i * step], 3);
    for (int c = 0; c < 3; c++) {
        int sum = 0, w = (2 * r + 1) * 256 + 2 * part;
        for (int k = -r; k <= r; k++) sum += line[LV_CLAMP(0, k, n - 1)][c];
        for (int i = 0; i < n; i++) {
            int next = line[LV_MIN(i + r + 1, n - 1)][c], before = line[LV_MAX(i - r - 1, 0)][c];
            p[i * step][c] = (sum * 256 + (next + before) * part) / w;
            sum += next - line[LV_MAX(i - r, 0)][c];
        }
    }
}

static bool buffers() {
    if (frost) return true;
    if (!sharp) sharp = (uint16_t *)psram(GLASS_PIC_BYTES);
    for (int i = 0; i < 2; i++) {
        if (!page[i]) page[i] = (uint16_t *)psram(GLASS_PIC_BYTES);
        lv_image_dsc_t &d = dsc[i];
        d = {};
        d.header.magic = LV_IMAGE_HEADER_MAGIC;
        d.header.cf = LV_COLOR_FORMAT_RGB565;
        d.header.w = W;
        d.header.h = H;
        d.header.stride = W * 2;
        d.data_size = GLASS_PIC_BYTES;
        d.data = (const uint8_t *)page[i];
    }
    if (sharp && page[0] && page[1]) frost = (uint8_t (*)[3])psram(QW * QH * 3);
    return frost != nullptr;
}

static void pickWall(const char *id) {
    int i = glassFind(id), s = ownAt(i);
    if (s >= 0) {
        char path[16];
        ownPath(path, sizeof(path), s);
        File f = LittleFS.open(path, "r");
        bool ok = f && f.seek(sizeof(OwnHeader)) && f.read((uint8_t *)sharp, GLASS_PIC_BYTES) == GLASS_PIC_BYTES;
        if (f) f.close();
        if (ok) wall = sharp;
        else i = 0, s = -1;
    }
    if (s < 0) wall = (const uint16_t *)(WALLS + (size_t)i * GLASS_PIC_BYTES);
    accent = s >= 0 ? OWN_ACCENT : BUILTIN[i].accent;
    strlcpy(inUse, id, sizeof(inUse));
}

// Below this much fog the glass is the sharp wallpaper mixed with the small one, which is a light blur by itself
static const int FOG_MIX = 20;

bool glassUse(const char *id) {
    if (!buffers()) return false;
    bool same = !strcmp(id, inUse);
    if (same && fog == frostFog) return true;
    uint32_t t0 = millis();
    if (!same) pickWall(id);
    frostFog = fog;

    for (int qy = 0; qy < QH; qy++) {
        for (int qx = 0; qx < QW; qx++) {
            int sr = 0, sg = 0, sb = 0;
            for (int y = 0; y < Q; y++) {
                const uint16_t *p = wall + (qy * Q + y) * W + qx * Q;
                for (int x = 0; x < Q; x++) {
                    int r, g, b;
                    unpack(p[x], r, g, b);
                    sr += r;
                    sg += g;
                    sb += b;
                }
            }
            uint8_t *o = frost[qy * QW + qx];
            o[0] = sr / (Q * Q);
            o[1] = sg / (Q * Q);
            o[2] = sb / (Q * Q);
        }
    }
    int r256 = LV_MAX(0, fog - FOG_MIX) * 3 * 256 / (100 - FOG_MIX);
    for (int pass = 0; pass < 3 && r256; pass++) {
        for (int y = 0; y < QH; y++) boxBlur(frost + y * QW, QW, 1, r256);
        for (int x = 0; x < QW; x++) boxBlur(frost + x, QH, QW, r256);
    }
    Serial.printf("wallpaper: %s, ready in %u ms\n", id, (unsigned)(millis() - t0));
    return true;
}

uint32_t glassAccent() { return accent; }
void glassFog(int percent) { fog = LV_CLAMP(0, percent, 100); }
void glassOpacity(int percent) { tint = LV_CLAMP(0, percent, 100) * 256 / 100; }
const lv_image_dsc_t *glassImage() { return &dsc[cur]; }

const lv_image_dsc_t *glassFlip() {
    const lv_image_dsc_t *old = &dsc[cur];
    cur ^= 1;
    return old;
}

void glassStart() {
    if (wall) memcpy(page[cur], wall, GLASS_PIC_BYTES);
}

void glassPane(int x0, int y0, int w, int h, int radius, bool hl) {
    if (!frost || w < 2 || h < 2) return;
    int r = LV_MIN(radius, LV_MIN(w, h) / 2);
    int ar = (accent >> 16) & 0xFF, ag = (accent >> 8) & 0xFF, ab = accent & 0xFF;
    float edgeW = hl ? 2.0f : 1.0f;
    int mix = LV_MIN(256, fog * 256 / FOG_MIX);   // how much of the blurred picture, the rest is the sharp one
    static int32_t row[QW + 1][3];   // the blurred picture on this line, 8 more bits
    for (int y = LV_MAX(0, -y0); y < h && y0 + y < H; y++) {
        int py = y0 + y;
        // Between two lines of the small blurred picture, with the glass's dark tint, plus a white shine:
        // 10% at the top, 3% below (less with less fog)
        int fy = LV_CLAMP(0, py * 2 - (Q - 1), (QH - 1) * 2 * Q), y1 = fy / (2 * Q), ty = fy % (2 * Q);
        int y2 = LV_MIN(y1 + 1, QH - 1);
        int shine = (26 - 18 * y / h) * fog / 100;
        for (int q = 0; q < QW; q++) {
            for (int c = 0; c < 3; c++) {
                int v = (frost[y1 * QW + q][c] * (2 * Q - ty) + frost[y2 * QW + q][c] * ty) * (256 / (2 * Q));
                v = (v * (256 - tint) >> 8) + TINT[c] * tint;
                row[q][c] = v + (((255 << 8) - v) >> 8) * shine;
            }
        }
        memcpy(row[QW], row[QW - 1], sizeof(row[0]));
        uint16_t *out = page[cur] + py * W;
        const uint8_t *bay = BAYER[py & 3];
        const uint16_t *in = wall + py * W;
        bool plain = !mix && !tint;   // the wallpaper as it is: it has its own dither
        bool cornerRow = y < r || y >= h - r;
        int edgeA = hl ? 256 : y < 14 ? 107 - 46 * y / 14 : 61;   // the edge catches light at the top
        for (int x = LV_MAX(0, -x0); x < w && x0 + x < W; x++) {
            int px = x0 + x;
            int fx = LV_CLAMP(0, px * 2 - (Q - 1), (QW - 1) * 2 * Q), q = fx / (2 * Q), tx = fx % (2 * Q);
            const int32_t *a = row[q], *b = row[q + 1];
            int cr = (a[0] * (2 * Q - tx) + b[0] * tx) >> 11;   // 8 = 2 * Q: 3 bits, and the 8 above
            int cg = (a[1] * (2 * Q - tx) + b[1] * tx) >> 11;
            int cb = (a[2] * (2 * Q - tx) + b[2] * tx) >> 11;
            if (mix < 256) {
                int s[3];
                unpack(in[px], s[0], s[1], s[2]);
                for (int &v : s) {
                    v = (v * (256 - tint) + TINT[&v - s] * tint) >> 8;
                    v += (255 - v) * shine >> 8;
                }
                cr = s[0] + ((cr - s[0]) * mix >> 8);
                cg = s[1] + ((cg - s[1]) * mix >> 8);
                cb = s[2] + ((cb - s[2]) * mix >> 8);
            }
            int cover = 256, edge;
            if (cornerRow && (x < r || x >= w - r)) {
                float dx = x < r ? r - x - 0.5f : x - (w - r) + 0.5f, dy = y < r ? r - y - 0.5f : y - (h - r) + 0.5f;
                float d = sqrtf(dx * dx + dy * dy);
                cover = (int)(LV_CLAMP(0.0f, r - d + 0.5f, 1.0f) * 256);
                if (!cover) continue;
                edge = (int)(LV_CLAMP(0.0f, d - (r - edgeW) + 0.5f, 1.0f) * edgeA);
            } else {
                int side = LV_MIN(LV_MIN(x, w - 1 - x), LV_MIN(y, h - 1 - y));
                edge = side < (int)edgeW ? edgeA : 0;
            }
            if (edge) {
                cr += ((hl ? ar : 255) - cr) * edge >> 8;
                cg += ((hl ? ag : 255) - cg) * edge >> 8;
                cb += ((hl ? ab : 255) - cb) * edge >> 8;
            }
            if (cover < 256) {
                int ur, ug, ub;
                unpack(out[px], ur, ug, ub);
                cr = ur + ((cr - ur) * cover >> 8);
                cg = ug + ((cg - ug) * cover >> 8);
                cb = ub + ((cb - ub) * cover >> 8);
            }
            out[px] = pack(cr, cg, cb, plain ? 0 : bay[px & 3]);
        }
    }
}
