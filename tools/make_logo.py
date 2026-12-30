"""Draws the app's logo (canvas: "Logo: A and C in six colour sets", A in cream and amber) into
companion/streamdeck_companion/ui: logo.ico for the window and taskbar, logo.png and logo_off.png
for the tray (deck connected or not). The page has its own copy as SVG (index.html, #logo).
Needs Pillow: companion/.venv/Scripts/python.exe tools/make_logo.py"""
import os

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "companion", "streamdeck_companion", "ui")
UP = 16   # drawn this much bigger, then shrunk: smooth edges
CREAM, DARK, AMBER = "#EADFC8", "#22201D", "#FFA53A"
GREY, DARK_OFF, KEYS_OFF = "#8B929C", "#23272D", "#4A515B"


def logo(size, on=True):
    img = Image.new("RGBA", (64 * UP, 64 * UP), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def r(x, y, w, h, rx, c):
        d.rounded_rectangle((x * UP, y * UP, (x + w) * UP - 1, (y + h) * UP - 1), radius=rx * UP, fill=c)
    r(0, 0, 64, 64, 15, CREAM if on else GREY)
    r(9, 10, 46, 27, 8, DARK if on else DARK_OFF)
    for x in (20, 36):   # the eyes; closed when the deck isn't there
        if on:
            r(x, 16, 8, 15, 4, AMBER)
        else:
            r(x - 1, 23, 10, 4, 2, GREY)
    for x in (9, 26, 43):
        r(x, 43, 12, 11, 3.5, DARK if on else KEYS_OFF)
    return img.resize((size, size), Image.LANCZOS)


if __name__ == "__main__":
    sizes = (256, 128, 64, 48, 40, 32, 24, 20, 16)
    imgs = [logo(s) for s in sizes]
    imgs[0].save(os.path.join(OUT, "logo.ico"), sizes=[(s, s) for s in sizes], append_images=imgs[1:])
    logo(64).save(os.path.join(OUT, "logo.png"))
    logo(64, on=False).save(os.path.join(OUT, "logo_off.png"))
