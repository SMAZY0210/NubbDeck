#!/usr/bin/env python3
"""Convert PNG/JPG images to the deck's .icn format (raw RGB565 + optional alpha).

.icn layout (little-endian):
    "ICN1" | width u16 | height u16 | format u8 (0 = RGB565, 1 = RGB565 + alpha) | 3 pad bytes
    RGB565 pixels (w * h * 2 bytes), then alpha (w * h bytes) if format is 1

Examples:
    python png2icon.py icons/*.png --size 48 --out ../sdcard/icons/48
    python png2icon.py wallpaper.jpg --bg --out ../sdcard/bg --name home

Needs Pillow:  pip install pillow
"""
import argparse
import pathlib
import struct
import sys

from PIL import Image


def to_icn(img: Image.Image, alpha: bool) -> bytes:
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
    rgb = bytearray()
    a = bytearray()
    for y in range(h):
        for x in range(w):
            r, g, b, al = px[x, y]
            rgb += struct.pack("<H", ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
            a.append(al)
    header = b"ICN1" + struct.pack("<HHB3x", w, h, 1 if alpha else 0)
    return header + bytes(rgb) + (bytes(a) if alpha else b"")


def fit(img: Image.Image, w: int, h: int, cover: bool) -> Image.Image:
    """Scale to w x h. cover=True crops to fill (backgrounds); False pads (icons)."""
    src = img.convert("RGBA")
    scale = (max if cover else min)(w / src.width, h / src.height)
    src = src.resize((max(1, round(src.width * scale)), max(1, round(src.height * scale))), Image.LANCZOS)
    canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0 if not cover else 255))
    canvas.paste(src, ((w - src.width) // 2, (h - src.height) // 2), src)
    return canvas


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("images", nargs="+", type=pathlib.Path)
    ap.add_argument("--out", type=pathlib.Path, required=True, help="output folder")
    ap.add_argument("--size", type=int, choices=(32, 48), default=48, help="icon size in px")
    ap.add_argument("--bg", action="store_true", help="make a 480x320 background (no alpha)")
    ap.add_argument("--name", help="output name (single image only), without extension")
    args = ap.parse_args()

    if args.name and len(args.images) != 1:
        ap.error("--name only works with one image")
    args.out.mkdir(parents=True, exist_ok=True)

    for path in args.images:
        img = Image.open(path)
        if args.bg:
            data = to_icn(fit(img, 480, 320, cover=True), alpha=False)
        else:
            data = to_icn(fit(img, args.size, args.size, cover=False), alpha=True)
        name = (args.name or path.stem).lower()
        dest = args.out / f"{name}.icn"
        dest.write_bytes(data)
        print(f"{path} -> {dest} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
