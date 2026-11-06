#!/usr/bin/env python3
"""Draw the weather icons and write them as LVGL A8 (alpha-only) images.

    pip install pillow
    python tools/make_weather_icons.py

Each icon has two layers: "main" is tinted with the theme's text colour, and "acc"
with a fixed accent (amber sun, blue water), so icons follow every theme. Shapes are
drawn at 4x on a 24-unit grid, matching the design canvas, then scaled down.
"""
import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "ui")
SIZES = [56, 40, 32]
SS = 4   # supersampling
KINDS = ["sunny", "night", "partly", "cloudy", "drizzle", "rain", "storm", "snow", "fog"]


class Pen:
    def __init__(self, size):
        self.px = size * SS
        self.k = self.px / 24.0
        self.sw = (1.5 if size >= 40 else 1.75) * self.k

    def layer(self):
        return Image.new("L", (self.px, self.px), 0)

    def p(self, x, y):
        return (x * self.k, y * self.k)

    def line(self, img, pts, w=None):
        w = w or self.sw
        d = ImageDraw.Draw(img)
        pts = [self.p(*q) for q in pts]
        d.line(pts, fill=255, width=max(1, round(w)))
        for x, y in (pts[0], pts[-1]):   # round caps
            d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=255)

    def outline(self, mask):
        size = max(3, round(self.sw) * 2 + 1)
        inner = mask.filter(ImageFilter.MinFilter(size if size % 2 else size + 1))
        return ImageChops.subtract(mask, inner)

    def dilate(self, mask, units):
        size = max(3, round(units * self.k) * 2 + 1)
        return mask.filter(ImageFilter.MaxFilter(size))


def cloud_mask(pen, dx=0.0, dy=0.0, s=1.0):
    m = pen.layer()
    d = ImageDraw.Draw(m)

    def c(x, y, r):
        x, y, r = (x * s + dx) * pen.k, (y * s + dy) * pen.k, r * s * pen.k
        d.ellipse((x - r, y - r, x + r, y + r), fill=255)

    c(7.5, 14.5, 3.6)
    c(12.5, 11.0, 5.4)
    c(17.0, 14.0, 4.0)
    x0, y0, x1, y1 = [(v * s + o) * pen.k for v, o in ((7.5, dx), (14.5, dy), (17.0, dx), (18.0, dy))]
    d.rectangle((x0, y0, x1, y1), fill=255)
    return m


def sun(pen, img, cx, cy, r, ray_in, ray_out, rays=8, start=0):
    d = ImageDraw.Draw(img)
    x, y, rr = cx * pen.k, cy * pen.k, r * pen.k
    d.ellipse((x - rr, y - rr, x + rr, y + rr), outline=255, width=round(pen.sw))
    for i in range(rays):
        a = math.radians(start + i * 360 / rays)
        pen.line(img, [(cx + math.cos(a) * ray_in, cy + math.sin(a) * ray_in), (cx + math.cos(a) * ray_out, cy + math.sin(a) * ray_out)])


def draw(kind, size):
    pen = Pen(size)
    main, acc = pen.layer(), pen.layer()
    up = -3.0   # clouds with something falling out of them sit higher
    if kind == "sunny":
        sun(pen, acc, 12, 12, 4.5, 7.2, 10.2)
    elif kind == "night":
        m = pen.layer()
        d = ImageDraw.Draw(m)
        k = pen.k
        d.ellipse(((12 - 8) * k, (12 - 8) * k, (12 + 8) * k, (12 + 8) * k), fill=255)
        d.ellipse(((16.5 - 7) * k, (7.5 - 7) * k, (16.5 + 7) * k, (7.5 + 7) * k), fill=0)
        main = pen.outline(m)
        pen.line(main, [(19, 3), (19, 7)])
        pen.line(main, [(17, 5), (21, 5)])
    elif kind == "partly":
        sun(pen, acc, 8.5, 8.5, 3.5, 5.5, 7.6, rays=5, start=180)
        cm = cloud_mask(pen, 3.0, 3.0, 0.82)
        acc = ImageChops.subtract(acc, pen.dilate(cm, 1.2))
        main = pen.outline(cm)
    elif kind == "cloudy":
        main = pen.outline(cloud_mask(pen))
    else:
        main = pen.outline(cloud_mask(pen, 0, up))
        if kind == "drizzle":
            for x, y in ((8, 18.5), (12, 18.5), (16, 18.5), (10, 21.5), (14, 21.5)):
                pen.line(acc, [(x, y), (x, y + 0.9)])
        elif kind == "rain":
            for x in (8.5, 12.5, 16.5):
                pen.line(acc, [(x, 17.5), (x - 1.2, 21.5)])
        elif kind == "storm":
            d = ImageDraw.Draw(acc)
            d.polygon([pen.p(13.2, 14.5), pen.p(9.5, 19.2), pen.p(12.2, 19.2), pen.p(10.8, 23.2), pen.p(15, 17.6), pen.p(12.3, 17.6), pen.p(14.2, 14.5)], fill=255)
        elif kind == "snow":
            d = ImageDraw.Draw(main)
            r = pen.sw * 0.9
            for x, y in ((8, 18.5), (12, 18.5), (16, 18.5), (10, 21.5), (14, 21.5)):
                cx, cy = pen.p(x, y)
                d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
        elif kind == "fog":
            pen.line(main, [(3, 18), (21, 18)])
            pen.line(main, [(6, 21.5), (18, 21.5)])
    out = []
    for img in (main, acc):
        small = img.resize((size, size), Image.LANCZOS)
        out.append(small if small.getbbox() else None)
    return out


