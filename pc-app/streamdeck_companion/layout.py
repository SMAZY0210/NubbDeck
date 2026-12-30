"""The deck's page layouts: which blocks are where (the deck's side is firmware/src/ui/layout.cpp).

A page is a 6 x 4 grid. "clock:0,0,4,2;weather:4,0,2,2" is block:column,row,width,height; "-" is
an empty page. Settings is a list of row names in their order on screen.
"""
COLS, ROWS = 6, 4
PAGES = ["home", "monitor", "sounds", "timer"]

# name -> sizes the deck can draw it at; the first is the size it's added at (the same sizes as KINDS in layout.cpp)
BLOCKS = {
    "clock": {"name": "Clock", "sizes": [[3, 2], [4, 2], [6, 2]], "note": "6×2 also shows the seconds"},
    "weather": {"name": "Weather", "sizes": [[2, 2], [3, 2]], "note": "A press on Knob 4 or a tap opens the forecast"},
    "notes": {"name": "Notifications", "sizes": [[3, 2], [3, 1], [6, 2]], "note": "3×1 shows the newest one, the others two"},
    "cal": {"name": "Calendar", "sizes": [[3, 2], [3, 1], [6, 2]], "note": "The next event"},
    "song": {"name": "Song", "sizes": [[3, 1], [6, 1]], "note": "6×1 has all three music buttons"},
    "cpu": {"name": "CPU", "sizes": [[2, 3], [2, 2]], "note": "2×3 also shows clock and power"},
    "gpu": {"name": "GPU", "sizes": [[2, 3], [2, 2]], "note": "2×3 also shows clock, power and VRAM"},
    "ram": {"name": "RAM", "sizes": [[2, 3], [2, 2]], "note": "2×3 also shows speed, in use and free"},
    "net": {"name": "Network", "sizes": [[3, 1], [3, 2]], "note": "Download and upload speed"},
    "fps": {"name": "Frame rate", "sizes": [[3, 1], [3, 2]], "note": "3×2 also shows the 1% low and frame time"},
    "sounds": {"name": "Sound tiles", "sizes": [[6, 2], [6, 3], [6, 4]], "note": "6×2 has small tiles, 6×3 and 6×4 big ones"},
    "timer": {"name": "Timer", "sizes": [[3, 1], [3, 2], [6, 3]], "note": "6×3 is the full timer; the small ones open the Timer page"},
    "tbtns": {"name": "Timer buttons", "sizes": [[6, 1], [6, 2]], "note": "Start, Reset and the lengths"},
}
DEFAULTS = {
    "home": "clock:0,0,4,2;weather:4,0,2,2;notes:0,2,3,2;cal:3,2,3,2",
    "monitor": "cpu:0,0,2,3;gpu:2,0,2,3;ram:4,0,2,3;net:0,3,3,1;fps:3,3,3,1",
    "sounds": "song:0,0,6,1;sounds:0,1,6,3",
    "timer": "timer:0,0,6,3;tbtns:0,3,6,1",
}
SETTINGS = [("theme", "Theme"), ("font", "Font"), ("wallpaper", "Wallpaper"), ("opacity", "Card opacity"), ("fog", "Fog"), ("clockafter", "Clock after"), ("robot", "Robot face"), ("sleep", "Night sleep"),
            ("lockclocks", "Lock screen clocks"), ("calendar", "Calendar"), ("notes", "Notifications"), ("world", "World clocks"),
            ("keys", "Keys"), ("sched", "Scheduled keys"), ("remind", "Reminders"), ("bluetooth", "Bluetooth"), ("pair", "Pair Bluetooth"), ("wifi", "Wi-Fi"),
            ("region", "Region"), ("unit", "Temperature"), ("remote", "From anywhere"), ("touch", "Touch"), ("about", "About")]


def parse(text):
    """"clock:0,0,4,2;..." -> [{k, c, r, w, h}], or None if it isn't a layout the deck would take."""
    if text == "-":
        return []
    out, used, kinds = [], set(), set()
    for part in str(text or "").split(";"):
        kind, _, nums = part.partition(":")
        try:
            c, r, w, h = (int(n) for n in nums.split(","))
        except ValueError:
            return None
        if kind not in BLOCKS or kind in kinds or [w, h] not in BLOCKS[kind]["sizes"]:
            return None
        if c < 0 or r < 0 or c + w > COLS or r + h > ROWS:
            return None
        cells = {(x, y) for x in range(c, c + w) for y in range(r, r + h)}
        if cells & used:
            return None
        used |= cells
        kinds.add(kind)
        out.append({"k": kind, "c": c, "r": r, "w": w, "h": h})
    return out


def text(blocks):
    """The other way round, in reading order."""
    return ";".join("{k}:{c},{r},{w},{h}".format(**b) for b in sorted(blocks, key=lambda b: (b["r"], b["c"]))) or "-"


def settings_order(names):
    """Every row once, in the order named; one not named goes after the row it normally follows (as the deck does)."""
    ids = [i for i, _ in SETTINGS]
    out = [n for n in dict.fromkeys(names) if n in ids]
    for k, i in enumerate(ids):
        if i not in out:
            out.insert(out.index(ids[k - 1]) + 1 if k else 0, i)
    return out
