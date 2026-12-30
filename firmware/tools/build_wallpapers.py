"""Draws the five built-in wallpapers of the Frosted glass theme.

Writes src/ui/wallpapers.bin (five 480x320 RGB565 little-endian pictures, put into the firmware by
platformio.ini) and the PC app's copies in ../pc-app/streamdeck_companion/ui/wallpapers/*.jpg.
The order must match BUILTIN in src/ui/glass.cpp. Needs numpy and Pillow.
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H, S = 480, 320, 3   # drawn S times larger, then shrunk, for smooth edges
Y, X = np.mgrid[0:H * S, 0:W * S].astype(np.float64) / S + 0.5 / S


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], float)


def gradient(box, stops, x2=0.0, y2=1.0):
    """An SVG linear gradient over a shape's box (x0, y0, x1, y1), its colours evenly spaced."""
    x0, y0, x1, y1 = box
    u, v = (X - x0) / (x1 - x0), (Y - y0) / (y1 - y0)
    t = np.clip((u * x2 + v * y2) / (x2 * x2 + y2 * y2), 0, 1) * (len(stops) - 1)
    ks = range(len(stops))
    return np.stack([np.interp(t, ks, [rgb(s)[c] for s in stops]) for c in range(3)], -1)


def mask(points):
    m = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(m).polygon([(x * S, y * S) for x, y in points], fill=255)
    return np.asarray(m, float)[..., None] / 255


def fill(img, points, stops, x2=0.0, y2=1.0):
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    m = mask(points)
    return img * (1 - m) + gradient((min(xs), min(ys), max(xs), max(ys)), stops, x2, y2) * m


def bezier(p0, p1, p2, p3, n=60):
    out = []
    for i in range(n + 1):
        t = i / n
        a, b, c, d = (1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3
        out.append((a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0], a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]))
    return out


def disc(img, cx, cy, r, color, a=1.0):
    m = np.clip((r - np.hypot(X - cx, Y - cy)) * S + 0.5, 0, 1)[..., None] * a
    return img * (1 - m) + rgb(color) * m


def soft():
    img = np.ones((H * S, W * S, 3)) * rgb("#0D1228")
    for rx, ry, cx, cy, c, a in ((320, 240, .60, 1.08, (16, 120, 132), .85), (260, 240, .92, .18, (128, 66, 190), .75),
                                 (260, 220, .12, .10, (58, 104, 214), .85)):
        m = np.clip(1 - np.hypot((X - cx * W) / rx, (Y - cy * H) / ry), 0, 1)[..., None] * a
        img = img * (1 - m) + np.array(c, float) * m
    return img


def ridge(base, amp, seed, rough):
    rnd = random.Random(seed)
    ws = [(amp / (k + 1) ** 1.1, rough * (k + 1) * rnd.uniform(.8, 1.3), rnd.uniform(0, 6.28)) for k in range(5)]
    return [(-8, 340)] + [(x, base + sum(a * math.sin(x / 480 * 6.28 * f + p) for a, f, p in ws)) for x in range(-8, 492, 6)] + [(492, 340)]


def mountains():
    img = gradient((0, 0, W, H), ["#1B1E4B", "#59407F", "#B4617F", "#E08A72"])
    img = disc(img, 436, 50, 18, "#FFE3C2")
    for i, (base, amp, c) in enumerate([(176, 26, "#6B4C80"), (212, 26, "#4A3A70"), (250, 22, "#2E2A58"), (286, 16, "#191B3C")]):
        img = fill(img, ridge(base, amp, 11 + i * 3, 1.1 + i * .35), [c, c])
    return img


def waves():
    img = gradient((0, 0, W, H), ["#071B33", "#0A2E4E"])
    for i, (a, c) in enumerate([("#0F4C75", "#0B3557"), ("#1268A0", "#0C4069"), ("#0F8A9D", "#0B4B66"), ("#0B6A86", "#082F4B"), ("#0A3B5E", "#06203A")]):
        y = 60 + i * 52
        img = fill(img, bezier((-10, y + 30), (80, y - 50), (170, y + 70), (260, y + 20)) +
                   bezier((260, y + 20), (350, y - 30), (420, y - 40), (490, y + 10)) + [(490, 330), (-10, 330)], [a, c])
    return img


def lights():
    rnd = random.Random(8)
    img = gradient((0, 0, W, H), ["#0B1024", "#1A1730", "#2C1B2E"])
    for _ in range(46):
        x, y, r = rnd.uniform(0, 480), 320 - abs(rnd.gauss(0, 130)), rnd.uniform(7, 24)
        c = rnd.choice(["#FFB066", "#FF8A5C", "#FFD08A", "#6AA8FF", "#E06A9A"])
        img = disc(img, round(x), round(y), round(r), c, rnd.uniform(.14, .42))
    return img


def folds():
    img = gradient((0, 0, W, H), ["#171A20", "#0E1014"], x2=1)
    for i in range(7):
        x = -140 + i * 92
        img = fill(img, bezier((x, -10), (x + 120, 90), (x + 10, 210), (x + 130, 330)) +
                   bezier((x + 240, 330), (x + 110, 210), (x + 220, 90), (x + 100, -10)),
                   ["#3E4654" if i % 2 else "#343B47", "#14171C"], x2=1, y2=.25)
    return img


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0


def to565(img):
    """With an ordered dither: without it the gradients show steps on the deck's 65,536 colours."""
    d = np.tile(BAYER, (H // 4, W // 4))
    r = np.clip(np.floor(img[..., 0] / 255 * 31 + d), 0, 31).astype(np.uint16)
    g = np.clip(np.floor(img[..., 1] / 255 * 63 + d), 0, 63).astype(np.uint16)
    b = np.clip(np.floor(img[..., 2] / 255 * 31 + d), 0, 31).astype(np.uint16)
    return (r << 11 | g << 5 | b).astype("<u2").tobytes()


if __name__ == "__main__":
    ui = os.path.join(os.path.dirname(ROOT), "pc-app", "streamdeck_companion", "ui", "wallpapers")
    os.makedirs(ui, exist_ok=True)
    out = b""
    for f in (soft, mountains, waves, lights, folds):
        small = f().reshape(H, S, W, S, 3).mean((1, 3))
        Image.fromarray(np.clip(small + .5, 0, 255).astype(np.uint8)).save(os.path.join(ui, f.__name__ + ".jpg"), quality=92)
        out += to565(small)
    open(os.path.join(ROOT, "src", "ui", "wallpapers.bin"), "wb").write(out)
    print(len(out), "bytes")