def draw_extra(kind, size):
    """Single-layer forecast icons: sunrise, sunset, leaf (air quality)."""
    pen = Pen(size)
    img = pen.layer()
    d = ImageDraw.Draw(img)
    k = pen.k
    if kind in ("sunrise", "sunset"):
        pen.line(img, [(2, 19), (22, 19)])
        r = 5 * k
        d.arc((12 * k - r, 19 * k - r, 12 * k + r, 19 * k + r), 180, 360, fill=255, width=round(pen.sw))
        for a in (200, 240, 300, 340):
            a = math.radians(a)
            pen.line(img, [(12 + math.cos(a) * 7.2, 19 + math.sin(a) * 7.2), (12 + math.cos(a) * 9.2, 19 + math.sin(a) * 9.2)])
        if kind == "sunrise":
            pen.line(img, [(12, 9), (12, 2)])
            pen.line(img, [(9, 5), (12, 2), (15, 5)])
        else:
            pen.line(img, [(12, 2), (12, 9)])
            pen.line(img, [(9, 6), (12, 9), (15, 6)])
    elif kind == "leaf":
        m = pen.layer()
        dm = ImageDraw.Draw(m)
        a = pen.layer()
        ImageDraw.Draw(a).ellipse((1 * k, 3 * k, 25 * k, 27 * k), fill=255)
        b = pen.layer()
        ImageDraw.Draw(b).ellipse((-3 * k, -3 * k, 21 * k, 21 * k), fill=255)
        m = ImageChops.multiply(a, b)
        img = pen.outline(m)
        pen.line(img, [(4, 20), (16, 8)])
    return img.resize((size, size), Image.LANCZOS)


EXTRAS = ["sunrise", "sunset", "leaf"]


def c_array(name, img):
    data = img.tobytes()
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    w, h = img.size
    return (f"static const uint8_t {name}_map[] = {{\n" + "\n".join("    " + r + "," for r in rows) + "\n};\n"
            f"static const lv_image_dsc_t {name} = {{\n"
            f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .flags = 0, .w = {w}, .h = {h}, .stride = {w}}},\n"
            f"    .data_size = {len(data)},\n    .data = {name}_map,\n}};\n")


def main():
    parts, rows = [], []
    for kind in KINDS:
        refs = []
        for size in SIZES:
            main_img, acc_img = draw(kind, size)
            for layer, img in (("main", main_img), ("acc", acc_img)):
                if img is None:
                    refs.append("NULL")
                else:
                    name = f"wx_{kind}_{size}_{layer}"
                    parts.append(c_array(name, img))
                    refs.append("&" + name)
        rows.append("    {" + ", ".join(refs) + "},   // " + kind)
    for kind in EXTRAS:
        parts.append(c_array(f"fc_{kind}_24", draw_extra(kind, 24)))
    rows_x = ",\n".join(f"    &fc_{k}_24" for k in EXTRAS)
    src = ("// Generated by tools/make_weather_icons.py. Do not edit.\n#include \"weather_icons.h\"\n\n" + "\n".join(parts) +
           "\nconst wx_icon_t WX_ICONS[WX_ICON_COUNT] = {\n" + "\n".join(rows) + "\n};\n"
           "\nconst lv_image_dsc_t *const FC_ICONS[FC_ICON_COUNT] = {\n" + rows_x + "\n};\n")
    with open(os.path.join(OUT, "weather_icons.c"), "w", newline="\n") as f:
        f.write(src)
    hdr = f"""// Generated by tools/make_weather_icons.py. Do not edit.
// Order matches WeatherKind in src/net/weather.h. Layers are A8: tint "main" with the
// theme's text colour and "acc" with the accent; either may be NULL.
#pragma once
#include <lvgl.h>

#ifdef __cplusplus
extern "C" {{
#endif

#define WX_ICON_COUNT {len(KINDS)}

typedef struct {{
    const lv_image_dsc_t *main56, *acc56, *main40, *acc40, *main32, *acc32;
}} wx_icon_t;

extern const wx_icon_t WX_ICONS[WX_ICON_COUNT];

// Forecast extras, 24 px, one layer: tint with the muted text colour
enum {{ FC_SUNRISE, FC_SUNSET, FC_LEAF, FC_ICON_COUNT }};
extern const lv_image_dsc_t *const FC_ICONS[FC_ICON_COUNT];

#ifdef __cplusplus
}}
#endif
"""
    with open(os.path.join(OUT, "weather_icons.h"), "w", newline="\n") as f:
        f.write(hdr)
    print(f"{len(KINDS)} icons at {SIZES} px")
    # A preview sheet to check the drawings without flashing
    sheet = Image.new("RGB", (len(KINDS) * 64, 64), (26, 31, 39))
    for i, kind in enumerate(KINDS):
        m, a = draw(kind, 56)
        for img, col in ((m, (232, 234, 238)), (a, (242, 181, 68) if kind in ("sunny", "partly", "storm") else (46, 155, 232))):
            if img is not None:
                sheet.paste(Image.new("RGB", img.size, col), (i * 64 + 4, 4), img)
    ex = Image.new("RGB", (len(EXTRAS) * 64, 64), (26, 31, 39))
    for j, kind in enumerate(EXTRAS):
        img = draw_extra(kind, 24).resize((48, 48), Image.NEAREST)
        ex.paste(Image.new("RGB", img.size, (232, 234, 238)), (j * 64 + 8, 8), img)
    ex.save(os.path.join(ROOT, "tools", "forecast_icons_preview.png"))
    sheet.save(os.path.join(ROOT, "tools", "weather_icons_preview.png"))


if __name__ == "__main__":
    main()
