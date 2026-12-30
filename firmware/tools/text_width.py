"""How wide a string is on the deck, in each theme's font.

    python tools/text_width.py 14 "VRAM 5.2 / 12 GB" "Ryzen 7 7700"

Size is 14, 20, 28, 40, d64, d96 or d120. Reads the generated LVGL fonts in src/ui/fonts
(sparse-tiny cmaps, no kerning), so it matches what the deck draws. Characters a font lacks
(LVGL symbols, for example) count as 0 and are marked with '?'.
"""
import os
import re
import sys

FONTS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "ui", "fonts")
THEMES = ["clean", "flight", "led", "hud", "term", "race", "pixel"]


def load(path):
    s = open(path, encoding="utf-8").read()
    adv = [int(x) for x in re.findall(r"\.adv_w = (\d+)", s)]
    ul = re.search(r"unicode_list\[\] = \{([^}]*)\}", s)
    offsets = [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", ul.group(1))] if ul else []
    start = int(re.search(r"\.range_start = (\d+)", s).group(1))
    gid0 = int(re.search(r"\.glyph_id_start = (\d+)", s).group(1))
    table = {start + o: adv[gid0 + i] for i, o in enumerate(offsets)}
    return table


def width(table, text):
    w, missing = 0, False
    for ch in text:
        a = table.get(ord(ch))
        if a is None:
            missing = True
            continue
        w += a
    return (w + 8) // 16, missing


def main():
    size, texts = sys.argv[1], sys.argv[2:]
    for t in texts:
        row = []
        for th in THEMES:
            w, miss = width(load(os.path.join(FONTS, f"{th}_{size}.c")), t)
            row.append(f"{th}:{w}{'?' if miss else ''}")
        print(f"{t!r:34} " + "  ".join(row))


if __name__ == "__main__":
    main()
