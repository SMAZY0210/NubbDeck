"""The app's logo: two shapes in six colours, for the tray and window (Pillow) and the page (SVG).

Both are drawn from the same list of parts, on a 64 x 64 grid. Design: the companion canvas,
"Logo: A and C in six colour sets".
"""
import math

SHAPES = {"deck": "Little deck", "knob": "Knob"}
# name, tile (two colours: a blend from the top left), screen, eyes and keys of the deck, ring and eyes of the knob
COLOURS = {
    "cream": ("Cream", ("#EADFC8",), "#22201D", "#FFA53A", "#22201D", "#22201D", "#D96A00"),
    "dusk": ("Dusk", ("#4A3B86",), "#191233", "#FFC59A", "#FFC59A", "#FFC59A", "#FFFFFF"),
    "sunset": ("Sunset", ("#FFB070", "#EE5F8C"), "#2C1636", "#FFD9B8", "#FFFFFF", "#FFFFFF", "#2C1636"),
    "mint": ("Mint", ("#74E8AE",), "#0F2A20", "#74E8AE", "#0F2A20", "#0F2A20", "#0F2A20"),
    "coral": ("Coral", ("#FF5C4D",), "#2E0D10", "#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF"),
    "lime": ("Lime", ("#C9F24B",), "#171A0E", "#C9F24B", "#171A0E", "#171A0E", "#171A0E"),
}
ASLEEP = ("Asleep", ("#8B929C",), "#23272D", "#8B929C", "#4A515B", "#4A515B", "#23272D")   # the deck isn't connected
DEFAULT = ("deck", "cream")
RING = (32, 32.2, 21, 6, 129.6, 410.4)   # centre, radius, thickness, from and to (degrees, clockwise from the right)


def valid(shape, colour):
    return (shape if shape in SHAPES else DEFAULT[0], colour if colour in COLOURS else DEFAULT[1])


def _parts(shape, colour, awake):
    """The tile's colours, then each part: (x, y, w, h, corner radius, colour), or ("ring", colour)."""
    _, tile, screen, eyes, keys, ring, knob_eyes = COLOURS[colour] if awake else ASLEEP
    if shape == "knob":
        face = [(x, 24, 7, 15, 3.5, knob_eyes) if awake else (x - 1, 30, 9, 4, 2, knob_eyes) for x in (22, 35)]
        return tile, [("ring", ring)] + face
    face = [(x, 16, 8, 15, 4, eyes) if awake else (x - 1, 23, 10, 4, 2, eyes) for x in (20, 36)]
    return tile, [(9, 10, 46, 27, 8, screen)] + face + [(x, 43, 12, 11, 3.5, keys) for x in (9, 26, 43)]


def svg(shape, colour, awake=True):
    """What goes inside <svg viewBox="0 0 64 64">. A blend's id is LGID: the page gives each copy its own."""
    tile, parts = _parts(shape, colour, awake)
    fill, out = tile[0], ""
    if len(tile) > 1:
        fill = "url(#LGID)"
        out = (f'<defs><linearGradient id="LGID" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{tile[0]}"/>'
               f'<stop offset="1" stop-color="{tile[1]}"/></linearGradient></defs>')
    out += f'<rect width="64" height="64" rx="15" fill="{fill}"/>'
    for p in parts:
        if p[0] == "ring":
            x, y, r, w, a, b = RING
            (x1, y1), (x2, y2) = ((x + r * math.cos(math.radians(t)), y + r * math.sin(math.radians(t))) for t in (a, b))
            out += (f'<path d="M{x1:.2f} {y1:.2f}A{r} {r} 0 1 1 {x2:.2f} {y2:.2f}" fill="none" stroke="{p[1]}" '
                    f'stroke-width="{w}" stroke-linecap="round"/>')
        else:
            out += '<rect x="{}" y="{}" width="{}" height="{}" rx="{}" fill="{}"/>'.format(*p)
    return out


def _big(shape, colour, awake):
    from PIL import Image, ImageDraw
    up = 16   # drawn this much bigger; shrinking it gives smooth edges
    n = 64 * up
    tile, parts = _parts(shape, colour, awake)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), radius=15 * up, fill=255)
    if len(tile) > 1:
        side = Image.linear_gradient("L").resize((n, n))   # dark at the top; with itself turned: from the corner
        blend = Image.blend(side, side.transpose(Image.Transpose.TRANSPOSE), 0.5)
        img = Image.composite(Image.new("RGB", (n, n), tile[1]), Image.new("RGB", (n, n), tile[0]), blend)
    else:
        img = Image.new("RGB", (n, n), tile[0])
    d = ImageDraw.Draw(img)
    for p in parts:
        if p[0] == "ring":
            x, y, r, w, a, b = *(v * up for v in RING[:4]), *RING[4:]
            out = r + w / 2
            d.arc((x - out, y - out, x + out, y + out), a, b, fill=p[1], width=round(w))
            for t in (a, b):   # round ends
                ex, ey = x + r * math.cos(math.radians(t)), y + r * math.sin(math.radians(t))
                d.ellipse((ex - w / 2, ey - w / 2, ex + w / 2, ey + w / 2), fill=p[1])
        else:
            px, py, w, h, rx, c = p
            d.rounded_rectangle((px * up, py * up, (px + w) * up - 1, (py + h) * up - 1), radius=rx * up, fill=c)
    img.putalpha(mask)
    return img


def image(shape, colour, awake=True, size=64):
    from PIL import Image
    return _big(shape, colour, awake).resize((size, size), Image.Resampling.LANCZOS)


def save_ico(path, shape, colour):
    """An icon file with every size Windows asks for (window, taskbar, Alt+Tab)."""
    from PIL import Image
    big = _big(shape, colour, True)
    imgs = [big.resize((s, s), Image.Resampling.LANCZOS) for s in (256, 128, 64, 48, 40, 32, 24, 20, 16)]
    # As bitmaps: .NET, which draws the window, shows small PNG icons in wrong colours
    imgs[0].save(path, sizes=[i.size for i in imgs], append_images=imgs[1:], bitmap_format="bmp")
