#include "icons.h"
#include <Arduino.h>
#include <map>
#include <string>
// lodepng ships inside LVGL (LV_USE_LODEPNG); its header doesn't mix with C++, so declare the one call we use
extern "C" unsigned lodepng_decode32(unsigned char **out, unsigned *w, unsigned *h, const unsigned char *in, size_t insize);
#include "app_config.h"
#include "../hal/sd_card.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

// .icn header: "ICN1", width u16, height u16, format u8 (0 = RGB565, 1 = RGB565 + alpha), 3 pad bytes
struct __attribute__((packed)) IcnHeader {
    char magic[4];
    uint16_t w, h;
    uint8_t fmt;
    uint8_t pad[3];
};

static std::map<std::string, lv_image_dsc_t *> cache;
static lv_image_dsc_t *fallback[2];

static void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

static lv_image_dsc_t *makeDsc(uint16_t w, uint16_t h, bool alpha, uint8_t *data) {
    auto *d = (lv_image_dsc_t *)psram(sizeof(lv_image_dsc_t));
    memset(d, 0, sizeof(*d));
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * 2;   // colour plane; the alpha plane follows with stride w
    d->data_size = (uint32_t)w * h * (alpha ? 3 : 2);
    d->data = data;
    return d;
}

static inline uint16_t to565(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static void dim565(uint16_t *px, size_t n, uint8_t k) {
    for (size_t i = 0; i < n; i++) {
        uint16_t c = px[i];
        uint16_t r = ((c >> 11) * k) >> 8, g = (((c >> 5) & 0x3F) * k) >> 8, b = ((c & 0x1F) * k) >> 8;
        px[i] = (r << 11) | (g << 5) | b;
    }
}

// Is (x, y) inside a rounded rectangle from (x0, y0) to (x1, y1) with corner radius r?
static bool inRoundRect(int x, int y, int x0, int y0, int x1, int y1, int r) {
    if (x < x0 || x > x1 || y < y0 || y > y1) return false;
    int cx = x < x0 + r ? x0 + r : (x > x1 - r ? x1 - r : x);
    int cy = y < y0 + r ? y0 + r : (y > y1 - r ? y1 - r : y);
    int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

// Built-in fallback: a muted rounded-square outline with a cross, so a missing icon is obvious but tidy.
static lv_image_dsc_t *makeFallback(int s) {
    uint8_t *data = (uint8_t *)psram(s * s * 3);
    uint16_t *rgb = (uint16_t *)data;
    uint8_t *a = data + s * s * 2;
    uint16_t col = to565((THEME_MUTED >> 16) & 0xFF, (THEME_MUTED >> 8) & 0xFF, THEME_MUTED & 0xFF);
    int r = s / 5, t = s >= 48 ? 3 : 2, m = s / 3;
    for (int y = 0; y < s; y++) {
        for (int x = 0; x < s; x++) {
            bool outer = inRoundRect(x, y, 0, 0, s - 1, s - 1, r);
            bool inner = inRoundRect(x, y, t, t, s - 1 - t, s - 1 - t, r - t);
            bool cross = x >= m && x < s - m && y >= m && y < s - m &&
                         (abs(x - y) < t || abs(x - (s - 1 - y)) < t);
            rgb[y * s + x] = col;
            a[y * s + x] = ((outer && !inner) || cross) ? 255 : 0;
        }
    }
    return makeDsc(s, s, true, data);
}

static lv_image_dsc_t *loadIcn(const char *path, uint8_t dim) {
    size_t size;
    uint8_t *file = sdReadFile(path, size);
    if (!file) return nullptr;
    auto *h = (IcnHeader *)file;
    bool alpha = h->fmt == 1;
    size_t px = (size_t)h->w * h->h;
    if (size < sizeof(IcnHeader) || memcmp(h->magic, "ICN1", 4) != 0 || size != sizeof(IcnHeader) + px * (alpha ? 3 : 2)) {
        Serial.printf("icons: %s is not a valid .icn file\n", path);
        heap_caps_free(file);
        return nullptr;
    }
    // Keep the file buffer and point the image at the pixels after the header
    uint8_t *data = file + sizeof(IcnHeader);
    if (dim < 255) dim565((uint16_t *)data, px, dim);
    return makeDsc(h->w, h->h, alpha, data);
}

static lv_image_dsc_t *loadPng(const char *path, uint8_t dim) {
    size_t size;
    uint8_t *file = sdReadFile(path, size);
    if (!file) return nullptr;
    unsigned char *rgba = nullptr;
    unsigned w = 0, h = 0;
    unsigned err = lodepng_decode32(&rgba, &w, &h, file, size);
    heap_caps_free(file);
    if (err || !rgba) {
        Serial.printf("icons: %s failed to decode (%u)\n", path, err);
        return nullptr;
    }
    size_t px = (size_t)w * h;
    uint8_t *data = (uint8_t *)psram(px * 3);
    uint16_t *rgb = (uint16_t *)data;
    uint8_t *a = data + px * 2;
    for (size_t i = 0; i < px; i++) {
        rgb[i] = to565(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]);
        a[i] = rgba[i * 4 + 3];
    }
    lv_free(rgba);
    if (dim < 255) dim565(rgb, px, dim);
    return makeDsc(w, h, true, data);
}

static lv_image_dsc_t *loadAny(const std::string &base, uint8_t dim) {
    lv_image_dsc_t *d = loadIcn((base + ".icn").c_str(), dim);
    if (!d) d = loadPng((base + ".png").c_str(), dim);
    return d;
}

void iconsBegin() {
    fallback[0] = makeFallback(32);
    fallback[1] = makeFallback(48);
}

const lv_image_dsc_t *iconGet(const char *name, IconSize size) {
    std::string key = "/icons/" + std::to_string((int)size) + "/" + name;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    lv_image_dsc_t *d = loadAny(key, 255);
    if (!d) {
        Serial.printf("icons: %s missing, using fallback\n", key.c_str());
        d = fallback[size == ICON_32 ? 0 : 1];
    }
    cache[key] = d;   // cache misses too, so the SD isn't searched again
    return d;
}

const lv_image_dsc_t *backgroundGet(const char *name) {
    std::string key = std::string("/bg/") + name;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    lv_image_dsc_t *d = loadAny(key, BG_DIM);
    cache[key] = d;
    return d;
}
