import json, math, os, sys
OUT = sys.argv[1]
BG, SURF, INK, MUTED, ACC = "#0E1116", "#1A1F27", "#E8EAEE", "#7D8794", "#2E9BE8"
OK, WARN, HIGH = "#3CCB7F", "#F2B544", "#E5575B"
LINE = "#2A313B"
FONT = "font-family: Montserrat, 'Segoe UI', sans-serif; font-weight: 500; font-variant-numeric: tabular-nums"
ICONS = {
 "volume": '<path d="M11 5 6 9H2v6h4l5 4z"/><path d="M15.5 8.5a5 5 0 0 1 0 7"/><path d="M19 5a10 10 0 0 1 0 14"/>',
 "mic": '<rect x="9" y="2" width="6" height="12" rx="3"/><path d="M5 11a7 7 0 0 0 14 0"/><path d="M12 18v4"/>',
 "micoff": '<path d="M2 2l20 20"/><path d="M9 9v2a3 3 0 0 0 5 2"/><path d="M15 9V5a3 3 0 0 0-6-1"/><path d="M5 11a7 7 0 0 0 11 5.5"/><path d="M19 11a7 7 0 0 1-.5 2.5"/><path d="M12 18v4"/>',
 "sun": '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.5M17.5 17.5 19 19M5 19l1.5-1.5M17.5 6.5 19 5"/>',
 "pages": '<path d="M12 3 2 8l10 5 10-5z"/><path d="m2 13 10 5 10-5"/>',
 "scroll": '<path d="M12 3v18"/><path d="m8 7 4-4 4 4"/><path d="m8 17 4 4 4-4"/>',
 "terminal": '<rect x="2" y="4" width="20" height="16" rx="2"/><path d="m6 9 4 3-4 3"/><path d="M12 15h6"/>',
 "globe": '<circle cx="12" cy="12" r="10"/><path d="M2 12h20"/><path d="M12 2a15 15 0 0 1 0 20 15 15 0 0 1 0-20"/>',
 "mail": '<rect x="2" y="4" width="20" height="16" rx="2"/><path d="m2 7 10 7 10-7"/>',
 "music": '<path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/>',
 "folder": '<path d="M3 6a2 2 0 0 1 2-2h5l2 3h7a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>',
 "camera": '<rect x="3" y="7" width="18" height="13" rx="2"/><path d="m8 7 2-3h4l2 3"/><circle cx="12" cy="13.5" r="3.5"/>',
 "game": '<rect x="2" y="7" width="20" height="11" rx="5"/><path d="M7 11v3M5.5 12.5h3"/><path d="M16 11h.01M18 14h.01"/>',
 "lock": '<rect x="5" y="11" width="14" height="10" rx="2"/><path d="M8 11V7a4 4 0 0 1 8 0v4"/>',
 "shot": '<path d="M3 8V5a2 2 0 0 1 2-2h3M16 3h3a2 2 0 0 1 2 2v3M21 16v3a2 2 0 0 1-2 2h-3M8 21H5a2 2 0 0 1-2-2v-3"/>',
 "chat": '<path d="M21 12a8 8 0 0 1-12 7l-6 2 2-6a8 8 0 1 1 16-3z"/>',
 "play": '<path d="M6 4l14 8-14 8z"/>',
 "next": '<path d="M5 4l10 8-10 8z"/><path d="M19 5v14"/>',
 "prev": '<path d="M19 20 9 12l10-8z"/><path d="M5 19V5"/>',
 "home": '<path d="m3 11 9-8 9 8v9a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"/>',
 "gauge": '<path d="M3.5 18a10 10 0 1 1 17 0"/><path d="m12 14 4-5"/>',
 "wave": '<path d="M2 12h3l2-6 4 13 3-10 2 6 1-3h5"/>',
 "gear": '<circle cx="12" cy="12" r="3"/><circle cx="12" cy="12" r="7"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M5 19l2-2M17 7l2-2"/>',
 "wifi": '<path d="M2 9a15 15 0 0 1 20 0"/><path d="M5.5 13a10 10 0 0 1 13 0"/><path d="M9 16.5a5 5 0 0 1 6 0"/><path d="M12 20h.01"/>',
 "pc": '<rect x="2" y="4" width="20" height="13" rx="2"/><path d="M8 21h8M12 17v4"/>',
 "pcoff": '<path d="M2 2l20 20"/><path d="M6 4h14a2 2 0 0 1 2 2v9a2 2 0 0 1-1 1.7M16 17H4a2 2 0 0 1-2-2V6"/><path d="M8 21h8M12 17v4"/>',
 "alert": '<path d="M12 3 2 20h20z"/><path d="M12 10v4M12 17h.01"/>',
 "bank": '<rect x="3" y="3" width="7" height="7" rx="1"/><rect x="14" y="3" width="7" height="7" rx="1"/><rect x="3" y="14" width="7" height="7" rx="1"/><rect x="14" y="14" width="7" height="7" rx="1"/>',
 "bell": '<path d="M6 9a6 6 0 0 1 12 0c0 7 3 8 3 8H3s3-1 3-8"/><path d="M10 21h4"/>',
 "drum": '<ellipse cx="12" cy="8" rx="9" ry="4"/><path d="M3 8v8c0 2 4 4 9 4s9-2 9-4V8"/>',
 "smile": '<circle cx="12" cy="12" r="10"/><path d="M8 14a4 4 0 0 0 8 0"/><path d="M9 9h.01M15 9h.01"/>',
 "star": '<path d="m12 3 3 6 6.5 1-4.7 4.5 1.1 6.5-5.9-3-5.9 3 1.1-6.5L2.5 10 9 9z"/>',
 "flag": '<path d="M5 22V3h13l-3 5 3 5H5"/>',
 "plus": '<path d="M12 5v14M5 12h14"/>',
 "wifioff": '<path d="M2 2l20 20"/><path d="M8.5 16.5a5 5 0 0 1 7 0"/><path d="M5 12.6a10 10 0 0 1 5.2-2.4"/><path d="M19 12.6a10 10 0 0 0-2-1.4"/><path d="M2 8.8a15 15 0 0 1 4.2-2.6"/><path d="M10.7 5a15 15 0 0 1 11.3 3.8"/><path d="M12 20h.01"/>',
 "check": '<path d="m5 12 5 5 9-10"/>',
 "timer": '<circle cx="12" cy="13" r="8"/><path d="M12 9v4l2.5 2.5"/><path d="M9.5 2h5"/>',
 "pause": '<rect x="6" y="5" width="4" height="14" rx="1"/><rect x="14" y="5" width="4" height="14" rx="1"/>',
 "reset": '<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/>',
 "coffee": '<path d="M4 9h13v5a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5z"/><path d="M17 11h1.5a2.5 2.5 0 0 1 0 5H17"/><path d="M8 3v3M12 3v3"/>',
 "robot": '<rect x="4" y="7" width="16" height="12" rx="3"/><path d="M12 7V4"/><circle cx="12" cy="3" r="1"/><path d="M9 12v1M15 12v1"/>',
 "calendar": '<rect x="3" y="5" width="18" height="16" rx="2"/><path d="M3 10h18M8 3v4M16 3v4"/>',
 "sunrise": '<path d="M12 3v5M8 7l4-4 4 4"/><path d="M5 17a7 7 0 0 1 14 0"/><path d="M2 21h20"/>',
 "sunset": '<path d="M12 8V3M8 4l4 4 4-4"/><path d="M5 17a7 7 0 0 1 14 0"/><path d="M2 21h20"/>',
 "leaf": '<path d="M5 19C5 9 11 4 20 4c0 9-5 15-15 15z"/><path d="M5 19l8-8"/>',
 "hourglass": '<path d="M6 2h12M6 22h12"/><path d="M7 2v4l5 6-5 6v4M17 2v4l-5 6 5 6v4"/>',
 "bluetooth": '<path d="m7 7 10 10-5 5V2l5 5L7 17"/>',
 "chevron": '<path d="m9 6 6 6-6 6"/>',
}
# Weather icons: line work in ink, with the sun in amber and water in the accent blue
SUN_C, WATER_C = "#F2B544", "#2E9BE8"
CLOUD = '<path d="M7 19h10a4 4 0 0 0 .5-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 19z"/>'
SMALLCLOUD = '<path d="M8 20h9a3.5 3.5 0 0 0 .4-7 5 5 0 0 0-9.6 1.2A2.9 2.9 0 0 0 8 20z"/>'
WEATHER = {
 "sunny": ('Sunny', f'<g stroke="{SUN_C}"><circle cx="12" cy="12" r="4.5"/><path d="M12 2v2.5M12 19.5V22M2 12h2.5M19.5 12H22M4.9 4.9l1.8 1.8M17.3 17.3l1.8 1.8M4.9 19.1l1.8-1.8M17.3 6.7l1.8-1.8"/></g>'),
 "night": ('Clear night', '<path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"/><path d="M17 3v3M15.5 4.5h3"/>'),
 "partly": ('Partly cloudy', f'<g stroke="{SUN_C}"><path d="M9 5.5a3.6 3.6 0 0 1 5.6 2.6"/><path d="M9 1.5v1.6M3.6 3.7l1.1 1.1M1.5 9h1.6M3.6 14.3l1.1-1.1"/><path d="M5.3 11.7a3.6 3.6 0 0 1 .3-3.9"/></g>{SMALLCLOUD}'),
 "cloudy": ('Cloudy', CLOUD),
 "drizzle": ('Drizzle', f'{SMALLCLOUD.replace("20h", "15h").replace("13a", "8a").replace("14.2a", "9.2a").replace("0 0 8 20z", "0 0 8 15z")}<g stroke="{WATER_C}"><path d="M9 18.5v1M13 18.5v1M17 18.5v1M11 21.5v.5M15 21.5v.5"/></g>'),
 "rain": ('Rain', f'<path d="M7 15h10a4 4 0 0 0 .5-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 15z"/><g stroke="{WATER_C}"><path d="m8 18-1 3M12 18l-1 3M16 18l-1 3"/></g>'),
 "storm": ('Thunderstorm', f'<path d="M7 15h10a4 4 0 0 0 .5-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 15z"/><path d="m12.5 15-2.5 4h4l-2.5 4" stroke="{SUN_C}"/>'),
 "snow": ('Snow', '<path d="M7 15h10a4 4 0 0 0 .5-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 15z"/><path d="M8 18.5h.01M12 18.5h.01M16 18.5h.01M10 21.5h.01M14 21.5h.01" stroke-width="2.5"/>'),
 "fog": ('Fog', '<path d="M7 13h10a4 4 0 0 0 .5-8 6 6 0 0 0-11.4 1.6A3.3 3.3 0 0 0 7 13z"/><path d="M3 17h18M6 21h12"/>'),
}

def wicon(kind, s=56, c=None):
    c = c or INK
    sw = 1.5 if s >= 40 else 1.75
    return f'<svg width="{s}" height="{s}" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round" role="img" aria-label="{WEATHER[kind][0]}" style="display:block; flex: none">{WEATHER[kind][1]}</svg>'

DISPLAY = None
SEG = False
SEGMAP = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg"}
SEGPOLY = {"a": "10,4 50,4 42,12 18,12", "b": "52,6 52,46 44,42 44,14", "c": "52,54 52,94 44,86 44,58", "d": "10,96 50,96 42,88 18,88", "e": "8,54 8,94 16,86 16,58", "f": "8,6 8,46 16,42 16,14", "g": "12,50 20,46 40,46 48,50 40,54 20,54"}

def seg_text(txt, s, c):
    h = round(s * 0.8)
    out = ""
    for ch in txt:
        if ch in SEGMAP:
            lit = SEGMAP[ch]
            polys = "".join(f'<polygon points="{SEGPOLY[k]}" fill="{c if k in lit else c + "14"}"/>' for k in "abcdefg")
            out += f'<svg width="{round(h*0.6)}" height="{h}" viewBox="0 0 60 100" aria-hidden="true" style="display:block; flex: none">{polys}</svg>'
        elif ch == ":":
            out += f'<svg width="{round(h*0.22)}" height="{h}" viewBox="0 0 22 100" aria-hidden="true" style="display:block; flex: none"><rect x="6" y="28" width="10" height="10" fill="{c}"/><rect x="6" y="62" width="10" height="10" fill="{c}"/></svg>'
        else:
            out += f'<span style="font-size: {round(s*0.5)}px; line-height: 1; color: {c}; align-self: flex-end">{ch}</span>'
    return f'<span role="img" aria-label="{txt}" style="display: inline-flex; align-items: center; gap: {max(2, round(h*0.05))}px; flex: none">{out}</span>'

def icon(n, s=48, c=None, sw=None):
    c = c or INK
    sw = sw or (1.5 if s >= 40 else 1.75)
    return f'<svg width="{s}" height="{s}" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" style="display:block; flex: none">{ICONS[n]}</svg>'

def t(txt, s=14, c=None, extra=""):
    c = c or INK
    if SEG and s >= 28 and any(ch.isdigit() for ch in txt) and set(txt) <= set("0123456789:.%"):
        return seg_text(txt, s, c)
    if DISPLAY and s >= 28:
        extra = f"font-family: {DISPLAY}; " + extra
    return f'<span style="font-size: {s}px; line-height: {round(s*1.2)}px; color: {c}; white-space: nowrap; {extra}">{txt}</span>'

def arc(v, d, st, c, inner=""):
    r = (d - st) / 2
    L = 2 * math.pi * r
    sw = .75 * L
    f = sw * v / 100
    return (f'<div style="position: relative; width: {d}px; height: {d}px; flex: none">'
            f'<svg width="{d}" height="{d}" viewBox="0 0 {d} {d}" role="img" aria-label="{v} percent" style="display:block; transform: rotate(135deg)">'
            f'<circle cx="{d/2}" cy="{d/2}" r="{r}" fill="none" stroke="{LINE}" stroke-width="{st}" stroke-linecap="round" stroke-dasharray="{sw:.1f} {L:.1f}"/>'
            f'<circle cx="{d/2}" cy="{d/2}" r="{r}" fill="none" stroke="{c}" stroke-width="{st}" stroke-linecap="round" stroke-dasharray="{f:.1f} {L:.1f}"/></svg>'
            f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center">{inner}</div></div>')

def bar(v, c, h=6):
    return f'<div style="height: {h}px; background: {LINE}; border-radius: {h//2}px"><div style="width: {v}%; height: {h}px; background: {c}; border-radius: {h//2}px"></div></div>'

def card(x, y, w, h, inner, style=""):
    return f'<div style="position: absolute; left: {x}px; top: {y}px; width: {w}px; height: {h}px; box-sizing: border-box; background: {SURF}; border-radius: 8px; {style}">{inner}</div>'

def battery(v, c):
    fw = 14 * v / 100
    return f'<svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="{c}" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" style="display:block"><rect x="2" y="7" width="18" height="10" rx="2"/><path d="M22 11v2"/><rect x="4" y="9" width="{fw:.1f}" height="6" fill="{c}" stroke="none"/></svg>'

def status(title, pg, clock=True, batt=78, battc=INK, pcon=True):
    dots = "".join(f'<span style="width: 8px; height: 8px; border-radius: 4px; background: {ACC if i==pg else LINE}; display: block"></span>' for i in range(5))
    pci = icon("pc", 24, INK) if pcon else icon("pcoff", 24, HIGH)
    ck = t("2:32 PM", 14, MUTED) if clock else ""
    return (f'<div style="position: absolute; left: 8px; top: 0; width: 464px; height: 32px; display: flex; align-items: center; gap: 8px">'
            f'{t(title, 20)}<div style="display: flex; gap: 4px; margin-left: 4px">{dots}</div><div style="flex: 1"></div>{ck}{pci}{icon("wifi", 24, INK)}'
            f'{battery(batt, battc)}{t(f"{batt}%", 14, battc)}</div>')

def knob(pos, ic, v=None, c=ACC):
    x = 320 + (pos % 2) * 80
    y = 32 + (pos // 2) * 80
    inner = icon(ic, 32, INK)
    body = arc(v, 64, 6, c, inner) if v is not None else inner
    return card(x, y, 72, 72, body, "display: flex; align-items: center; justify-content: center")

def knobs(defs):
    return "".join(knob(i, *d) if isinstance(d, tuple) else knob(i, d) for i, d in enumerate(defs))

def keytile(k):
    ic = k["i"]
    lab = k.get("l")
    state = k.get("s")
    bg, c = (ACC, BG) if state == "on" else (SURF, INK)
    if state == "empty":
        return f'<div style="height: 56px; border-radius: 8px; border: 1px dashed {LINE}; box-sizing: border-box"></div>'
    if lab:
        body = icon(ic, 32, c) + t(lab, 14, c, "letter-spacing: -0.3px")
        return f'<button aria-label="{lab}" style="height: 56px; padding: 2px 0 0; border: 0; border-radius: 8px; background: {bg}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 0; {FONT}">{body}</button>'
    return f'<button aria-label="{k.get("a", ic)}" style="height: 56px; padding: 0; border: 0; border-radius: 8px; background: {bg}; display: flex; align-items: center; justify-content: center">{icon(ic, 48, c)}</button>'

def keymap(keys):
    return f'<div style="position: absolute; left: 8px; top: 192px; width: 464px; display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 8px 6px">{"".join(keytile(k) for k in keys)}</div>'

HOME_KEYS = [dict(i=n, a=a) for n, a in [("globe","Browser"),("terminal","Terminal"),("folder","Files"),("mail","Mail"),("chat","Chat"),("music","Music"),("camera","Camera"),("prev","Previous"),("play","Play or pause"),("next","Next"),("micoff","Mute mic"),("shot","Screenshot"),("lock","Lock PC"),("game","Game mode")]]

def stat(x, label, val, c, pct):
    return card(x, 112, 96, 72, f'<div style="display: flex; flex-direction: column; gap: 3px; padding: 7px 8px">{t(label, 14, MUTED)}{t(val, 20, c)}{bar(pct, c, 4)}</div>')

FONTS_DEFAULT = "family=Montserrat:wght@500"

def page(title, w, h, inner, bg=BG, font=None, fonts=FONTS_DEFAULT, ink=INK):
    font = font or FONT
    props = json.dumps({"$preview": {"width": w, "height": h}})
    return f'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>{title}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<link href="https://fonts.googleapis.com/css2?{fonts}&amp;display=swap" rel="stylesheet">
<style>body{{margin:0}}</style>
</helmet>
<div style="position: relative; width: {w}px; height: {h}px; overflow: hidden; background: {bg}; color: {ink}; {font}">
{inner}
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{props}'>
class Component extends DCLogic {{
renderVals() {{
return {{}};
}}
}}
</script>
</body>
</html>
'''

HOME_KNOBS = [("volume",62),("mic",80),("sun",45),"pages"]

def clock_block():
    return f'<div style="position: absolute; left: 8px; top: 32px; width: 304px; height: 72px; display: flex; align-items: center; justify-content: space-between; padding: 0 8px; box-sizing: border-box">{t("14:32", 40)}<div style="display: flex; flex-direction: column; align-items: flex-end; gap: 2px">{t("Friday", 14, INK)}{t("6 Nov", 14, MUTED)}</div></div>'

home = status("Home", 0, clock=False) + clock_block() + stat(8,"CPU","38%",OK,38) + stat(112,"GPU","72%",WARN,72) + stat(216,"RAM","58%",OK,58) + knobs(HOME_KNOBS) + keymap(HOME_KEYS)

# Monitor
def gaugecard(x, label, v, c, temp, tc):
    inner = t(f"{v}%", 28, c)
    return card(x, 32, 148, 148, f'<div style="display: flex; flex-direction: column; align-items: center; padding-top: 6px">{arc(v, 112, 9, c, inner)}<div style="display: flex; justify-content: space-between; width: 124px; margin-top: -6px">{t(label, 14, MUTED)}{t(temp, 14, tc)}</div></div>')

pts = [28,31,26,35,42,38,33,47,55,49,41,37,44,52,60,57,48,43,39,36,41,46,40,38]
pg = [55,58,64,61,70,75,72,68,74,79,83,78,72,69,73,77,81,76,70,66,71,74,73,72]

def path(a, W, H):
    return " ".join(f'{"M" if i==0 else "L"}{i*W/(len(a)-1):.1f} {H-(v/100*H):.1f}' for i,v in enumerate(a))

chart_svg = f'<svg width="288" height="88" viewBox="0 0 288 88" role="img" aria-label="CPU and GPU load, last 60 seconds" style="display:block"><path d="M0 22H288M0 44H288M0 66H288" stroke="{LINE}" stroke-width="1"/><path d="{path(pts,288,88)}" fill="none" stroke="{ACC}" stroke-width="2"/><path d="{path(pg,288,88)}" fill="none" stroke="{MUTED}" stroke-width="2"/><circle cx="286" cy="{88-pts[-1]/100*88:.1f}" r="3" fill="{ACC}"/></svg>'
chartcard = card(8, 188, 304, 124, f'<div style="padding: 6px 8px 0; display: flex; flex-direction: column; gap: 6px"><div style="display: flex; gap: 8px; align-items: center">{t("Last 60 s", 14, MUTED)}<div style="flex:1"></div><span style="width: 12px; height: 3px; background: {ACC}; display:block"></span>{t("CPU",14,INK)}<span style="width: 12px; height: 3px; background: {MUTED}; display:block"></span>{t("GPU",14,INK)}</div>{chart_svg}</div>')
ram = card(320, 192, 152, 56, f'<div style="padding: 6px 8px; display: flex; flex-direction: column; gap: 6px"><div style="display:flex; justify-content: space-between">{t("RAM",14,MUTED)}{t("18.6 GB",14,INK)}</div>{bar(58,OK,6)}</div>')
net = card(320, 256, 152, 56, f'<div style="padding: 6px 8px; display: flex; flex-direction: column; gap: 2px"><div style="display:flex; justify-content: space-between">{t("Down",14,MUTED)}{t("42 MB/s",14)}</div><div style="display:flex; justify-content: space-between">{t("Up",14,MUTED)}{t("3 MB/s",14)}</div></div>')
monitor = status("Monitor", 1) + gaugecard(8,"CPU",38,OK,"62°C",OK) + gaugecard(164,"GPU",72,WARN,"81°C",HIGH) + chartcard + knobs([("volume",62),"scroll",("sun",45),"pages"]) + ram + net

# Sounds
SOUNDS = [("wave","Airhorn","on"),("smile","Laugh",None),("drum","Drums",None),("bell","Bell",None),("star","Win",None),("flag","Fail",None),("music","Intro",None),("wave","Crowd",None),("smile","Boo",None),("bell","Ding",None),("drum","Rimshot",None),("music","Outro",None),("plus","","empty"),("plus","","empty")]
now = card(8, 32, 304, 152, f'<div style="padding: 12px; display: flex; flex-direction: column; gap: 8px; height: 100%; box-sizing: border-box"><div style="display: flex; justify-content: space-between; align-items: center">{t("Now playing",14,MUTED)}{t("Bank A",14,ACC)}</div><div style="display: flex; align-items: center; gap: 12px">{icon("wave",48,ACC)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Airhorn",28)}{t("Key 1",14,MUTED)}</div></div><div style="flex:1"></div>{bar(35,ACC,8)}<div style="display: flex; justify-content: space-between">{t("0:01",14)}{t("0:03",14,MUTED)}</div></div>')
sound = status("Sounds", 2) + now + knobs([("volume",70),("mic",80),"bank","pages"]) + keymap([dict(i=a,l=b,s=c) for a,b,c in SOUNDS])

# Settings
ROWS = [("Wi-Fi","StudioNet",False),("PC server","192.168.1.20",True),("Sleep after","5 min",False),("Key click","Off",False),("Touch","Recalibrate",False),("About","v1.0",False)]
rows = "".join(f'<div style="height: 42px; box-sizing: border-box; display: flex; align-items: center; justify-content: space-between; padding: 0 12px; border-radius: 8px; background: {SURF}; {"border: 2px solid "+ACC if s else ""}">{t(a,20)}{t(b,14,INK if s else MUTED)}</div>' for a,b,s in ROWS)
setl = f'<div style="position: absolute; left: 8px; top: 36px; width: 304px; display: flex; flex-direction: column; gap: 4px">{rows}</div>'
info = card(320, 192, 152, 120, f'<div style="padding: 8px; display: flex; flex-direction: column; gap: 4px">{t("Battery",14,MUTED)}{t("3.92 V",20)}<div style="height: 4px"></div>{t("SD card",14,MUTED)}{t("Mounted",20,OK)}</div>')
settings = status("Settings", 4) + setl + knobs(["scroll","plus","gear","pages"]) + info

# Momentary states
hud = status("Home", 0) + card(8, 32, 304, 152, f'<div style="height: 100%; padding: 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 12px; justify-content: center"><div style="display: flex; align-items: center; gap: 16px">{icon("volume",48,ACC)}<div style="display: flex; flex-direction: column">{t("Volume",14,MUTED)}{t("62%",40)}</div></div>{bar(62,ACC,10)}</div>', f"border: 2px solid {ACC}") + knobs(HOME_KNOBS) + keymap(HOME_KEYS)
PAGES = [("home","Home",False),("gauge","Monitor",True),("wave","Sounds",False),("timer","Timer",False),("gear","Settings",False)]
ptile = "".join(f'<div style="height: 136px; border-radius: 8px; background: {ACC if s else "#242A33"}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8px; min-width: 0">{icon(i,32,BG if s else INK)}{t(l,14,BG if s else INK,"letter-spacing: -0.6px")}</div>' for i,l,s in PAGES)
pswitch = status("Home", 1) + card(8, 32, 304, 152, f'<div style="display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 4px; padding: 8px">{ptile}</div>') + knobs(HOME_KNOBS) + keymap(HOME_KEYS)

def offstat(x, l):
    return card(x, 112, 96, 72, f'<div style="display: flex; flex-direction: column; gap: 3px; padding: 7px 8px">{t(l,14,MUTED)}{t("--",20,MUTED)}{bar(0,MUTED,4)}</div>')

offline = status("Home", 0, clock=False, pcon=False) + clock_block() + offstat(8,"CPU") + offstat(112,"GPU") + offstat(216,"RAM") + knobs(HOME_KNOBS) + keymap(HOME_KEYS)
lowb = status("Home", 0, batt=8, battc=HIGH) + card(8, 32, 304, 152, f'<div style="height: 100%; padding: 16px; box-sizing: border-box; display: flex; flex-direction: column; justify-content: center; gap: 8px"><div style="display: flex; align-items: center; gap: 12px">{icon("alert",48,HIGH)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Battery 8%",28)}{t("3.41 V",14,MUTED)}</div></div>{t("Plug in the back USB-C port to charge.",14,INK,"white-space: normal")}</div>', f"border: 2px solid {HIGH}") + knobs(HOME_KNOBS) + keymap(HOME_KEYS)

# ---- Redesign: full-screen pages, controls only while Knob 4 is held ----
def lock_view(weather=True):
    w = (f'<div style="display: flex; align-items: center; gap: 12px">{wicon("partly", 40)}{t("29°", 28)}{t("Partly cloudy", 20, MUTED)}</div>' if weather
         else f'<div style="display: flex; align-items: center; gap: 10px">{icon("wifioff", 24, MUTED)}{t("No weather", 20, MUTED)}</div>')
    return (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 12px">'
            f'<div style="display: flex; align-items: baseline; gap: 12px">{t("2:32", 120)}{t("PM", 28, MUTED)}</div>'
            f'<div style="margin-top: -8px">{t("Friday, 6 Nov 2026", 20)}</div>{w}</div>')

lock = lock_view()

# Home's usage cards: label and temperature, then the chip's name, then the percentage
CHIP_NAMES = {"CPU": "Ryzen 7 7700", "GPU": "RTX 3060"}

def bigstat(x, label, val, c, pct, sub, extra=None):
    if label == "RAM":   # no temperature: the amount in use takes the name's line
        top_right, name = "", f"{sub.split()[0]} / 32 GB"
    else:
        top_right, name = sub, CHIP_NAMES.get(label, "")
    vram = t("VRAM 1.9 / 12 GB", 14, MUTED) if label == "GPU" else ""
    return card(x, 184, 149, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 8px 10px; display: flex; flex-direction: column; gap: 0">'
                f'<div style="display: flex; justify-content: space-between">{t(label, 14, MUTED)}{t(top_right, 14, MUTED)}</div>'
                f'{t(name, 14, INK, "overflow: hidden; text-overflow: ellipsis")}{t(val, 40, c)}{vram}'
                f'<div style="flex: 1"></div>{bar(pct, c, 6)}</div>')

def weather_block(online=True):
    if not online:
        return (f'<div style="width: 150px; display: flex; flex-direction: column; align-items: flex-end; gap: 4px">{icon("wifioff", 48, MUTED)}'
                f'{t("--°", 40, MUTED)}{t("No Wi-Fi", 14, MUTED)}</div>')
    return (f'<div style="width: 150px; display: flex; flex-direction: column; align-items: flex-end; gap: 2px">'
            f'<div style="display: flex; align-items: center; gap: 6px">{wicon("partly", 56)}{t("29°", 40)}</div>'
            f'{t("Partly cloudy", 14)}{t("H 31°  L 22°  Dhaka", 14, MUTED)}</div>')

def bigclock(online=True):
    return (f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; height: 140px; box-sizing: border-box; padding: 0 8px; display: flex; align-items: center; justify-content: space-between">'
            f'<div style="display: flex; flex-direction: column; gap: 2px"><div style="display: flex; align-items: baseline; gap: 10px">{t("2:32", 80)}{t("PM", 28, MUTED)}</div>{t("Friday, 6 Nov", 20, MUTED)}</div>'
            f'{weather_block(online)}</div>')

home = status("Home", 0, clock=False) + bigclock() + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")

def fsgauge(x, label, v, c, temp, tc):
    return card(x, 8, 150, 152, f'<div style="display: flex; flex-direction: column; align-items: center; padding-top: 8px">{arc(v, 112, 9, c, t(f"{v}%", 28, c))}<div style="display: flex; justify-content: space-between; width: 126px; margin-top: -6px">{t(label, 14, MUTED)}{t(temp, 14, tc)}</div></div>')

fs_chart = f'<svg width="448" height="100" viewBox="0 0 448 100" role="img" aria-label="CPU and GPU load, last 60 seconds" style="display:block"><path d="M0 25H448M0 50H448M0 75H448" stroke="{LINE}" stroke-width="1"/><path d="{path(pts,448,100)}" fill="none" stroke="{ACC}" stroke-width="2"/><path d="{path(pg,448,100)}" fill="none" stroke="{MUTED}" stroke-width="2"/><circle cx="446" cy="{100-pts[-1]:.1f}" r="3" fill="{ACC}"/></svg>'
fs_chartcard = card(8, 168, 464, 144, f'<div style="padding: 8px 8px 0; display: flex; flex-direction: column; gap: 8px"><div style="display: flex; gap: 8px; align-items: center">{t("Last 60 s", 14, MUTED)}<div style="flex:1"></div><span style="width: 12px; height: 3px; background: {ACC}; display:block"></span>{t("CPU",14)}<span style="width: 12px; height: 3px; background: {MUTED}; display:block"></span>{t("GPU",14)}</div>{fs_chart}</div>')
fs_ram = card(324, 8, 148, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 8px; display: flex; flex-direction: column; justify-content: space-between"><div style="display:flex; justify-content: space-between">{t("RAM",14,MUTED)}{t("58%",14,OK)}</div>{t("18.6 GB",20)}{bar(58,OK,6)}</div>')
fs_net = card(324, 88, 148, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 8px; display: flex; flex-direction: column; justify-content: center; gap: 6px"><div style="display:flex; justify-content: space-between">{t("Down",14,MUTED)}{t("42 MB/s",14)}</div><div style="display:flex; justify-content: space-between">{t("Up",14,MUTED)}{t("3 MB/s",14)}</div></div>')
monitor = fsgauge(8,"CPU",38,OK,"62°C",OK) + fsgauge(166,"GPU",72,WARN,"81°C",HIGH) + fs_ram + fs_net + fs_chartcard

sound = status("Sounds", 2) + card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 16px; display: flex; flex-direction: column; gap: 12px"><div style="display: flex; justify-content: space-between">{t("Now playing",14,MUTED)}{t("Bank A",14,ACC)}</div><div style="flex: 1; display: flex; align-items: center; gap: 16px">{icon("wave",48,ACC)}{t("Airhorn",40)}</div>{bar(35,ACC,10)}<div style="display: flex; justify-content: space-between">{t("0:01",20)}{t("0:03",20,MUTED)}</div><div style="display: flex; align-items: center; gap: 12px; padding-top: 8px">{t("Volume",14,MUTED)}<div style="flex: 1">{bar(70,INK,6)}</div>{t("70%",14)}</div></div>')

setl = f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{rows}</div>'
settings = status("Settings", 4) + setl

def held_knob4():
    return card(400, 112, 72, 72, icon("pages", 32, BG), f"background: {ACC}; display: flex; align-items: center; justify-content: center")

def controls_card(pagename):
    return card(8, 32, 304, 152, f'<div style="height: 100%; box-sizing: border-box; padding: 16px; display: flex; flex-direction: column; justify-content: center; gap: 8px">{t("Controls",28)}{t(pagename+" page",20,MUTED)}{t("Release Knob 4 to hide",14,MUTED)}</div>')

controls = status("Home", 0) + controls_card("Home") + knobs([("volume",62),("mic",80),("sun",45)]) + held_knob4() + keymap(HOME_KEYS)
controls_snd = status("Sounds", 2) + controls_card("Sounds") + knobs([("volume",70),("mic",80),"bank"]) + held_knob4() + keymap([dict(i=a,l=b,s=c) for a,b,c in SOUNDS])

hud = home + card(72, 84, 336, 152, f'<div style="height: 100%; padding: 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 12px; justify-content: center"><div style="display: flex; align-items: center; gap: 16px">{icon("volume",48,ACC)}<div style="display: flex; flex-direction: column">{t("Volume",14,MUTED)}{t("62%",40)}</div></div>{bar(62,ACC,10)}</div>', f"border: 2px solid {ACC}")
ptile = "".join(f'<div style="height: 104px; border-radius: 8px; background: {ACC if s else "#242A33"}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8px; min-width: 0">{icon(i,32,BG if s else INK)}{t(l,14,BG if s else INK)}</div>' for i,l,s in PAGES)
pswitch = home + card(8, 92, 464, 136, f'<div style="display: grid; grid-template-columns: repeat(5, minmax(0, 1fr)); gap: 8px; padding: 16px">{ptile}</div>', f"border: 2px solid {LINE}")

def offbig(x, l):
    return card(x, 184, 149, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 10px; display: flex; flex-direction: column; gap: 6px">{t(l,14,MUTED)}{t("--",40,MUTED)}<div style="flex: 1"></div>{bar(0,MUTED,6)}</div>')

offline = status("Home", 0, clock=False, pcon=False) + bigclock() + offbig(8,"CPU") + offbig(165,"GPU") + offbig(323,"RAM")
low_home = status("Home", 0, clock=False, batt=8, battc=HIGH) + bigclock() + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")
lowb = low_home + card(64, 76, 352, 168, f'<div style="height: 100%; padding: 16px; box-sizing: border-box; display: flex; flex-direction: column; justify-content: center; gap: 12px"><div style="display: flex; align-items: center; gap: 12px">{icon("alert",48,HIGH)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Battery 8%",28)}{t("3.41 V",14,MUTED)}</div></div>{t("Plug in the back USB-C port to charge.",14,INK,"white-space: normal")}</div>', f"border: 2px solid {HIGH}")

# ---- Highlighter flow: Knob 4 press activates it on Settings, Monitor and Sounds ----
HINT = "Hold Knob 4 to go back"

def setrows(data, hl=None):
    out = ""
    for i, (a, b) in enumerate(data):
        on = i == hl
        out += f'<div style="height: 42px; box-sizing: border-box; display: flex; align-items: center; justify-content: space-between; padding: 0 12px; border-radius: 8px; background: {SURF}; {"border: 3px solid "+ACC if on else ""}">{t(a,20)}{t(b,14,INK if on else MUTED)}</div>'
    return f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{out}</div>'

SETTINGS_ROWS = [("Theme","Flight deck"),("Clock after","5 min"),("Robot face","Sometimes"),("Wi-Fi","HomeNet"),("Region","Dhaka, Bangladesh"),("Temperature","°C")]
settings = status("Settings", 4) + setrows(SETTINGS_ROWS)
settings_hl = status("Settings", 4) + setrows(SETTINGS_ROWS, hl=1)

THEME_ROWS = [("Clean","Montserrat",BG,ACC,"Montserrat"),("Flight deck","B612",  "#0A0D10","#FFB000","B612"),("Retro LED","Segment","#050505","#FF5A47","Share Tech Mono"),("Sci-fi HUD","Orbitron","#060B18","#22D3EE","Orbitron"),("Terminal","JetBrains Mono","#000000","#39FF88","JetBrains Mono"),("Racing dash","Saira","#141416","#E10600","Saira")]
theme_rows = ""
for i, (name, fnt, b0, a0, fam) in enumerate(THEME_ROWS):
    on = i == 1
    theme_rows += f'<div style="height: 42px; box-sizing: border-box; display: flex; align-items: center; gap: 10px; padding: 0 12px; border-radius: 8px; background: {SURF}; {"border: 3px solid "+ACC if on else ""}"><span style="width: 22px; height: 22px; border-radius: 4px; background: {b0}; border: 4px solid {a0}; box-sizing: border-box; display:block; flex: none"></span><span style="font-family: \'{fam}\', sans-serif; font-size: 20px; line-height: 24px; color: {INK}; white-space: nowrap">{name}</span><div style="flex: 1"></div>{t(fnt,14,MUTED)}</div>'
THEME_FONTS = "family=Montserrat:wght@500&amp;family=B612&amp;family=Barlow+Condensed:wght@500&amp;family=Share+Tech+Mono&amp;family=Orbitron:wght@500&amp;family=Rajdhani:wght@500&amp;family=JetBrains+Mono:wght@500&amp;family=Saira:wght@500&amp;family=Exo+2:wght@500&amp;family=VT323&amp;family=Silkscreen"
themepick = status("Theme", 4) + f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{theme_rows}</div>'

def monitor_board(hl=None):
    def border(k):
        return f"border: 3px solid {ACC}; " if hl == k else ""
    def g(x, label, v, c, temp, tc, key, extra):
        return card(x, 8, 150, 152, f'<div style="display: flex; flex-direction: column; align-items: center; padding-top: 4px">{arc(v, 104, 9, c, t(f"{v}%", 28, c))}<div style="display: flex; justify-content: space-between; width: 126px; margin-top: -8px">{t(label, 14, MUTED)}{t(temp, 14, tc)}</div><div style="width: 126px">{t(extra, 14, MUTED)}</div></div>', border(key))
    chart = f'<svg width="448" height="100" viewBox="0 0 448 100" role="img" aria-label="CPU and GPU load, last 60 seconds" style="display:block"><path d="M0 25H448M0 50H448M0 75H448" stroke="{LINE}" stroke-width="1"/><path d="{path(pts,448,100)}" fill="none" stroke="{ACC}" stroke-width="2"/><path d="{path(pg,448,100)}" fill="none" stroke="{MUTED}" stroke-width="2"/><circle cx="446" cy="{100-pts[-1]:.1f}" r="3" fill="{ACC}"/></svg>'
    cc = card(8, 168, 464, 144, f'<div style="padding: 8px 8px 0; display: flex; flex-direction: column; gap: 8px"><div style="display: flex; gap: 8px; align-items: center">{t("Last 60 s", 14, MUTED)}<div style="flex:1"></div><span style="width: 12px; height: 3px; background: {ACC}; display:block"></span>{t("Ryzen 7 7700",14)}<span style="width: 12px; height: 3px; background: {MUTED}; display:block"></span>{t("RTX 3060",14)}</div>{chart}</div>', border("chart"))
    r = card(324, 8, 148, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 8px; display: flex; flex-direction: column; justify-content: space-between"><div style="display:flex; justify-content: space-between">{t("RAM",14,MUTED)}{t("58%",14,OK)}</div>{t("18.6 GB",20)}{bar(58,OK,6)}</div>', border("ram"))
    n = card(324, 88, 148, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 8px; display: flex; flex-direction: column; justify-content: center; gap: 6px"><div style="display:flex; justify-content: space-between">{t("Down",14,MUTED)}{t("42 MB/s",14)}</div><div style="display:flex; justify-content: space-between">{t("Up",14,MUTED)}{t("3 MB/s",14)}</div></div>', border("net"))
    return g(8,"CPU",38,OK,"62°C",OK,"cpu","4.8 GHz") + g(166,"GPU",72,WARN,"81°C",HIGH,"gpu","VRAM 1.9 / 12 GB") + r + n + cc

monitor = monitor_board()
monitor_hl = monitor_board("gpu")
small_chart = f'<svg width="240" height="84" viewBox="0 0 240 84" role="img" aria-label="GPU load, last 60 seconds" style="display:block"><path d="M0 21H240M0 42H240M0 63H240" stroke="{LINE}" stroke-width="1"/><path d="{path(pg,240,84)}" fill="none" stroke="{WARN}" stroke-width="2"/></svg>'
def statline(a, b, c=None):
    return f'<div style="display: flex; justify-content: space-between; align-items: baseline">{t(a,14,MUTED)}{t(b,20,c)}</div>'
monitor_focus = card(8, 8, 464, 304, f'<div style="height: 100%; box-sizing: border-box; padding: 12px; display: flex; gap: 16px"><div style="display: flex; flex-direction: column; align-items: center; flex: none">{arc(72, 192, 14, WARN, t("72%", 40, WARN))}{t("RTX 3060",20,INK,"margin-top: -8px")}<div style="flex: 1"></div>{t(HINT,14,MUTED,"white-space: normal; text-align: center; width: 192px")}</div><div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 8px">{t("NVIDIA GeForce RTX 3060",14,MUTED)}{statline("Temp","81°C",HIGH)}{statline("VRAM","1.9 / 12 GB")}{statline("Clock","1890 MHz")}{statline("Power","168 W")}<div style="flex: 1"></div>{t("Last 60 s",14,MUTED)}{small_chart}</div></div>', f"border: 3px solid {ACC}")

def soundtile(i, name, hl=False, playing=False):
    bg, c = (ACC, BG) if playing else (SURF, INK)
    return f'<button aria-label="{name}" style="height: 134px; padding: 0; border-radius: 8px; background: {bg}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8px; box-sizing: border-box; border: {"3px solid "+ACC if hl else "0"}; font: inherit">{icon(i,32,c)}{t(name,14,c,"letter-spacing: -0.4px")}</button>'
sound_grid = "".join(soundtile(a, b, hl=(n == 2), playing=(n == 0)) for n, (a, b, _) in enumerate(SOUNDS[:12]))
sound_grid += "".join(f'<div style="height: 134px; border-radius: 8px; border: 1px dashed {LINE}; box-sizing: border-box"></div>' for _ in range(2))
sound_pick = status("Sounds", 2) + f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 8px 6px">{sound_grid}</div>'
sound_focus = status("Sounds", 2) + card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 16px; display: flex; flex-direction: column; gap: 12px"><div style="display: flex; justify-content: space-between">{t("Bank A, key 3",14,MUTED)}{t("0:02",14,MUTED)}</div><div style="flex: 1; display: flex; align-items: center; gap: 20px">{icon("drum",96,ACC)}{t("Drums",40)}</div><div style="height: 48px; border-radius: 8px; background: {ACC}; display: flex; align-items: center; justify-content: center; gap: 8px">{icon("play",24,BG)}{t("Press to play",20,BG)}</div>{t(HINT,14,MUTED,"text-align: center")}</div>', f"border: 3px solid {ACC}")

# ---- Weather, region and Wi-Fi setup ----
home_offline = status("Home", 0, clock=False) + bigclock(online=False) + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")
lock_offline = lock_view(weather=False)

wsheet = ""
for i, k in enumerate(WEATHER):
    wsheet += f'<div style="display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 6px; background: {SURF}; border-radius: 8px">{wicon(k, 48)}{t(WEATHER[k][0], 14)}</div>'
weather_icons = f'<div style="position: absolute; inset: 8px; display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 8px">{wsheet}</div>'

settings_region = status("Settings", 4) + setrows(SETTINGS_ROWS, hl=4)

def pickrows(rows, hl, check=None):
    out = ""
    for i, (a, b) in enumerate(rows):
        on = i == hl
        right = icon("check", 20, ACC) if check == i else t(b, 14, INK if on else MUTED)
        out += f'<div style="height: 42px; box-sizing: border-box; display: flex; align-items: center; justify-content: space-between; padding: 0 12px; border-radius: 8px; background: {SURF}; {"border: 3px solid "+ACC if on else ""}">{t(a,20)}<div style="display: flex; align-items: center; gap: 8px">{right}</div></div>'
    return f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{out}</div>'

countries = [("Australia","5 cities"),("Bangladesh","5 cities"),("Belgium","1 city"),("Brazil","3 cities"),("Canada","4 cities"),("China","3 cities")]
country_pick = status("Region: country", 4) + pickrows(countries, 1)
cities = [("Dhaka","UTC+6"),("Chattogram","UTC+6"),("Khulna","UTC+6"),("Rajshahi","UTC+6"),("Sylhet","UTC+6"),("Back to countries","")]
city_pick = status("Bangladesh", 4) + pickrows(cities, 0, check=0)
unit_pick = status("Temperature", 4) + pickrows([("Celsius","21°"),("Fahrenheit","70°")], 0, check=0)

qr_cells = ""
import random
random.seed(7)
N = 25
for y in range(N):
    for x in range(N):
        finder = any(fx <= x < fx + 7 and fy <= y < fy + 7 for fx, fy in ((0, 0), (N - 7, 0), (0, N - 7)))
        if finder:
            dx, dy = x % (N - 7) if x >= N - 7 else x, y % (N - 7) if y >= N - 7 else y
            on = dx in (0, 6) or dy in (0, 6) or (2 <= dx <= 4 and 2 <= dy <= 4)
        else:
            on = random.random() < 0.48
        if on:
            qr_cells += f'<rect x="{x}" y="{y}" width="1" height="1"/>'
qr = f'<svg width="140" height="140" viewBox="-2 -2 29 29" role="img" aria-label="QR code to join the setup network" style="display:block; background: #FFFFFF; border-radius: 6px"><g fill="#000000">{qr_cells}</g></svg>'
steps = "".join(f'<div style="display: flex; gap: 10px; align-items: flex-start"><span style="width: 24px; height: 24px; border-radius: 12px; background: {ACC}; color: {BG}; font-size: 14px; line-height: 24px; text-align: center; flex: none">{n}</span><div style="display: flex; flex-direction: column; gap: 2px">{a}{b}</div></div>'
                for n, a, b in [(1, t("Join this Wi-Fi", 14, MUTED), t("Streamdeck-Setup", 20)), (2, t("The setup page opens", 14, MUTED), t("or go to 192.168.4.1", 14)), (3, t("Pick your network", 14, MUTED), t("and enter its password", 14))])
wifi_setup = status("Wi-Fi setup", 4) + card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 16px; display: flex; gap: 16px"><div style="flex: 1; display: flex; flex-direction: column; gap: 14px">{steps}<div style="flex: 1"></div>{t(HINT.replace("go back", "cancel"), 14, MUTED)}</div><div style="display: flex; flex-direction: column; align-items: center; gap: 8px; padding-top: 8px">{qr}{t("Scan to join", 14, MUTED)}</div></div>')

nets = [("HomeNet", 3, True), ("HomeNet-5G", 3, False), ("Neighbour_2.4", 2, False), ("CafeGuest", 1, False)]
netrows = "".join(f'<label for="net{i}" style="display: flex; align-items: center; gap: 12px; padding: 14px 16px; border-radius: 10px; background: {SURF}; {"border: 2px solid "+ACC if sel_ else "border: 2px solid transparent"}"><input id="net{i}" type="radio" name="net" {"checked" if sel_ else ""} style="accent-color: {ACC}; width: 18px; height: 18px; margin: 0">{t(n, 16)}<span style="flex: 1"></span>{icon("wifi", 20, INK if bars == 3 else MUTED)}</label>' for i, (n, bars, sel_) in enumerate(nets))
phone = (f'<div style="position: absolute; inset: 0; padding: 32px 20px; box-sizing: border-box; display: flex; flex-direction: column; gap: 16px">'
         f'{t("StreamdeckV2", 14, ACC)}{t("Connect to Wi-Fi", 28)}{t("The deck uses Wi-Fi for the weather and the clock. It needs a 2.4 GHz network.", 16, MUTED, "white-space: normal; line-height: 22px")}'
         f'<div style="display: flex; flex-direction: column; gap: 8px">{netrows}</div>'
         f'<div style="display: flex; flex-direction: column; gap: 6px"><label for="pw" style="font-size: 14px; color: {MUTED}">Password for HomeNet</label><input id="pw" type="password" value="password1" style="height: 48px; padding: 0 14px; border-radius: 10px; border: 2px solid {LINE}; background: {BG}; color: {INK}; font: inherit; font-size: 16px"></div>'
         f'<button type="button" style="height: 52px; border: 0; border-radius: 10px; background: {ACC}; color: {BG}; font: inherit; font-size: 18px">Save and connect</button>'
         f'{t("The setup network closes once the deck connects.", 14, MUTED, "white-space: normal; text-align: center")}</div>')

# ---- Timer (Pomodoro) ----
TOMATO = "#E5575B"

def session_dots(done, total=4, current=None, c=None):
    c = c or ACC
    out = ""
    for i in range(total):
        if i < done:
            out += f'<span style="width: 12px; height: 12px; border-radius: 6px; background: {c}; display: block"></span>'
        elif i == current:
            out += f'<span style="width: 12px; height: 12px; border-radius: 6px; border: 2px solid {c}; box-sizing: border-box; display: block"></span>'
        else:
            out += f'<span style="width: 12px; height: 12px; border-radius: 6px; background: {LINE}; display: block"></span>'
    return f'<div style="display: flex; gap: 6px; align-items: center" role="img" aria-label="{done} of {total} sessions done">{out}</div>'

def timer_controls(items, hl=None):
    out = ""
    for i, (ic, label, sub) in enumerate(items):
        on = i == hl
        out += (f'<button type="button" style="height: 88px; padding: 0; border-radius: 8px; background: {SURF}; font: inherit; color: {INK}; '
                f'border: {"3px solid " + ACC if on else "0"}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4px; min-width: 0">'
                f'{icon(ic, 28, INK)}{t(label, 14)}{t(sub, 14, MUTED) if sub else ""}</button>')
    return f'<div style="position: absolute; left: 8px; top: 224px; width: 464px; display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 8px">{out}</div>'

def timer_card(phase, phase_c, time_s, pct, session_txt, next_txt, done, current):
    return card(8, 36, 464, 180, f'<div style="height: 100%; box-sizing: border-box; padding: 14px 16px; display: flex; flex-direction: column; gap: 6px">'
                f'<div style="display: flex; align-items: center; justify-content: space-between"><div style="display: flex; align-items: center; gap: 8px">{icon("timer" if phase == "Focus" else "coffee", 24, phase_c)}{t(phase, 20, phase_c)}</div>'
                f'<div style="display: flex; align-items: center; gap: 10px">{t(session_txt, 14, MUTED)}{session_dots(done, 4, current, phase_c)}</div></div>'
                f'<div style="display: flex; align-items: baseline; justify-content: space-between">{t(time_s, 80)}{t(next_txt, 14, MUTED, "white-space: normal; text-align: right; max-width: 130px")}</div>'
                f'<div style="flex: 1"></div>{bar(pct, phase_c, 10)}</div>')

FOCUS_CTRL = lambda running: [("pause" if running else "play", "Pause" if running else "Start", ""), ("reset", "Reset", ""), ("timer", "Focus", "25 min"), ("coffee", "Break", "5 min")]
timer_idle = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0) + timer_controls(FOCUS_CTRL(False))
timer_run_hl = status("Timer", 3) + timer_card("Focus", TOMATO, "18:42", 25, "Session 2 of 4", "Then a 5 min break", 1, 1) + timer_controls(FOCUS_CTRL(True), hl=0)
timer_set = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0) + timer_controls(FOCUS_CTRL(False), hl=2)
timer_break = status("Timer", 3) + timer_card("Short break", OK, "3:15", 35, "Session 2 of 4", "Then focus for 25 min", 2, None) + timer_controls(FOCUS_CTRL(True))

def status_pill(txt, c):
    return f'<div style="display: flex; align-items: center; gap: 6px; height: 22px; padding: 0 8px; border-radius: 11px; background: {SURF}"><span style="width: 8px; height: 8px; border-radius: 4px; background: {c}; display: block"></span>{t(txt, 14)}</div>'

# Home with a timer running: a pill in the status bar
home_timer = status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + status_pill("18:42", TOMATO), 1) + bigclock() + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")

# ---- Robot face ----
LOVE = "#FF6B8A"

def robot_svg(expr, w=480, h=240, c=None):
    c = c or ACC
    def rr(cx, cy, ew=96, eh=120, r=32, fill=None):
        return f'<rect x="{cx - ew/2}" y="{cy - eh/2}" width="{ew}" height="{eh}" rx="{r}" fill="{fill or c}"/>'
    L, R, Y = 160, 320, 116
    parts = ""
    if expr == "neutral":
        parts = rr(L, Y) + rr(R, Y)
    elif expr == "happy":
        parts = "".join(f'<path d="M{x-48} {Y+20} Q{x} {Y-62} {x+48} {Y+20}" fill="none" stroke="{c}" stroke-width="24" stroke-linecap="round"/>' for x in (L, R))
        parts += f'<ellipse cx="{L-44}" cy="{Y+54}" rx="20" ry="10" fill="{LOVE}" opacity="0.55"/><ellipse cx="{R+44}" cy="{Y+54}" rx="20" ry="10" fill="{LOVE}" opacity="0.55"/>'
    elif expr == "blink":
        parts = rr(L, Y + 40, 104, 16, 8) + rr(R, Y + 40, 104, 16, 8)
    elif expr == "sleepy":
        parts = rr(L, Y + 30, 100, 50, 22) + rr(R, Y + 30, 100, 50, 22)
        parts += f'<text x="{R + 70}" y="{Y - 40}" font-size="34" fill="{c}" font-family="Montserrat, sans-serif">z</text><text x="{R + 96}" y="{Y - 70}" font-size="24" fill="{c}" font-family="Montserrat, sans-serif">z</text>'
    elif expr == "doze":   # lids coming down
        parts = rr(L, Y + 22, 100, 76, 26) + rr(R, Y + 22, 100, 76, 26)
    elif expr == "asleep":   # closed: two soft curves
        parts = "".join(f'<path d="M{x-46} {Y+34} Q{x} {Y+66} {x+46} {Y+34}" fill="none" stroke="{c}" stroke-width="14" stroke-linecap="round"/>' for x in (L, R))
        parts += f'<text x="{R + 70}" y="{Y - 30}" font-size="34" fill="{c}" font-family="Montserrat, sans-serif">z</text><text x="{R + 98}" y="{Y - 62}" font-size="24" fill="{c}" font-family="Montserrat, sans-serif">z</text><text x="{R + 120}" y="{Y - 88}" font-size="16" fill="{c}" font-family="Montserrat, sans-serif">z</text>'
    elif expr == "stir":   # one eye peeks open
        parts = (f'<path d="M{L-46} {Y+34} Q{L} {Y+66} {L+46} {Y+34}" fill="none" stroke="{c}" stroke-width="14" stroke-linecap="round"/>'
                 + rr(R, Y + 34, 96, 34, 16))
    elif expr == "worried":   # brows up in the middle, a drop of sweat
        parts = rr(L, Y + 8, 92, 104, 30) + rr(R, Y + 8, 92, 104, 30)
        parts += (f'<path d="M{L-48} {Y-58} L{L+40} {Y-74}" stroke="{c}" stroke-width="12" stroke-linecap="round"/>'
                  f'<path d="M{R+48} {Y-58} L{R-40} {Y-74}" stroke="{c}" stroke-width="12" stroke-linecap="round"/>'
                  f'<path d="M{R+82} {Y-34} q12 18 0 26 q-12 -8 0 -26z" fill="{WATER_C}"/>')
    elif expr == "glance":   # looking right, towards the knobs
        parts = rr(L + 40, Y, 96, 120, 32) + rr(R + 40, Y, 96, 120, 32)
    elif expr == "wake":   # wide open, glancing up
        parts = rr(L, Y - 6, 100, 128, 34) + rr(R, Y - 6, 100, 128, 34)
    elif expr == "surprised":
        parts = f'<circle cx="{L}" cy="{Y}" r="58" fill="{c}"/><circle cx="{R}" cy="{Y}" r="58" fill="{c}"/><ellipse cx="240" cy="{Y + 96}" rx="16" ry="20" fill="none" stroke="{c}" stroke-width="8"/>'
    elif expr == "wink":
        parts = rr(L, Y) + f'<path d="M{R-48} {Y+20} Q{R} {Y-62} {R+48} {Y+20}" fill="none" stroke="{c}" stroke-width="24" stroke-linecap="round"/>'
    elif expr == "love":
        heart = lambda x: f'<path d="M{x} {Y+56} C{x-90} {Y-4} {x-54} {Y-76} {x} {Y-26} C{x+54} {Y-76} {x+90} {Y-4} {x} {Y+56}z" fill="{LOVE}"/>'
        parts = heart(L) + heart(R)
    elif expr == "look":
        parts = rr(L - 44, Y, 104, 124) + rr(R - 44, Y, 80, 104)
    elif expr == "sad":
        parts = (f'<path d="M{L-48} {Y-30} L{L+48} {Y-58} Q{L+48} {Y+60} {L} {Y+60} Q{L-48} {Y+60} {L-48} {Y-30}z" fill="{c}"/>'
                 f'<path d="M{R+48} {Y-30} L{R-48} {Y-58} Q{R-48} {Y+60} {R} {Y+60} Q{R+48} {Y+60} {R+48} {Y-30}z" fill="{c}"/>')
    return f'<svg width="{w}" height="{h}" viewBox="0 0 480 240" role="img" aria-label="Robot face, {expr}" style="display:block">{parts}</svg>'

EXPRESSIONS = [("neutral", "Neutral"), ("happy", "Happy"), ("blink", "Blink"), ("sleepy", "Sleepy"), ("surprised", "Surprised"),
               ("wink", "Wink"), ("love", "Love"), ("look", "Looking around"), ("sad", "Sad")]
face_cells = "".join(f'<div style="display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px; background: #000000; border-radius: 8px">{robot_svg(k, 136, 68)}{t(n, 14, MUTED)}</div>' for k, n in EXPRESSIONS)
robot_sheet = f'<div style="position: absolute; inset: 8px; display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 8px">{face_cells}</div>'

def robot_lock(expr, bottom="2:32 PM  ·  Friday, 6 Nov"):
    return (f'<div style="position: absolute; left: 0; top: 24px">{robot_svg(expr)}</div>'
            f'<div style="position: absolute; left: 0; right: 0; bottom: 26px; display: flex; justify-content: center">{t(bottom, 20, MUTED)}</div>')

robot_happy = robot_lock("happy")
robot_sleepy = robot_lock("sleepy", "2:32 AM  ·  Saturday, 7 Nov")
lock_timer = lock_view().replace('</div></div>', f'</div><div style="margin-top: 4px">{status_pill("Focus 18:42", TOMATO)}</div></div>', 1) if False else None

def lock_with_timer():
    base = lock_view()
    pill = f'<div style="display: flex; align-items: center; gap: 8px; height: 30px; padding: 0 14px; border-radius: 15px; background: #1A1F27"><span style="width: 10px; height: 10px; border-radius: 5px; background: {TOMATO}; display: block"></span>{t("Focus 18:42 left", 20)}</div>'
    return base[: base.rfind("</div>")] + pill + "</div>"

lock_timer = lock_with_timer()

done_overlay = home + card(40, 50, 400, 220, f'<div style="height: 100%; box-sizing: border-box; padding: 12px 20px 16px; display: flex; flex-direction: column; align-items: center; gap: 6px">'
                           f'{robot_svg("happy", 150, 75)}{t("Focus done!", 28)}{t("Session 2 of 4. Time for a 5 min break.", 14, MUTED)}<div style="flex: 1"></div>'
                           f'<div style="height: 44px; width: 100%; border-radius: 8px; background: {OK}; display: flex; align-items: center; justify-content: center; gap: 8px">{icon("coffee", 22, BG)}{t("Press to start break", 20, BG)}</div>'
                           f'{t("Hold Knob 4 to skip", 14, MUTED)}</div>', f"border: 3px solid {OK}")

robot_pick = status("Robot face", 4) + pickrows([("Very often", "a few times a minute"), ("Often", "about every 2 min"), ("Sometimes", "about every 5 min"), ("Rarely", "about every 15 min"), ("Off", "")], 0, check=1)

# ---- Night sleep ----
DIM_EYES, DIM_TEXT = "#144668", "#4A5059"   # the accent and muted text at about 45%

def night_lock(expr, c, bottom_c, bottom="2:32 AM  ·  Saturday, 7 Nov"):
    return (f'<div style="position: absolute; left: 0; top: 24px">{robot_svg(expr, c=c)}</div>'
            f'<div style="position: absolute; left: 0; right: 0; bottom: 26px; display: flex; justify-content: center">{t(bottom, 20, bottom_c)}</div>')

sleep_doze = night_lock("doze", ACC, MUTED, "11:00 PM  ·  Getting sleepy")
sleep_asleep = night_lock("asleep", DIM_EYES, DIM_TEXT)
sleep_stir = night_lock("stir", DIM_EYES, MUTED, "2:32 AM  ·  Key sent")
sleep_wake = night_lock("wake", ACC, MUTED, "Good morning! Unlocking...")
SLEEP_ROWS = [("Clock after","5 min"),("Robot face","Sometimes"),("Night sleep","11 PM - 6 AM"),("Keys","Edit from your phone"),("Bluetooth","On, connected"),("Pair Bluetooth","Add a laptop, phone or tablet")]
settings_sleep = status("Settings", 4) + setrows(SLEEP_ROWS, hl=2)
sleep_pick = status("Night sleep", 4) + pickrows([("Off", ""), ("10 PM - 6 AM", ""), ("11 PM - 6 AM", ""), ("11 PM - 7 AM", ""), ("12 AM - 8 AM", "")], 2, check=2)

# ---- Forecast (double-press Knob 4 on Home; one press still locks) ----
def forecast_view(view, offline=False):
    dots = "".join(f'<span style="width: 8px; height: 8px; border-radius: 4px; background: {ACC if (k == 0) == (view == "hours") else LINE}; display: block"></span>' for k in range(2))
    head = (f'<div style="position: absolute; left: 8px; top: 0; width: 464px; height: 32px; display: flex; align-items: center; gap: 8px">'
            f'{t("Forecast", 20)}{t("Dhaka", 14, MUTED)}<div style="display: flex; gap: 4px; margin-left: 4px">{dots}</div><div style="flex: 1"></div>'
            f'{t("2:32 PM", 14, MUTED)}{icon("wifi", 24, HIGH if offline else INK)}{battery(78, INK)}{t("78%", 14)}</div>')
    now = (f'<div style="position: absolute; left: 16px; right: 16px; top: 38px; height: 72px; display: flex; align-items: center; gap: 12px">'
           f'{wicon("partly", 64)}<div style="display: flex; flex-direction: column">{t("29°", 40)}{t("Partly cloudy", 14, MUTED)}</div><div style="flex: 1"></div>'
           f'<div style="display: flex; flex-direction: column; align-items: flex-end; gap: 2px">{t("High 31°  Low 23°", 20)}{t("Feels like 33°  ·  Rain 40%", 14, MUTED)}</div></div>')
    if view == "hours":
        cols = [("Now", "partly", "29°", "10%"), ("3 PM", "partly", "30°", "10%"), ("4 PM", "cloudy", "29°", "30%"), ("5 PM", "rain", "27°", "70%"), ("6 PM", "storm", "26°", "80%"), ("7 PM", "rain", "25°", "60%")]
        label = "Next hours"
    else:
        cols = [("Today", "partly", "31° 23°", "40%"), ("Sat", "rain", "28° 22°", "80%"), ("Sun", "storm", "27° 22°", "90%"), ("Mon", "cloudy", "29° 23°", "30%"), ("Tue", "sunny", "31° 24°", "0%"), ("Wed", "sunny", "32° 24°", "0%")]
        label = "Next days"
    cells = "".join(f'<div style="display: flex; flex-direction: column; align-items: center; gap: 2px; min-width: 0">{t(a, 14, MUTED)}{wicon(i, 32)}{t(b, 20 if view == "hours" else 14)}{t(r, 14, WATER_C if r != "0%" else MUTED)}</div>' for a, i, b, r in cols)
    note = t("Updated 9:05 AM, no Wi-Fi", 14, HIGH) if offline else t("Turn Knob 4 for " + ("days" if view == "hours" else "hours"), 14, MUTED)
    strip = card(8, 116, 464, 140, f'<div style="height: 100%; box-sizing: border-box; padding: 8px 10px; display: flex; flex-direction: column; gap: 4px">'
                 f'<div style="display: flex; justify-content: space-between; align-items: center">{t(label, 14, MUTED)}{note}</div>'
                 f'<div style="flex: 1; display: grid; grid-template-columns: repeat(6, minmax(0, 1fr)); align-items: center">{cells}</div></div>')
    chip = lambda inner: f'<div style="flex: 1; height: 48px; box-sizing: border-box; padding: 0 10px; border-radius: 8px; background: {SURF}; display: flex; align-items: center; gap: 8px">{inner}</div>'
    foot = (f'<div style="position: absolute; left: 8px; right: 8px; top: 264px; display: flex; gap: 8px">'
            + chip(icon("sunrise", 24, MUTED) + f'<div style="display: flex; flex-direction: column">{t("Sunrise", 14, MUTED)}{t("6:12 AM", 14)}</div>')
            + chip(icon("sunset", 24, MUTED) + f'<div style="display: flex; flex-direction: column">{t("Sunset", 14, MUTED)}{t("5:16 PM", 14)}</div>')
            + chip(icon("leaf", 24, MUTED) + f'<div style="display: flex; flex-direction: column"><div style="display: flex; align-items: center; gap: 6px">{t("Air 152", 14)}<span style="width: 8px; height: 8px; border-radius: 4px; background: {HIGH}; display: block"></span></div>{t("Unhealthy", 14, MUTED)}</div>')
            + '</div>')
    return head + now + strip + foot

fc_hours = forecast_view("hours")
fc_days = forecast_view("days")
fc_offline = forecast_view("hours", offline=True)
# Home, just after the second press: the weather block lights up before the forecast opens
fc_open = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + status_pill("Opening forecast", ACC), 1)
           + bigclock() + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")
           + f'<div style="position: absolute; left: 296px; top: 38px; width: 178px; height: 136px; box-sizing: border-box; border: 3px solid {ACC}; border-radius: 8px"></div>')

# ---- Robot reactions ----
react_battery = low_home + card(48, 52, 384, 216, f'<div style="height: 100%; padding: 8px 16px 16px; box-sizing: border-box; display: flex; flex-direction: column; align-items: center; gap: 4px">'
                                f'{robot_svg("worried", 160, 80)}{t("Battery 8%", 28)}{t("3.41 V. Plug in the back USB-C port to charge.", 14, MUTED)}<div style="flex: 1"></div>'
                                f'{t("Press Knob 4 to close", 14, MUTED)}</div>', f"border: 3px solid {HIGH}")
react_bt = home + card(96, 8, 288, 84, f'<div style="height: 100%; padding: 6px 14px; box-sizing: border-box; display: flex; align-items: center; gap: 10px">'
                       f'{robot_svg("surprised", 120, 60)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Bluetooth connected", 14, ACC)}{t("Laptop", 20)}</div></div>', f"border: 2px solid {ACC}")
react_knob = home + card(92, 104, 296, 112, f'<div style="height: 100%; padding: 8px 16px; box-sizing: border-box; display: flex; align-items: center; gap: 12px">'
                         f'{robot_svg("glance", 120, 60)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Volume", 14, MUTED)}{t("Up", 28)}</div></div>', f"border: 3px solid {ACC}")
react_timer = done_overlay   # already designed: the happy robot when a session ends

def controls_row(items, hl=None, y=220, h=92):
    out = ""
    for i, (ic, label, sub) in enumerate(items):
        on = i == hl
        out += (f'<button type="button" style="height: {h}px; padding: 0; border-radius: 8px; background: {SURF}; font: inherit; color: {INK}; '
                f'border: {"3px solid " + ACC if on else "0"}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4px; min-width: 0">'
                f'{icon(ic, 28, INK)}{t(label, 14)}{t(sub, 14, MUTED) if sub else ""}</button>')
    return f'<div style="position: absolute; left: 8px; top: {y}px; width: 464px; display: grid; grid-template-columns: repeat({len(items)}, minmax(0, 1fr)); gap: 8px">{out}</div>'

# ---- More timers: the card's title opens the timer menu ----
def timer_chip(name, ic, hl=False):
    return (f'<div style="height: 32px; box-sizing: border-box; padding: 0 10px 0 8px; border-radius: 16px; display: flex; align-items: center; gap: 6px; '
            f'background: {BG}; border: {"3px solid " + ACC if hl else "1px solid " + LINE}">{icon(ic, 20, INK)}{t(name, 14)}{icon("chevron", 16, MUTED)}</div>')

def kind_card(chip, right, big, side, pct=None, c=None, big_suffix=""):
    b = f'<div style="flex: 1"></div>{bar(pct, c, 10)}' if pct is not None else ""
    bigs = f'<div style="display: flex; align-items: baseline; gap: 2px">{t(big, 80)}{t(big_suffix, 40, MUTED) if big_suffix else ""}</div>'
    return card(8, 36, 464, 180, f'<div style="height: 100%; box-sizing: border-box; padding: 12px 16px; display: flex; flex-direction: column; gap: 6px">'
                f'<div style="display: flex; align-items: center; justify-content: space-between">{chip}{right}</div>'
                f'<div style="display: flex; align-items: center; justify-content: space-between">{bigs}{side}</div>{b}</div>')

def pomo_right(phase, c, session_txt, done, current):
    return (f'<div style="display: flex; align-items: center; gap: 10px">{t(phase, 20, c)}{t(session_txt, 14, MUTED)}{session_dots(done, 4, current, c)}</div>')

def side_txt(s):
    return t(s, 14, MUTED, "white-space: normal; text-align: right; max-width: 130px")

# The Timer page keeps its layout; the card's title is now the timer picker (highlight stop 0)
def timer_card(phase, phase_c, time_s, pct, session_txt, next_txt, done, current, title_hl=False):
    return kind_card(timer_chip("Pomodoro", "timer", title_hl), pomo_right(phase, phase_c, session_txt, done, current), time_s, side_txt(next_txt), pct, phase_c)

timer_idle = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0) + timer_controls(FOCUS_CTRL(False))
timer_run_hl = status("Timer", 3) + timer_card("Focus", TOMATO, "18:42", 25, "Session 2 of 4", "Then a 5 min break", 1, 1) + timer_controls(FOCUS_CTRL(True), hl=0)
timer_set = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0) + timer_controls(FOCUS_CTRL(False), hl=2)
timer_break = status("Timer", 3) + timer_card("Short break", OK, "3:15", 35, "Session 2 of 4", "Then focus for 25 min", 2, None) + timer_controls(FOCUS_CTRL(True))

timer_title_hl = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0, title_hl=True) + timer_controls(FOCUS_CTRL(False))
timer_menu = status("Timer", 3) + pickrows([("Pomodoro", "Focus 25, break 5"), ("Stopwatch", "with laps"), ("Countdown", "10 min"), ("World clocks", "London, New York, Tokyo")], 1, check=0)

laps = "".join(f'<div style="display: flex; justify-content: space-between; gap: 16px">{t(a, 14, MUTED)}{t(b, 14)}</div>' for a, b in [("Lap 3", "4:10.2"), ("Lap 2", "3:58.7"), ("Lap 1", "4:25.6")])
sw_side = f'<div style="display: flex; flex-direction: column; gap: 4px; min-width: 120px">{laps}</div>'
timer_sw = (status("Timer", 3) + kind_card(timer_chip("Stopwatch", "flag"), t("Running", 14, ACC), "12:34", sw_side, big_suffix=".5")
            + controls_row([("pause", "Pause", ""), ("flag", "Lap", ""), ("reset", "Reset", "")], hl=1, y=224, h=88))
timer_cd = (status("Timer", 3) + kind_card(timer_chip("Countdown", "hourglass"), t("of 10:00", 14, MUTED), "7:42", side_txt("Ends at 2:40 PM"), 23, WARN)
            + controls_row([("pause", "Pause", ""), ("reset", "Reset", ""), ("hourglass", "Length", "10 min")], y=224, h=88))
cd_pick = status("Countdown length", 3) + pickrows([("1 min", ""), ("3 min", ""), ("5 min", ""), ("10 min", ""), ("15 min", ""), ("30 min", "")], 3, check=3)

WORLD = [("Dhaka", "2:32 PM", "Today", "sunny", "Here"), ("London", "8:32 AM", "Today", "sunny", "-6 h"), ("New York", "3:32 AM", "Today", "night", "-11 h"), ("Tokyo", "5:32 PM", "Today", "night", "+3 h")]
world_rows = "".join(f'<div style="height: 50px; box-sizing: border-box; padding: 0 14px; border-radius: 8px; background: {SURF}; display: flex; align-items: center; gap: 12px">'
                     f'{wicon(w, 32)}<div style="flex: 1; display: flex; flex-direction: column">{t(c, 20)}{t(d + ", " + o, 14, MUTED)}</div>{t(tm, 28)}</div>' for c, tm, d, w, o in WORLD)
timer_world = (status("Timer", 3) + card(8, 36, 464, 48, f'<div style="height: 100%; box-sizing: border-box; padding: 0 8px; display: flex; align-items: center; justify-content: space-between">'
                                        f'{timer_chip("World clocks", "globe")}{t("Cities: Settings, World clocks", 14, MUTED)}</div>')
               + f'<div style="position: absolute; left: 8px; top: 92px; width: 464px; display: flex; flex-direction: column; gap: 4px">{world_rows}</div>')
world_pick = status("World clocks", 4) + pickrows([("London", "United Kingdom"), ("New York", "United States"), ("Tokyo", "Japan"), ("Add a city", ""), ("Remove a city", ""), ("Back", "")], 0)

# ---- Calendar on Home: replaces the usage cards once a calendar is linked ----
def event_card(title, when, left, then="", soon=False, none=False):
    if none:
        inner = (f'<div style="display: flex; align-items: center; gap: 8px">{icon("calendar", 20, MUTED)}{t("Calendar", 14, MUTED)}</div>'
                 f'{t("No more events today", 28)}{t("Tomorrow: Standup at 10:00 AM", 14, MUTED)}')
        return card(8, 184, 464, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 10px 14px; display: flex; flex-direction: column; gap: 8px">{inner}</div>')
    c = WARN if soon else ACC
    inner = (f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 8px">{icon("calendar", 20, c)}{t("Next event", 14, MUTED)}</div>{t(left, 20, c)}</div>'
             f'{t(title, 28)}<div style="display: flex; justify-content: space-between">{t(when, 14, MUTED)}{t(then, 14, MUTED)}</div><div style="flex: 1"></div>{bar(85 if soon else 40, c, 4)}')
    return card(8, 184, 464, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 10px 14px; display: flex; flex-direction: column; gap: 4px">{inner}</div>', f"border: 2px solid {c}" if soon else "")

home_cal = status("Home", 0, clock=False) + bigclock() + event_card("Design review", "3:00 - 3:30 PM", "in 28 min", "Then: Standup at 4:00 PM")
home_cal_soon = status("Home", 0, clock=False) + bigclock() + event_card("Design review", "3:00 - 3:30 PM, Meet link", "in 4 min", "Then: Standup at 4:00 PM", soon=True)
home_cal_none = status("Home", 0, clock=False) + bigclock() + event_card("", "", "", none=True)
home_cal_unlinked = home   # no calendar linked: the usage cards stay

CAL_ROWS = [("Night sleep","11 PM - 6 AM"),("Keys","Edit from your phone"),("Calendar","Linked, 3 events today"),("World clocks","London, New York, Tokyo"),("Bluetooth","On, connected"),("Wi-Fi","HomeNet")]
settings_cal = status("Settings", 4) + setrows(CAL_ROWS, hl=2)

phone_cal = (f'<div style="position: absolute; inset: 0; padding: 28px 20px; box-sizing: border-box; display: flex; flex-direction: column; gap: 14px">'
             f'{t("StreamdeckV2", 14, ACC)}{t("Calendar", 28)}'
             f'{t("Paste your calendar’s private iCal link. The deck checks it every 10 minutes and shows your next event on Home.", 16, MUTED, "white-space: normal; line-height: 22px")}'
             f'<div style="display: flex; flex-direction: column; gap: 6px"><label for="ical" style="font-size: 14px; color: {MUTED}">iCal link (.ics)</label>'
             f'<input id="ical" type="url" value="https://calendar.google.com/calendar/ical/.../basic.ics" style="height: 48px; padding: 0 12px; border-radius: 10px; border: 2px solid {LINE}; background: {BG}; color: {INK}; font: inherit; font-size: 14px"></div>'
             f'<div style="padding: 12px 14px; border-radius: 10px; background: {SURF}; display: flex; flex-direction: column; gap: 6px">{t("Where to find it", 14, INK)}'
             f'{t("Google: Settings, your calendar, Secret address in iCal format", 14, MUTED, "white-space: normal")}'
             f'{t("Outlook: Settings, Calendar, Shared calendars, Publish, ICS link", 14, MUTED, "white-space: normal")}</div>'
             f'<button type="button" style="height: 52px; border: 0; border-radius: 10px; background: {ACC}; color: {BG}; font: inherit; font-size: 18px">Save link</button>'
             f'<div style="display: flex; align-items: center; gap: 8px">{icon("check", 20, OK)}{t("Checked 2:30 PM: 3 events today", 14, OK)}</div>'
             f'{t("Anyone with this link can see your calendar, so it’s kept only on the deck and never shown again in full.", 14, MUTED, "white-space: normal")}</div>')

# ---- Theme previews ----
THEMES = {
 "Flight": dict(name="Flight deck", BG="#0A0D10", SURF="#161B20", INK="#E6EDF0", MUTED="#8A97A0", ACC="#FFB000", OK="#4FD08A", WARN="#FFB000", HIGH="#FF5A4F", LINE="#2A333B", body="'Barlow Condensed', sans-serif", disp="B612, sans-serif", fonts="family=B612&amp;family=Barlow+Condensed:wght@500"),
 "Led": dict(name="Retro LED", BG="#050505", SURF="#151010", INK="#FF7A68", MUTED="#C27A6E", ACC="#FF5A47", OK="#7BD66F", WARN="#FFB000", HIGH="#FF3B30", LINE="#33201D", body="'Share Tech Mono', monospace", disp=None, seg=True, fonts="family=Share+Tech+Mono"),
 "Hud": dict(name="Sci-fi HUD", BG="#060B18", SURF="#0F1A2E", INK="#D6F4FF", MUTED="#7FA3B8", ACC="#22D3EE", OK="#34E0A1", WARN="#FFC857", HIGH="#FF5C7A", LINE="#1E3048", body="Rajdhani, sans-serif", disp="Orbitron, sans-serif", fonts="family=Orbitron:wght@500&amp;family=Rajdhani:wght@500"),
 "Term": dict(name="Terminal", BG="#000000", SURF="#0B140D", INK="#B6F5C2", MUTED="#6FA37B", ACC="#39FF88", OK="#39FF88", WARN="#FFD166", HIGH="#FF6B6B", LINE="#1C2E20", body="'JetBrains Mono', monospace", disp="'JetBrains Mono', monospace", fonts="family=JetBrains+Mono:wght@500"),
 "Race": dict(name="Racing dash", BG="#141416", SURF="#222226", INK="#F5F5F5", MUTED="#A0A0A8", ACC="#FF3B30", OK="#4CD964", WARN="#FFCC00", HIGH="#FF3B30", LINE="#38383E", body="'Exo 2', sans-serif", disp="Saira, sans-serif", fonts="family=Saira:wght@500&amp;family=Exo+2:wght@500"),
 "Pixel": dict(name="Pixel", BG="#12101F", SURF="#201C36", INK="#F4F1FF", MUTED="#9A93C4", ACC="#FFD23F", OK="#5CE1A5", WARN="#FFD23F", HIGH="#FF6B8A", LINE="#332D52", body="Silkscreen, monospace", disp="VT323, monospace", fonts="family=Silkscreen&amp;family=VT323"),
}
_saved = (BG, SURF, INK, MUTED, ACC, OK, WARN, HIGH, LINE)
theme_files = {}
for key, th in THEMES.items():
    BG, SURF, INK, MUTED, ACC, OK, WARN, HIGH, LINE = th["BG"], th["SURF"], th["INK"], th["MUTED"], th["ACC"], th["OK"], th["WARN"], th["HIGH"], th["LINE"]
    DISPLAY, SEG = th.get("disp"), th.get("seg", False)
    f = f'font-family: {th["body"]}; font-weight: 500; font-variant-numeric: tabular-nums'
    h_body = status("Home", 0, clock=False) + bigclock() + bigstat(8,"CPU","38%",OK,38,"62°C") + bigstat(165,"GPU","72%",WARN,72,"81°C") + bigstat(323,"RAM","58%",OK,58,"18.6 GB")
    m_body = monitor_board("gpu")
    theme_files[f"Theme{key}Home.dc.html"] = (f'{th["name"]}: Home', h_body, BG, f, th["fonts"], INK)
    theme_files[f"Theme{key}Monitor.dc.html"] = (f'{th["name"]}: Monitor', m_body, BG, f, th["fonts"], INK)
BG, SURF, INK, MUTED, ACC, OK, WARN, HIGH, LINE = _saved
DISPLAY, SEG = None, False

# Device overview, drawn at 6.536 px per mm from PCB coordinates (480 px / 73.44 mm)
S = 6.536
X0, Y0 = 62, 52
cap = 118
keys = ""
for r, ky in enumerate((124.345, 143.395)):
    for i in range(7):
        n = r * 7 + i + 1
        x = (88.89 + 19.05 * i - X0) * S - cap / 2
        y = (ky - Y0) * S - cap / 2
        keys += f'<button aria-label="Key {n}" style="position: absolute; left: {x:.0f}px; top: {y:.0f}px; width: {cap}px; height: {cap}px; border: 1px solid {LINE}; border-radius: 10px; background: #1F252E; padding: 0; color: {MUTED}; font-size: 20px; {FONT}">{n}</button>'
knobs_dev = ""
for n, (kx, ky), ic in zip((1,2,3,4), ((176,68.5),(200,68.5),(176,92.5),(200,92.5)), ("volume","mic","sun","pages")):
    d = 131
    x = (kx - X0) * S - d / 2
    y = (ky - Y0) * S - d / 2
    knobs_dev += f'<div style="position: absolute; left: {x:.0f}px; top: {y:.0f}px; width: {d}px; height: {d}px; border-radius: 50%; background: #1F252E; border: 1px solid {LINE}; box-sizing: border-box; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4px">{icon(ic,32,MUTED)}{t(f"Knob {n}",14,MUTED)}</div>'
sx, sy = (81.95 - X0) * S, (58.52 - Y0) * S
device = f'<div style="position: absolute; inset: 0; background: #14181E; border-radius: 16px"></div><div style="position: absolute; left: {sx:.0f}px; top: {sy:.0f}px; width: 480px; height: 320px; outline: 8px solid #05070A"><dc-import name="Home" hint-size="480px,320px"></dc-import></div>{knobs_dev}{keys}'

# Style sheet
def swatch(c, name, use):
    return f'<div style="display: flex; align-items: center; gap: 12px"><span style="width: 44px; height: 44px; border-radius: 8px; background: {c}; border: 1px solid {LINE}; flex: none; display: block"></span><div style="display: flex; flex-direction: column; gap: 2px">{t(name+" "+c,14)}{t(use,14,MUTED)}</div></div>'

col1 = "".join(swatch(*s) for s in [(BG,"Background","Screen"),(SURF,"Surface","Cards and key tiles"),(INK,"Ink","Text and icons"),(MUTED,"Muted","Labels"),(ACC,"Accent","Focus, active key, knob arcs")])
col2 = "".join(swatch(*s) for s in [(OK,"OK","Load under 60%, temp under 65°C"),(WARN,"Warn","Load under 85%, temp under 80°C"),(HIGH,"High","Above that, and alerts")])
types = "".join(f'<div style="display: flex; align-items: baseline; gap: 12px">{t(s+" px",14,MUTED,"width: 44px; flex: none")}{t(ex,int(s))}</div>' for s,ex in [("96","2:32"),("40","72%"),("28","Airhorn"),("20","Monitor"),("14","Labels, 42 MB/s")])

def zone(x, y, w, h, txt):
    return f'<div style="position: absolute; left: {x}px; top: {y}px; width: {w}px; height: {h}px; box-sizing: border-box; background: {SURF}; border: 1px solid {ACC}; border-radius: 4px; display: flex; align-items: center; justify-content: center; text-align: center">{t(txt,14,INK,"white-space: pre-line")}</div>'

zones = f'<div style="position: relative; width: 480px; height: 320px; background: {BG}; outline: 1px solid {LINE}">' + zone(8,0,464,32,"Status bar 464 × 32 (hidden on Lock and Monitor)") + zone(8,36,464,276,"Page content 464 × 276\nHolding Knob 4 swaps this for the knob cards and key map") + '</div>'
style = f'<div style="padding: 40px; display: grid; grid-template-columns: 300px 280px 480px; gap: 40px; box-sizing: border-box"><div style="display: flex; flex-direction: column; gap: 14px">{t("Colors",20)}{col1}</div><div style="display: flex; flex-direction: column; gap: 14px">{t("Load scale",20)}{col2}<div style="height: 12px"></div>{t("Montserrat",20)}{types}</div><div style="display: flex; flex-direction: column; gap: 14px">{t("Screen layout, 480 × 320",20)}{zones}</div></div>'


# ---- Two clocks on the lock screen (optional, Settings > Lock screen clocks) ----
def lock_weather_line():
    return f'<div style="display: flex; align-items: center; gap: 12px">{wicon("partly", 40)}{t("29°", 28)}{t("Partly cloudy", 20, MUTED)}</div>'

def clock_col(hm, ampm, city, country, day=None, big=72):
    d = t(day, 14, ACC) if day else ""
    return (f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; align-items: center; gap: 2px">'
            f'<div style="display: flex; align-items: baseline; gap: 6px">{t(hm, big)}{t(ampm, 20, MUTED)}</div>'
            f'<div style="display: flex; align-items: baseline; gap: 6px">{t(city, 20)}{t(country, 14, MUTED)}</div>{d}</div>')

def lock_two_side(pill=False):
    p = (f'<div style="display: flex; align-items: center; gap: 8px; height: 30px; padding: 0 14px; border-radius: 15px; background: #1A1F27">'
         f'<span style="width: 10px; height: 10px; border-radius: 5px; background: {TOMATO}; display: block"></span>{t("Focus 18:42 left", 20)}</div>') if pill else ""
    return (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 14px">'
            f'<div style="width: 464px; display: flex; align-items: center">'
            + clock_col("2:32", "PM", "Dhaka", "Bangladesh")
            + f'<div style="width: 1px; height: 96px; background: {LINE}"></div>'
            + clock_col("8:32", "AM", "London", "United Kingdom")
            + f'</div>{t("Friday, 6 Nov 2026", 20)}{lock_weather_line()}{p}</div>')

def lock_two_stack(second=("New York", "United States", "3:32", "AM", "Today")):
    c, co, hm, ap, day = second
    return (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8px">'
            f'<div style="display: flex; align-items: baseline; gap: 12px">{t("2:32", 96)}{t("PM", 28, MUTED)}</div>'
            f'<div style="display: flex; align-items: baseline; gap: 8px; margin-top: -6px">{t("Dhaka", 20)}{t("Bangladesh", 14, MUTED)}</div>'
            f'<div style="margin-top: 4px; display: flex; align-items: center; gap: 12px; height: 44px; padding: 0 16px; border-radius: 22px; background: #11151B">'
            f'{t(hm, 28)}{t(ap, 14, MUTED)}<div style="width: 1px; height: 22px; background: {LINE}"></div>{t(c, 20)}{t(co + ", " + day, 14, MUTED)}</div>'
            f'{t("Friday, 6 Nov 2026", 20)}{lock_weather_line()}</div>')

lock_two = lock_two_side()
lock_two_timer = lock_two_side(pill=True)
lock_two_stacked = lock_two_stack()
lock_two_tomorrow = (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 14px">'
                     f'<div style="width: 464px; display: flex; align-items: center">'
                     + clock_col("2:32", "PM", "Dhaka", "Bangladesh")
                     + f'<div style="width: 1px; height: 96px; background: {LINE}"></div>'
                     + clock_col("5:32", "PM", "Tokyo", "Japan", "Same day, +3 h").replace("Same day, +3 h", "Today, +3 h")
                     + f'</div>{t("Friday, 6 Nov 2026", 20)}{lock_weather_line()}</div>')
lock_two_nextday = (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 14px">'
                    f'<div style="width: 464px; display: flex; align-items: center">'
                    + clock_col("11:32", "PM", "Dhaka", "Bangladesh")
                    + f'<div style="width: 1px; height: 96px; background: {LINE}"></div>'
                    + clock_col("2:32", "AM", "Tokyo", "Japan", "Tomorrow")
                    + f'</div>{t("Friday, 6 Nov 2026", 20)}{lock_weather_line()}</div>')

LOCK_ROWS = [("Clock after", "5 min"), ("Robot face", "Sometimes"), ("Night sleep", "11 PM - 6 AM"), ("Lock screen clocks", "Two: Dhaka and London"),
             ("Calendar", "Linked, 3 events today"), ("World clocks", "5 clocks")]
settings_lockclocks = status("Settings", 4) + setrows(LOCK_ROWS, hl=3)
lockclocks_pick = status("Lock screen clocks", 4) + pickrows([("One clock", "Dhaka"), ("Two clocks", ""), ("Second clock", "London, United Kingdom"), ("Layout", "Side by side")], 2, check=1)
lockclocks_layout = status("Layout", 4) + pickrows([("Side by side", "two clocks the same size"), ("Big and small", "your city first")], 0, check=0)

# ---- World clocks: as many as you like, scrolled with Knob 4 ----
WORLD6 = [("Dhaka", "2:32 PM", "Today, Here", "sunny"), ("London", "8:32 AM", "Today, -6 h", "sunny"), ("New York", "3:32 AM", "Today, -11 h", "night"),
          ("Tokyo", "5:32 PM", "Today, +3 h", "night"), ("Sydney", "7:32 PM", "Today, +5 h", "night"), ("Dubai", "12:32 PM", "Today, -2 h", "sunny")]

def world_list(first, hl=None, total=6, shown=4):
    rows = ""
    for i in range(first, min(first + shown, total)):
        c, tm, sub, w = WORLD6[i]
        on = i == hl
        rows += (f'<div style="height: 50px; box-sizing: border-box; padding: 0 14px; border-radius: 8px; background: {SURF}; display: flex; align-items: center; gap: 12px; {"border: 3px solid " + ACC if on else ""}">'
                 f'{wicon(w, 32)}<div style="flex: 1; display: flex; flex-direction: column">{t(c, 20)}{t(sub, 14, MUTED)}</div>{t(tm, 28)}</div>')
    # scroll bar on the right edge: where the shown rows sit in the whole list
    track_h = 212
    thumb_h = round(track_h * shown / total)
    thumb_y = round(track_h * first / total)
    bar_ = (f'<div style="position: absolute; left: 474px; top: 92px; width: 4px; height: {track_h}px; border-radius: 2px; background: {LINE}">'
            f'<div style="position: absolute; left: 0; top: {thumb_y}px; width: 4px; height: {thumb_h}px; border-radius: 2px; background: {ACC}"></div></div>')
    return (f'<div style="position: absolute; left: 8px; top: 92px; width: 462px; display: flex; flex-direction: column; gap: 4px">{rows}</div>' + bar_)

def world_page(first, hl=None, chip_hl=False, count_txt="6 clocks: turn Knob 4 to scroll"):
    head = card(8, 36, 464, 48, f'<div style="height: 100%; box-sizing: border-box; padding: 0 8px; display: flex; align-items: center; justify-content: space-between">'
                                f'{timer_chip("World clocks", "globe", chip_hl)}{t(count_txt, 14, MUTED)}</div>')
    return status("Timer", 3) + head + world_list(first, hl)

world_top = world_page(0)
world_scrolled = world_page(2, hl=5, count_txt="Clock 6 of 6")

WORLD_SET_ROWS = [("How many clocks", "6"), ("Clock 1", "London"), ("Clock 2", "New York"), ("Clock 3", "Tokyo"), ("Clock 4", "Sydney"), ("Clock 5", "Dubai")]
world_settings = status("World clocks", 4) + setrows(WORLD_SET_ROWS, hl=0)
world_count_pick = status("How many clocks", 4) + pickrows([("1", ""), ("2", ""), ("3", ""), ("4", ""), ("5", ""), ("6", "")], 5, check=5)


# ---- PC companion app: what the deck shows ----
def cover(size, label="[Cover]"):
    return (f'<div role="img" aria-label="Album cover" style="width: {size}px; height: {size}px; flex: none; border-radius: {max(4, size // 10)}px; background: #3A3550; '
            f'display: flex; align-items: center; justify-content: center">{t(label, 14 if size >= 60 else 9, "#C5CCD6") if label else ""}</div>')

def music_card(y=36, h=150, hl=False):
    return card(8, y, 464, h, f'<div style="height: 100%; box-sizing: border-box; padding: 12px; display: flex; gap: 14px">'
                f'{cover(126)}<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 4px">'
                f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 8px">{icon("music", 20, ACC)}{t("Now playing", 14, MUTED)}</div>{t("Spotify", 14, MUTED)}</div>'
                f'{t("[Song title]", 28)}{t("[Artist]", 20, MUTED)}<div style="flex: 1"></div>'
                f'<div style="display: flex; align-items: center; gap: 10px">{t("1:42", 14, MUTED)}<div style="flex: 1">{bar(43, ACC, 6)}</div>{t("3:58", 14, MUTED)}</div></div></div>',
                f"border: 3px solid {ACC}" if hl else "")

snd_low = card(8, 194, 464, 118, f'<div style="height: 100%; box-sizing: border-box; padding: 12px 16px; display: flex; flex-direction: column; gap: 10px">'
               f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 8px">{icon("wave", 20, MUTED)}{t("Last sound: Airhorn", 14, MUTED)}</div>{t("Press Knob 4 to pick a sound", 14, MUTED)}</div>'
               f'<div style="display: flex; align-items: center; gap: 12px">{icon("volume", 24, INK)}{t("Knob 1", 14, MUTED)}<div style="flex: 1">{bar(70, INK, 8)}</div>{t("70%", 20)}</div>'
               f'<div style="display: flex; gap: 12px">{t("Knob 2: previous / next track", 14, MUTED)}<div style="flex: 1"></div>{t("Knob 2 press: play / pause", 14, MUTED)}</div></div>')
sounds_music = status("Sounds", 2) + music_card() + snd_low

lock_music = (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 12px">'
              f'<div style="display: flex; align-items: baseline; gap: 12px">{t("2:32", 120)}{t("PM", 28, MUTED)}</div>'
              f'<div style="margin-top: -8px">{t("Friday, 6 Nov 2026", 20)}</div>'
              f'<div style="display: flex; align-items: center; gap: 12px">{wicon("partly", 40)}{t("29°", 28)}{t("Partly cloudy", 20, MUTED)}</div>'
              f'<div style="display: flex; align-items: center; gap: 8px; height: 30px; padding: 0 14px; border-radius: 15px; background: #11151B">{cover(22, "")}{t("[Song title]", 14)}{t("[Artist]", 14, MUTED)}</div></div>')

def keys_pill(name):
    return (f'<div style="display: flex; align-items: center; gap: 6px; height: 22px; padding: 0 8px; border-radius: 11px; background: {SURF}">'
            f'{icon("pages", 14, ACC)}{t(name, 14)}</div>')

home_profile = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + keys_pill("VS Code"), 1)
                + bigclock() + bigstat(8, "CPU", "38%", OK, 38, "62°C") + bigstat(165, "GPU", "72%", WARN, 72, "81°C") + bigstat(323, "RAM", "58%", OK, 58, "18.6 GB"))
profile_toast = home + card(96, 8, 288, 84, f'<div style="height: 100%; padding: 8px 14px; box-sizing: border-box; display: flex; align-items: center; gap: 12px">'
                            f'{icon("pages", 40, ACC)}<div style="display: flex; flex-direction: column; gap: 2px">{t("Keys switched", 14, ACC)}{t("VS Code", 20)}</div></div>', f"border: 2px solid {ACC}")
home_music_pill = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' +
                   f'<div style="display: flex; align-items: center; gap: 6px; height: 22px; padding: 0 8px; border-radius: 11px; background: {SURF}">{icon("music", 14, ACC)}{t("[Song title]", 14)}</div>', 1)
                   + bigclock() + bigstat(8, "CPU", "38%", OK, 38, "62°C") + bigstat(165, "GPU", "72%", WARN, 72, "81°C") + bigstat(323, "RAM", "58%", OK, 58, "18.6 GB"))

def fs_gauge_note(x, label, v, c, temp, tc, note=None):
    return card(x, 8, 150, 152, f'<div style="display: flex; flex-direction: column; align-items: center; padding-top: 8px">{arc(v, 112, 9, c, t(f"{v}%", 28, c))}'
                f'<div style="display: flex; justify-content: space-between; width: 126px; margin-top: -6px">{t(label, 14, MUTED)}{t(temp, 14, tc)}</div>'
                + (f'<div style="margin-top: 2px">{t(note, 14, MUTED)}</div>' if note else "") + '</div>')

react_knob_app = home + card(92, 104, 296, 112, f'<div style="height: 100%; padding: 8px 16px; box-sizing: border-box; display: flex; align-items: center; gap: 12px">'
                            f'{robot_svg("glance", 120, 60)}<div style="flex: 1; display: flex; flex-direction: column; gap: 4px">{t("Knob 2: Discord", 14, MUTED)}'
                            f'<div style="display: flex; align-items: baseline; gap: 8px">{t("60%", 28)}{t("volume", 14, MUTED)}</div>{bar(60, ACC, 6)}</div></div>', f"border: 3px solid {ACC}")
knob_controls_app = None

monitor_notemp = (fs_gauge_note(8, "CPU", 38, OK, "--", MUTED) + fsgauge(166, "GPU", 72, WARN, "81°C", HIGH) + fs_ram + fs_net
                  + card(8, 168, 464, 144, f'<div style="height: 100%; box-sizing: border-box; padding: 14px 16px; display: flex; flex-direction: column; gap: 8px">'
                                           f'{t("CPU temperature is off", 20)}{t("On the PC: StreamdeckV2 app, Stats, Allow CPU temperature.", 14, MUTED, "white-space: normal")}'
                                           f'{t("GPU: NVIDIA GeForce RTX 4070", 14, MUTED)}</div>'))


# ---- Touch: swipe between pages, tap what you'd highlight and press ----
def finger(x, y):
    """Where a fingertip touches: a soft white dot."""
    return (f'<div aria-hidden="true" style="position: absolute; left: {x-20}px; top: {y-20}px; width: 40px; height: 40px; border-radius: 20px; '
            f'background: rgba(255,255,255,.22); border: 2px solid rgba(255,255,255,.75); box-sizing: border-box"></div>')

def swipe_trail(x0, x1, y):
    """A swipe from x0 to x1: a fading line ending in the fingertip."""
    a, b = min(x0, x1), max(x0, x1)
    grad = "to left" if x1 < x0 else "to right"
    return (f'<div aria-hidden="true" style="position: absolute; left: {a}px; top: {y-3}px; width: {b-a}px; height: 6px; border-radius: 3px; '
            f'background: linear-gradient({grad}, rgba(255,255,255,.6), rgba(255,255,255,0))"></div>' + finger(x1, y))

def drag_trail(x, y0, y1):
    a, b = min(y0, y1), max(y0, y1)
    grad = "to top" if y1 < y0 else "to bottom"
    return (f'<div aria-hidden="true" style="position: absolute; left: {x-3}px; top: {a}px; width: 6px; height: {b-a}px; border-radius: 3px; '
            f'background: linear-gradient({grad}, rgba(255,255,255,.6), rgba(255,255,255,0))"></div>' + finger(x, y1))

def back_chip(x, y, label="Back"):
    """The Back button touch adds wherever 'Hold Knob 4 to go back' was."""
    return (f'<button type="button" style="position: absolute; left: {x}px; top: {y}px; height: 32px; padding: 0 14px 0 8px; border: 1px solid {LINE}; border-radius: 16px; '
            f'background: {BG}; color: {INK}; font: inherit; display: flex; align-items: center; gap: 4px">'
            f'<span style="display:block; transform: scaleX(-1)">{icon("chevron", 20, INK)}</span>{t(label, 14)}</button>')

def slid(body, dx):
    """A whole page shifted sideways, as it is mid-slide."""
    return f'<div style="position: absolute; left: {dx}px; top: 0; width: 480px; height: 320px; background: {BG}">{body}</div>'

# 1. Swipe left on Home: Monitor slides in from the right; the page dots follow
touch_swipe = slid(home, -190) + slid(monitor, 290) + f'<div style="position: absolute; left: 289px; top: 0; width: 1px; height: 320px; background: {LINE}"></div>' + swipe_trail(420, 250, 250)

# 2. Tap a card: same as highlighting it and pressing Knob 4 (the GPU opens)
touch_tap = monitor_board("gpu") + finger(240, 84)

# 3. In a detail view, Back replaces the "hold Knob 4" hint; swiping right also goes back
touch_back = monitor_focus.replace(t(HINT,14,MUTED,"white-space: normal; text-align: center; width: 192px"), "") + back_chip(74, 268) + finger(110, 284)

# 4. Lists: drag up or down to scroll, tap a row to pick it; Back sits in the status bar
def back_status(title):
    return (f'<div style="position: absolute; left: 8px; top: 0; width: 464px; height: 32px; display: flex; align-items: center; gap: 8px">'
            f'<button type="button" aria-label="Back" style="height: 28px; width: 36px; padding: 0; border: 1px solid {LINE}; border-radius: 14px; background: {BG}; display: flex; align-items: center; justify-content: center">'
            f'<span style="display:block; transform: scaleX(-1)">{icon("chevron", 18, INK)}</span></button>{t(title, 20)}<div style="flex: 1"></div>{t("2:32 PM", 14, MUTED)}{battery(78, INK)}{t("78%", 14)}</div>')
touch_list = back_status("Theme") + f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{theme_rows}</div>' + drag_trail(400, 270, 150)

# 5. Timer: tap a control to use it straight away
touch_timer = status("Timer", 3) + timer_card("Focus", TOMATO, "25:00", 0, "Ready", "Then a 5 min break", 0, 0) + timer_controls(FOCUS_CTRL(False), hl=0) + finger(66, 262)

files_touch = {
 "TouchSwipe.dc.html": ("Swipe left or right: the next page slides in", touch_swipe),
 "TouchTap.dc.html": ("Tap a card: it opens, as with Knob 4", touch_tap),
 "TouchBack.dc.html": ("Detail view: tap Back (or swipe right)", touch_back),
 "TouchList.dc.html": ("Lists: drag to scroll, tap a row to pick", touch_list),
 "TouchTimer.dc.html": ("Timer: tap a control to use it", touch_timer),
}


# ---- PC games: frame rate from PresentMon, through the PC app ----
fps_pts = [138,142,141,139,144,143,140,96,120,137,141,142,145,143,139,140,142,144,141,138,140,143,142,141]

def game_card(hl=False):
    """Monitor's Network card while a game is running: just the game and its frame rate. The 1% low,
    frame time and graph are one tap away, in the game detail view."""
    b = f"border: 3px solid {ACC}; " if hl else ""
    return card(324, 88, 148, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 8px 10px; display: flex; flex-direction: column; justify-content: space-between">'
                f'<div style="display:flex; align-items: center; gap: 6px; min-width: 0">{icon("game", 16, MUTED, 2)}'
                f'<span style="font-size: 14px; line-height: 17px; color: {MUTED}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">Cyberpunk 2077</span></div>'
                f'<div style="display:flex; align-items: baseline; gap: 6px">{t("142",28,OK)}{t("fps",14,MUTED)}</div></div>', b)

def monitor_game(hl=None):
    base = monitor_board(hl)
    i = base.index('Down')                     # swap the Network card for the Game card
    start = base.rfind('<div style="position: absolute; left: 324px; top: 88px', 0, i)
    depth, j = 0, start
    while True:                                # find the end of that card's outer div
        if base.startswith('<div', j):
            depth += 1
        elif base.startswith('</div>', j):
            depth -= 1
            if depth == 0:
                j += len('</div>')
                break
        j += 1
    return base[:start] + game_card(hl == "net") + base[j:]

fps_chart = (f'<svg width="240" height="84" viewBox="0 0 240 84" role="img" aria-label="Frame rate, last 60 seconds" style="display:block">'
             f'<path d="M0 21H240M0 42H240M0 63H240" stroke="{LINE}" stroke-width="1"/>'
             f'<path d="{path([v * 100 // 160 for v in fps_pts],240,84)}" fill="none" stroke="{OK}" stroke-width="2"/></svg>')
# Game detail: laid out like the CPU and GPU detail views. The arc fills against the monitor's
# refresh rate, so a full ring means the game keeps up with the screen.
game_focus = card(8, 8, 464, 304, f'<div style="height: 100%; box-sizing: border-box; padding: 12px; display: flex; gap: 16px">'
                  f'<div style="display: flex; flex-direction: column; align-items: center; flex: none; width: 192px">'
                  f'{arc(99, 192, 14, OK, t("142", 40, OK) + t("fps", 14, MUTED))}'
                  f'{t("of 144 Hz", 14, MUTED, "margin-top: -14px")}'
                  f'<div style="flex: 1"></div></div>'
                  f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 8px">'
                  f'<div style="display:flex; align-items: center; gap: 8px; min-width: 0">{icon("game", 18, INK, 2)}'
                  f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">Cyberpunk 2077</span></div>'
                  f'{statline("Frame time","7.0 ms")}{statline("1% low","98 fps",WARN)}{statline("Average, 1 min","139 fps")}{statline("GPU","97%",HIGH)}'
                  f'<div style="flex: 1"></div><div style="display:flex; justify-content: space-between">{t("Last 60 s",14,MUTED)}{t("PresentMon",12,MUTED)}</div>{fps_chart}</div></div>',
                  f"border: 3px solid {ACC}") + back_chip(58, 264)

monitor_game_plain = monitor_game()
monitor_game_hl = monitor_game("net")

files_games = {
 "MonitorGame.dc.html": ("Monitor: a game running (the Network card shows its frame rate)", monitor_game_plain),
 "MonitorGameFocus.dc.html": ("Game detail: frame rate, frame time, 1% low", game_focus),
}

# ---- From anywhere: the deck reaches the PC over the internet, through a relay ----
def status_remote(title, pg, state="on"):
    """The status bar while the PC is reached over the internet: a globe in place of the PC mark
    (accent when connected, red when the PC can't be reached)."""
    base = status(title, pg)
    globe = icon("globe", 22, ACC if state == "on" else HIGH)
    return base.replace(icon("pc", 24, INK), globe, 1)

def remote_card(state):
    """Settings, From anywhere: what the link is doing and what to do about it."""
    if state == "on":
        tag, tc = "Connected", OK
        head = "Your PC is reached over the internet"
        lines = [("Relay", "eu.hivemq.cloud"), ("Round trip", "84 ms"), ("Keys", "pressed by the PC app")]
        foot = "Plugged in by USB, the deck uses the cable instead."
    elif state == "pc_off":
        tag, tc = "PC not reached", HIGH
        head = "The relay answers, but your PC doesn't"
        lines = [("Relay", "eu.hivemq.cloud"), ("PC last seen", "12 min ago"), ("Keys", "not sent")]
        foot = "Check the PC is on and the StreamdeckV2 app is running."
    else:
        tag, tc = "Not set up", MUTED
        head = "Use the deck away from your PC"
        lines = [("1", "Make a free relay account (HiveMQ Cloud)"), ("2", "Type its details in the PC app, Options"),
                 ("3", "Plug the deck in once: the PC app sends them")]
        foot = "Messages are encrypted with a key only your deck and PC know."
    rows = "".join(f'<div style="display:flex; gap: 12px; align-items: baseline">{t(a, 14, MUTED, "width: 96px; flex: none")}{t(b, 14 if state == "off" else 20)}</div>' for a, b in lines)
    pill = f'<span style="padding: 2px 10px; border-radius: 10px; background: {SURF if state == "off" else BG}; border: 1px solid {tc}; color: {tc}; font-size: 14px; line-height: 18px">{tag}</span>'
    return card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 14px 16px; display: flex; flex-direction: column; gap: 12px">'
                f'<div style="display:flex; align-items: center; gap: 10px">{icon("globe", 28, ACC if state == "on" else (HIGH if state == "pc_off" else MUTED))}{t("From anywhere", 20)}<div style="flex:1"></div>{pill}</div>'
                f'{t(head, 14, INK)}<div style="display:flex; flex-direction: column; gap: 10px">{rows}</div><div style="flex: 1"></div>'
                f'{t(foot, 14, MUTED, "white-space: normal")}</div>')

REMOTE_ROWS = [("Wi-Fi", "HomeNet"), ("From anywhere", "On, connected"), ("Region", "Dhaka, Bangladesh"), ("Temperature", "°C"), ("Touch", "Recalibrate"), ("About", "v2")]
remote_settings = status_remote("Settings", 4) + setrows(REMOTE_ROWS, hl=1)
remote_on = back_status("From anywhere") + remote_card("on")
remote_pcoff = back_status("From anywhere") + remote_card("pc_off")
remote_off = back_status("From anywhere") + remote_card("off")
remote_home = home.replace(icon("pc", 24, INK), icon("globe", 22, ACC), 1)   # Home as usual, with the globe

files_remote = {
 "RemoteHome.dc.html": ("Home, away from the PC: a globe for the internet link", remote_home),
 "RemoteSettings.dc.html": ("Settings: the From anywhere row", remote_settings),
 "RemoteOn.dc.html": ("From anywhere: connected", remote_on),
 "RemotePcOff.dc.html": ("From anywhere: relay fine, PC not reached", remote_pcoff),
 "RemoteOff.dc.html": ("From anywhere: not set up yet", remote_off),
}

# ---- Music controls, cover cache, notifications, mic mute light, song line on Home ----
ICONS.setdefault("micoff2", '<path d="M2 2l20 20"/><path d="M9 9v2a3 3 0 0 0 5 2"/><path d="M15 9V5a3 3 0 0 0-6-1"/><path d="M5 11a7 7 0 0 0 11 5.5"/><path d="M12 18v4"/>')
ICONS.setdefault("download", '<path d="M12 3v12"/><path d="m7 10 5 5 5-5"/><path d="M4 20h16"/>')

def ctrl_btn(ic, size=44, primary=False):
    bg = ACC if primary else BG
    return (f'<div style="width: {size + 12}px; height: {size}px; border-radius: {size // 2}px; background: {bg}; border: 1px solid {LINE if not primary else ACC}; '
            f'display: flex; align-items: center; justify-content: center; flex: none">{icon(ic, size // 2, BG if primary else INK, 2)}</div>')

def music_card_ctrl(playing=True):
    """Sounds while music plays: the card grows a row of Previous, Play/Pause, Next under the song."""
    return card(8, 36, 464, 196, f'<div style="height: 100%; box-sizing: border-box; padding: 12px 14px; display: flex; flex-direction: column; gap: 10px">'
                f'<div style="display: flex; gap: 14px">{cover(120)}<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 4px">'
                f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 8px">{icon("music", 18, ACC)}{t("Now playing" if playing else "Paused", 14, MUTED)}</div>{t("Spotify", 14, MUTED)}</div>'
                f'{t("[Song title]", 28)}{t("[Artist]", 20, MUTED)}<div style="flex: 1"></div>'
                f'<div style="display: flex; gap: 10px; align-items: center">{ctrl_btn("prev")}{ctrl_btn("pause" if playing else "play", 44, True)}{ctrl_btn("next")}</div></div></div>'
                f'<div style="display: flex; align-items: center; gap: 10px">{t("1:42", 14, MUTED)}<div style="flex: 1">{bar(43, ACC, 6)}</div>{t("3:58", 14, MUTED)}</div></div>')

snd_low_short = card(8, 240, 464, 72, f'<div style="height: 100%; box-sizing: border-box; padding: 10px 16px; display: flex; flex-direction: column; justify-content: center; gap: 6px">'
                     f'<div style="display: flex; align-items: center; gap: 8px">{icon("wave", 18, MUTED)}{t("Sounds: press Knob 4 to pick one", 14, MUTED)}</div>'
                     f'{t("Tap the buttons, or use the media keys", 14, MUTED)}</div>')
sounds_controls = status("Sounds", 2) + music_card_ctrl() + snd_low_short + finger(237, 172)

def lock_song(controls=True):
    btns = (f'<span style="width: 1px; height: 18px; background: {LINE}; display: block"></span>'
            f'{icon("prev", 16, INK, 2)}{icon("pause", 16, INK, 2)}{icon("next", 16, INK, 2)}') if controls else ""
    return (f'<div style="display: flex; align-items: center; gap: 10px; height: 34px; padding: 0 14px 0 6px; border-radius: 17px; background: #11151B">'
            f'{cover(24, "")}{t("[Song title]", 14)}{t("[Artist]", 14, MUTED)}{btns}</div>')

lock_music_ctrl = (f'<div style="position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 12px">'
                   f'<div style="display: flex; align-items: baseline; gap: 12px">{t("2:32", 120)}{t("PM", 28, MUTED)}</div>'
                   f'<div style="margin-top: -8px">{t("Friday, 6 Nov 2026", 20)}</div>'
                   f'<div style="display: flex; align-items: center; gap: 12px">{wicon("partly", 40)}{t("29°", 28)}{t("Partly cloudy", 20, MUTED)}</div>'
                   f'{lock_song()}</div>')

def song_pill(title="[Song title]"):
    return (f'<div style="display: flex; align-items: center; gap: 6px; height: 24px; padding: 0 10px 0 3px; border-radius: 12px; background: {SURF}; max-width: 170px">'
            f'{cover(18, "")}<span style="font-size: 14px; line-height: 17px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{title}</span></div>')

home_song = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + song_pill(), 1)
             + bigclock() + bigstat(8, "CPU", "38%", OK, 38, "62°C") + bigstat(165, "GPU", "72%", WARN, 72, "81°C") + bigstat(323, "RAM", "58%", OK, 58, "18.6 GB"))

def mic_off_pill():
    return (f'<div style="display: flex; align-items: center; gap: 4px; height: 22px; padding: 0 8px 0 5px; border-radius: 11px; background: #4A1F22">'
            f'{icon("micoff2", 14, HIGH, 2)}{t("Mic off", 14, HIGH)}</div>')

home_mic = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + mic_off_pill(), 1)
            + bigclock() + bigstat(8, "CPU", "38%", OK, 38, "62°C") + bigstat(165, "GPU", "72%", WARN, 72, "81°C") + bigstat(323, "RAM", "58%", OK, 58, "18.6 GB"))
lock_mic = (f'<div style="position: absolute; right: 12px; top: 10px">{mic_off_pill()}</div>' + lock_music_ctrl)

def notify(app, title, body, ic=None, letter=None, tone=ACC, when="now"):
    """A notification from the PC (or the deck's calendar): a card over the top of any page for 6 s."""
    badge = icon(ic, 26, tone, 2) if ic else t(letter, 20, BG)
    return card(40, 6, 400, 80, f'<div style="height: 100%; box-sizing: border-box; padding: 10px 14px; display: flex; gap: 12px; align-items: center">'
                f'<div style="width: 44px; height: 44px; border-radius: 12px; flex: none; display: flex; align-items: center; justify-content: center; background: {tone if letter else BG}; border: {"0" if letter else "1px solid " + LINE}">{badge}</div>'
                f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 2px">'
                f'<div style="display: flex; justify-content: space-between">{t(app, 14, tone)}{t(when, 14, MUTED)}</div>'
                f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{title}</span>'
                f'<span style="font-size: 14px; line-height: 17px; color: {MUTED}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{body}</span></div></div>',
                f"border: 2px solid {tone}; box-shadow: 0 6px 18px rgba(0,0,0,.5)")

notify_discord = monitor_board() + notify("Discord", "Rafi in #general", "are we still on for tonight?", letter="D", tone="#5865F2")
notify_download = home + notify("Download finished", "ubuntu-24.04.iso", "6.1 GB, in Downloads", ic="download", tone=OK)
notify_calendar = home + notify("Calendar, in 10 min", "Team stand-up", "3:00 - 3:15 PM", ic="calendar", tone=WARN, when="2:50 PM")

def app_switch(name, letter, tone):
    """The app in front changed: a small card at the top for 1.5 s (no tap needed)."""
    return card(110, 8, 260, 56, f'<div style="height: 100%; box-sizing: border-box; padding: 0 14px 0 8px; display: flex; gap: 10px; align-items: center">'
                f'<div style="width: 40px; height: 40px; border-radius: 10px; flex: none; display: flex; align-items: center; justify-content: center; background: {tone}">{t(letter, 20, BG)}</div>'
                f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 0">{t("Switched to", 14, MUTED)}'
                f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{name}</span></div></div>',
                f"border: 2px solid {LINE}; box-shadow: 0 6px 18px rgba(0,0,0,.5)")

app_switch_board = monitor_board() + app_switch("Visual Studio Code", "V", "#2E9BE8")

def sched_soon():
    ring = (f'<div style="width: 48px; height: 48px; flex: none; position: relative">'
            f'<svg width="48" height="48" viewBox="0 0 48 48" style="position: absolute; inset: 0"><circle cx="24" cy="24" r="20" fill="none" stroke="{LINE}" stroke-width="5"/>'
            f'<circle cx="24" cy="24" r="20" fill="none" stroke="{ACC}" stroke-width="5" stroke-dasharray="75 126" transform="rotate(-90 24 24)" stroke-linecap="round"/></svg>'
            f'<div style="position: absolute; inset: 0; display: flex; align-items: center; justify-content: center">{t("3", 20)}</div></div>')
    return card(40, 6, 400, 80, f'<div style="height: 100%; box-sizing: border-box; padding: 0 10px 0 14px; display: flex; gap: 12px; align-items: center">{ring}'
                f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 2px">{t("Scheduled key, 8:55 AM", 14, ACC)}'
                f'{t("Open Teams", 20)}{t("Ctrl + Alt + T", 14, MUTED)}</div>'
                f'<div style="width: 92px; height: 52px; border-radius: 8px; background: #242A33; display: flex; align-items: center; justify-content: center">{t("Cancel", 20)}</div></div>',
                f"border: 2px solid {ACC}; box-shadow: 0 6px 18px rgba(0,0,0,.5)")

sched_soon_board = home + sched_soon()
sched_done_board = home + notify("Scheduled key, 8:55 AM", "Open Teams", "Pressed Ctrl + Alt + T on the PC", ic="check", tone=OK)
sched_missed_board = home + notify("Scheduled key missed", "Open Teams, 8:55 AM", "The deck wasn't connected to the PC", ic="alert", tone=WARN)

def sched_rows():
    rows = [("8:55 AM", "Open Teams", "Mon to Fri", True, True), ("1:00 PM", "Mute mic", "Every day", True, False),
            ("6:00 PM", "Type sign-off", "Fri", True, False), ("11:30 PM", "Lock PC", "Every day", False, False)]
    out = ""
    for tm, name, days, on, hl in rows:
        sw = (f'<span style="width: 40px; height: 22px; border-radius: 11px; background: {ACC if on else LINE}; position: relative; display: block; flex: none">'
              f'<span style="position: absolute; top: 3px; {"right" if on else "left"}: 3px; width: 16px; height: 16px; border-radius: 8px; background: {BG if on else MUTED}; display: block"></span></span>')
        out += (f'<div style="height: 52px; box-sizing: border-box; display: flex; align-items: center; gap: 12px; padding: 0 12px; border-radius: 8px; background: {SURF}; {"border: 3px solid "+ACC if hl else ""}">'
                f'<div style="width: 92px">{t(tm, 20, INK if on else MUTED)}</div><div style="flex: 1; min-width: 0; display: flex; flex-direction: column">{t(name, 20, INK if on else MUTED)}{t(days, 14, MUTED)}</div>{sw}</div>')
    return (f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{out}'
            f'<div style="padding: 6px 4px 0">{t("Tap to turn one on or off. Add and change them in the PC app.", 14, MUTED)}</div></div>')

sched_list_board = status("Scheduled keys", 4) + sched_rows()

def knob_recent(app, pct, why, dots):
    """Knob 2 on recent apps: the readout says which app and why it's that one."""
    pips = "".join(f'<span style="width: 8px; height: 8px; border-radius: 4px; background: {ACC if d else LINE}; display: block"></span>' for d in dots)
    return home + card(92, 96, 296, 128, f'<div style="height: 100%; padding: 10px 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 6px">'
                       f'<div style="display: flex; justify-content: space-between; align-items: center">{t("Knob 2: " + app, 14, MUTED)}<div style="display: flex; gap: 4px">{pips}</div></div>'
                       f'<div style="display: flex; align-items: baseline; gap: 8px">{t(pct, 40)}{t("volume", 14, MUTED)}</div>{bar(int(pct[:-1]), ACC, 6)}'
                       f'{t(why, 14, MUTED)}</div>', f"border: 3px solid {ACC}")

knob_recent_bg = knob_recent("Spotify", "45%", "Playing in the background (Chrome is silent)", [1, 0, 0])
knob_recent_next = knob_recent("Discord", "60%", "Press again for the next app", [0, 1, 0])
knob_background = knob_recent("Spotify", "45%", "Playing behind Chrome", [1, 0]).replace("Knob 2: ", "Knob 3: ")

ICONS.setdefault("copy", '<rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V5a1 1 0 0 0-1-1H5a1 1 0 0 0-1 1v10a1 1 0 0 0 1 1h3"/>')
ICONS.setdefault("paste", '<rect x="5" y="5" width="14" height="16" rx="2"/><path d="M9 5V3h6v2"/>')
ICONS.setdefault("unlock", '<rect x="4" y="11" width="16" height="10" rx="2"/><path d="M8 11V7a4 4 0 0 1 7.5-2"/><circle cx="12" cy="16" r="1.2"/>')
ICONS.setdefault("faster", '<path d="M4 17a8 8 0 1 1 16 0"/><path d="M12 17l4.5-5"/><path d="M17 4.5h3v3"/><path d="M20 4.5l-3 3"/>')
ICONS.setdefault("slower", '<path d="M4 17a8 8 0 1 1 16 0"/><path d="M12 17L7.5 12"/><path d="M4 4.5h3v3" transform="rotate(180 5.5 6)"/>')
ICONS.setdefault("padlock", '<rect x="4" y="11" width="16" height="10" rx="2"/><path d="M8 11V7a4 4 0 0 1 8 0v4"/>')
ICONS.setdefault("uploaded", '<path d="M8 15a4 4 0 1 1 3.5-6H21v3h-2v3h-3v-3h-4.5A4 4 0 0 1 8 15z"/><circle cx="8" cy="11" r="1.2"/>')

def controls_keys(keys):
    tiles = ""
    for ic, lab, tag in keys:
        badge = (f'<span style="position: absolute; top: 3px; right: 4px; font-size: 9px; line-height: 11px; padding: 0 3px; border-radius: 3px; background: {ACC}; color: {BG}">{tag}</span>' if tag else "")
        tiles += (f'<div style="position: relative; height: 56px; border-radius: 8px; background: {SURF}; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px">'
                  f'{badge}{icon(ic, 22, INK)}{t(lab, 14, MUTED, "letter-spacing: -1px")}</div>')
    return f'<div style="position: absolute; left: 8px; top: 192px; width: 464px; display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 8px 6px">{tiles}</div>'

USER_KEYS = [("copy", "Copy", ""), ("paste", "Paste", ""), ("prev", "Undo", ""), ("shot", "Snip", ""), ("terminal", "Tasks", ""), ("home", "Desktop", ""), ("padlock", "Lock", "new"),
             ("prev", "Prev", ""), ("play", "Play", ""), ("next", "Next", ""), ("slower", "SpeedDown", "new"), ("faster", "SpeedUP", "new"), ("uploaded", "pass", "yours"), ("unlock", "Unlock", "new")]
key_icons_board = (status("Controls", 0) + card(8, 32, 304, 152, f'<div style="height: 100%; padding: 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 8px">{t("Controls", 28)}{t("Home page", 20, MUTED)}{t("Release Knob 4 to hide", 14, MUTED)}</div>')
                   + controls_keys(USER_KEYS))

def icon_sheet():
    items = [("unlock", "Unlock", "an open padlock"), ("padlock", "Padlock", "a closed one (Lock)"), ("faster", "Faster", "speed up: the dial turned up"),
             ("slower", "Slower", "speed down: the dial turned down"), ("uploaded", "Uploaded", "your own, from the PC app")]
    cells = "".join(f'<div style="display: flex; align-items: center; gap: 14px; height: 52px; padding: 0 14px; border-radius: 8px; background: {SURF}">{icon(ic, 32, INK)}'
                    f'<div style="display: flex; flex-direction: column">{t(n, 20)}{t(d, 14, MUTED)}</div></div>' for ic, n, d in items)
    return (f'<div style="position: absolute; inset: 8px; display: flex; flex-direction: column; gap: 6px">{t("New key icons", 20)}{cells}</div>')
icon_sheet_board = icon_sheet()

def qr_box(size):
    import random
    rnd = random.Random(7)
    n = 21
    cells = ""
    for y in range(n):
        for x in range(n):
            finder = any(x0 <= x < x0 + 7 and y0 <= y < y0 + 7 for x0, y0 in ((0, 0), (n - 7, 0), (0, n - 7)))
            on = (finder and (x in (0, 6, n - 7, n - 1) or y in (0, 6, n - 7, n - 1) or (2 <= x % (n - 7 if x >= n - 7 else 1) <= 4))) if finder else rnd.random() < 0.45
            if finder:
                fx, fy = (x if x < 7 else x - (n - 7)), (y if y < 7 else y - (n - 7))
                on = fx in (0, 6) or fy in (0, 6) or (2 <= fx <= 4 and 2 <= fy <= 4)
            if on:
                cells += f'<rect x="{x}" y="{y}" width="1" height="1"/>'
    return f'<svg width="{size}" height="{size}" viewBox="-1 -1 23 23" style="background: #fff; border-radius: 4px; display: block"><g fill="#000">{cells}</g></svg>'

def about_deck():
    rows = [("Firmware", "2026-11-27.1620"), ("PC app", "2026.11.27, connected"), ("Running for", "3 h 12 min")]
    r = "".join(f'<div style="display: flex; justify-content: space-between">{t(a, 14, MUTED)}{t(b, 14)}</div>' for a, b in rows)
    return (status("About", 4)
            + card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 14px 16px; display: flex; gap: 16px">'
                   f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 6px">'
                   f'<div style="display: flex; align-items: center; gap: 10px">{icon("pages", 32, ACC)}{t("Streamdeck", 28)}</div>'
                   f'{t("14 keys, 4 knobs and a touch screen", 14, MUTED)}'
                   f'<div style="height: 1px; background: {LINE}; margin: 4px 0"></div>{r}'
                   f'<div style="height: 1px; background: {LINE}; margin: 4px 0"></div>'
                   f'{t("Made by", 14, MUTED)}{t("S.M Abrar Zawad Yoboraj", 20)}{t("ICE, Bangladesh University of Professionals", 14, MUTED)}'
                   f'<div style="flex: 1"></div>{t("Hold Knob 4 to go back", 14, MUTED)}</div>'
                   f'<div style="width: 132px; display: flex; flex-direction: column; align-items: center; gap: 6px; padding-top: 18px">{qr_box(120)}{t("smazy0210.tech", 14)}{t("Scan to open", 14, MUTED)}</div></div>'))

about_deck_board = about_deck()

NOTES = [("D", "#5865F2", "Discord", "Rafi in #general", "are we still on for tonight?", "2 min", True),
         ("dl", OK, "Download finished", "ubuntu-24.04.iso", "6.1 GB, in Downloads", "14 min", True),
         ("cal", WARN, "Calendar, in 10 min", "Team stand-up", "3:00 - 3:15 PM", "1 h", False),
         ("W", "#25D366", "WhatsApp", "Mum", "Call me when you're free", "2 h", False),
         ("ok", OK, "Scheduled key, 8:55 AM", "Open Teams", "Pressed Ctrl + Alt + T on the PC", "6 h", False)]

def note_badge(k, tone, size=36):
    if len(k) == 1:
        inner = t(k, 20, BG)
        bg = tone
    else:
        inner = icon({"dl": "download", "cal": "calendar", "ok": "check"}[k], 20, tone, 2)
        bg = BG
    return (f'<div style="width: {size}px; height: {size}px; border-radius: 10px; flex: none; display: flex; align-items: center; justify-content: center; background: {bg}; '
            f'{"border: 1px solid " + LINE if len(k) > 1 else ""}">{inner}</div>')

def hub_list(hl=None):
    rows = ""
    for i, (k, tone, app, title, body, when, unread) in enumerate(NOTES[:5]):
        rows += (f'<div style="height: 50px; box-sizing: border-box; display: flex; align-items: center; gap: 10px; padding: 0 12px 0 8px; border-radius: 8px; background: {SURF}; '
                 f'{"border: 3px solid " + ACC if hl == i else ""}">{note_badge(k, tone)}'
                 f'<div style="flex: 1; min-width: 0; display: flex; flex-direction: column">'
                 f'<div style="display: flex; justify-content: space-between">{t(app, 14, tone if unread else MUTED)}{t(when, 14, MUTED)}</div>'
                 f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{title}</span></div>'
                 f'<span style="width: 8px; height: 8px; border-radius: 4px; flex: none; background: {ACC if unread else "transparent"}; display: block"></span></div>')
    return (status("Notifications", 4)
            + f'<div style="position: absolute; left: 8px; top: 36px; width: 464px; display: flex; flex-direction: column; gap: 4px">{rows}</div>'
            + f'<div style="position: absolute; left: 8px; top: 296px; width: 464px; display: flex; justify-content: space-between">{t("2 new · 18 kept · tap one to read it", 14, MUTED)}{t("Clear all", 14, ACC)}</div>')

hub_list_board = hub_list(0)

def hub_detail():
    k, tone, app, title, body, when, _ = NOTES[0]
    return (status("Notifications", 4)
            + card(8, 36, 464, 276, f'<div style="height: 100%; box-sizing: border-box; padding: 16px; display: flex; flex-direction: column; gap: 10px">'
                   f'<div style="display: flex; align-items: center; gap: 12px">{note_badge(k, tone, 44)}<div style="display: flex; flex-direction: column">{t(app, 14, tone)}{t("Today, 2:30 PM", 14, MUTED)}</div></div>'
                   f'{t(title, 28)}<span style="font-size: 20px; line-height: 26px; color: {INK}; white-space: normal">{body}</span>'
                   f'<div style="flex: 1"></div><div style="display: flex; justify-content: space-between">{t("Turn Knob 4 for the next one", 14, MUTED)}{t("Hold Knob 4: back to the list", 14, MUTED)}</div></div>',
                   f"border: 2px solid {tone}"))

hub_detail_board = hub_detail()

def bell_pill(n):
    return (f'<div style="display: flex; align-items: center; gap: 4px; height: 22px; padding: 0 8px 0 6px; border-radius: 11px; background: {ACC}">'
            f'{icon("bell", 14, BG, 2)}{t(str(n), 14, BG)}</div>')

home_unread = (status("Home", 0, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + bell_pill(2), 1)
               + bigclock() + bigstat(8, "CPU", "38%", OK, 38, "62°C") + bigstat(165, "GPU", "72%", WARN, 72, "81°C") + bigstat(323, "RAM", "58%", OK, 58, "18.6 GB"))

# ---- Home: Notifications and Calendar instead of the usage cards (those stay on Monitor) ----
def home_notes_card(notes, unread):
    head = (f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 6px">{icon("bell", 18, ACC if unread else MUTED)}{t("Notifications", 14, MUTED)}</div>'
            + (f'<span style="font-size: 14px; line-height: 17px; padding: 0 7px; border-radius: 9px; background: {ACC}; color: {BG}">{unread} new</span>' if unread else "") + '</div>')
    if not notes:
        body = f'<div style="flex: 1; display: flex; flex-direction: column; justify-content: center; gap: 2px">{t("Nothing new", 20)}{t("Notifications from the PC show here", 14, MUTED, "white-space: normal")}</div>'
    else:
        body = ""
        for k, tone, app, title, when, new in notes:
            body += (f'<div style="display: flex; align-items: center; gap: 8px; height: 40px">{note_badge(k, tone, 30)}<div style="flex: 1; min-width: 0; display: flex; flex-direction: column">'
                     f'<div style="display: flex; justify-content: space-between">{t(app, 14, tone if new else MUTED)}{t(when, 14, MUTED)}</div>'
                     f'<span style="font-size: 14px; line-height: 17px; color: {INK}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{title}</span></div></div>')
    return card(8, 184, 228, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 8px 10px; display: flex; flex-direction: column; gap: 2px">{head}{body}</div>')

def home_cal_card(title=None, when="", left="", then="", soon=False, linked=True):
    c = WARN if soon else ACC
    head = (f'<div style="display: flex; justify-content: space-between; align-items: center"><div style="display: flex; align-items: center; gap: 6px">{icon("calendar", 18, c if title else MUTED)}{t("Calendar", 14, MUTED)}</div>'
            f'{t(left, 14, c) if left else ""}</div>')
    if not linked:
        body = f'<div style="flex: 1; display: flex; flex-direction: column; justify-content: center; gap: 2px">{t("No calendar", 20)}{t("Link one from your phone: Settings, Calendar", 14, MUTED, "white-space: normal")}</div>'
    elif not title:
        body = f'<div style="flex: 1; display: flex; flex-direction: column; justify-content: center; gap: 2px">{t("Nothing more today", 20)}{t("Tomorrow: Standup, 10:00 AM", 14, MUTED, "white-space: normal")}</div>'
    else:
        body = (f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; margin-top: 4px">{title}</span>{t(when, 14, MUTED)}'
                f'<div style="flex: 1"></div>{t(then, 14, MUTED)}{bar(85 if soon else 40, c, 4)}')
    return card(244, 184, 228, 128, f'<div style="height: 100%; box-sizing: border-box; padding: 8px 10px; display: flex; flex-direction: column; gap: 2px">{head}{body}</div>',
                f"border: 2px solid {c}" if soon else "")

HOME_NOTES = [("D", "#5865F2", "Discord", "Rafi: are we still on for tonight?", "2 min", True),
              ("dl", OK, "Download finished", "ubuntu-24.04.iso", "14 min", True)]
home2 = status("Home", 0, clock=False) + bigclock() + home_notes_card(HOME_NOTES, 2) + home_cal_card("Design review", "3:00 - 3:30 PM", "in 28 min", "Then: Standup, 4:00 PM")
home2_soon = (status("Home", 0, clock=False) + bigclock() + home_notes_card(HOME_NOTES[1:], 0)
              + home_cal_card("Design review", "3:00 - 3:30 PM", "in 4 min", "Then: Standup, 4:00 PM", soon=True))
home2_empty = status("Home", 0, clock=False) + bigclock() + home_notes_card([], 0) + home_cal_card(linked=False)

# ---- Monitor, redesigned: a round gauge per part with its details under it; Network and the frame rate below ----
def mon_line(a, b, c=None):
    return f'<div style="display: flex; justify-content: space-between; align-items: baseline">{t(a, 14, MUTED)}{t(b, 14, c or INK)}</div>'

def mon_block(x, label, name, pct, c, temp, tc, lines, hl=False, off=False):
    """One part: label and temperature, the gauge with the load in it, the name in the gauge's gap, the details."""
    if off:
        name, val, c, temp, pct = "Not connected", "--", MUTED, "", 0
        lines = [(a, "--") for a, _ in lines]
    else:
        val = f"{pct}%"
    body = "".join(mon_line(a, b) for a, b in lines)
    return card(x, 8, 149, 200,
                f'<div style="height: 100%; box-sizing: border-box; padding: 6px 10px 8px; display: flex; flex-direction: column; align-items: stretch">'
                f'<div style="display: flex; justify-content: space-between">{t(label, 14, MUTED)}{t(temp, 14, tc)}</div>'
                f'<div style="display: flex; justify-content: center; margin-top: -2px">{arc(pct, 96, 8, c, t(val, 28, c))}</div>'
                f'<div style="text-align: center; margin-top: -14px; overflow: hidden; text-overflow: ellipsis">{t(name, 14, MUTED if off else INK)}</div>'
                f'<div style="flex: 1"></div>'
                f'<div style="display: flex; flex-direction: column; gap: 2px">{body}</div></div>',
                f"border: 3px solid {ACC}" if hl else "")

def mon_net(hl=False, off=False):
    down, up = ("--", "--") if off else ("42 MB/s", "3.1 MB/s")
    return card(8, 216, 228, 96,
                f'<div style="height: 100%; box-sizing: border-box; padding: 8px 12px; display: flex; flex-direction: column; justify-content: space-between">'
                f'{t("Network", 14, MUTED)}'
                f'<div style="display: flex; justify-content: space-between; align-items: baseline">{t("Down", 14, MUTED)}{t(down, 20, MUTED if off else ACC)}</div>'
                f'<div style="display: flex; justify-content: space-between; align-items: baseline">{t("Up", 14, MUTED)}{t(up, 20, MUTED if off else INK)}</div></div>',
                f"border: 3px solid {ACC}" if hl else "")

def mon_fps(state="game", hl=False):
    """Always there. A game: its name and frame rate. None: "No game running" and the screen's refresh rate."""
    if state == "game":
        top, fps, fc, right = "Cyberpunk 2077", "142", OK, "of 144 Hz"
        low = f'<div style="display: flex; justify-content: space-between">{t("1% low 98", 14, WARN)}{t("7.0 ms", 14, MUTED)}</div>'
        tc = MUTED
    elif state == "idle":
        top, fps, fc, right = "No game running", "--", MUTED, "144 Hz screen"
        low = t("Shows when a game is in front", 14, MUTED)
        tc = MUTED
    else:
        top, fps, fc, right = "Frame rate", "--", MUTED, ""
        low = t("", 14)
        tc = MUTED
    return card(244, 216, 228, 96,
                f'<div style="height: 100%; box-sizing: border-box; padding: 8px 12px; display: flex; flex-direction: column; justify-content: space-between">'
                f'<div style="display: flex; align-items: center; gap: 6px; min-width: 0">{icon("game", 16, MUTED, 2)}'
                f'<span style="font-size: 14px; line-height: 17px; color: {tc}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{top}</span></div>'
                f'<div style="display: flex; align-items: baseline; gap: 6px">{t(fps, 28, fc)}{t("fps", 14, MUTED)}<div style="flex: 1"></div>{t(right, 14, MUTED)}</div>'
                f'{low}</div>',
                f"border: 3px solid {ACC}" if hl else "")

def monitor2(hl=None, game=False, off=False, hot=False):
    gp, gc, gt = (97, HIGH, "86°C") if hot else (72, WARN, "81°C")
    return (mon_block(8, "CPU", "Ryzen 7 7700", 38, OK, "62°C", OK, [("Clock", "4.8 GHz"), ("Power", "65 W")], hl == "cpu", off)
            + mon_block(165, "GPU", "RTX 3060", gp, gc, gt, HIGH, [("Clock", "1.89 GHz"), ("Power", "171 W" if hot else "168 W"), ("VRAM", "9.8 / 12 GB" if hot else "1.9 / 12 GB")], hl == "gpu", off)
            + mon_block(323, "RAM", "DDR5, 32 GB", 58, OK, "", MUTED, [("Speed", "6000 MT/s"), ("In use", "18.6 GB"), ("Free", "13.4 GB")], hl == "ram", off)
            + mon_net(hl == "net", off) + mon_fps("off" if off else ("game" if game else "idle"), hl == "fps"))

files_mon2 = {
 "Monitor2.dc.html": ("Monitor, new: gauges with details; Network and frame rate always below", monitor2()),
 "Monitor2Game.dc.html": ("Monitor, new: a game running", monitor2(game=True, hot=True)),
 "Monitor2Highlight.dc.html": ("Monitor, new: Knob 4 highlighter on RAM (press: the RAM detail)", monitor2(hl="ram")),
 "Monitor2Offline.dc.html": ("Monitor, new: PC not connected", monitor2(off=True)),
 "MonitorOld.dc.html": ("Monitor today, for comparison", monitor_board()),
}

# ---- Sounds, redesigned: the sound tiles right on the page (tap one), a song strip on top while music plays ----
SND2 = [("Airhorn", "0:03"), ("Laugh", "0:02"), ("Drums", "0:02"), ("Bell", "0:01"), ("Win", "0:04"), ("Fail", "0:03"),
        ("Intro", "0:08"), ("Crowd", "0:05"), ("Boo", "0:02"), ("Ding", "0:01"), ("Rimshot", "0:01"), ("", "")]

def snd_tile(i, x, y, w, h, playing=None, hl=False, off=False, big=True):
    name, ln = SND2[i]
    if not name:   # no file in that slot
        return (f'<div style="position: absolute; left: {x}px; top: {y}px; width: {w}px; height: {h}px; box-sizing: border-box; border-radius: 8px; border: 1px dashed {LINE}; '
                f'display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px">{t(str(i + 1), 14, MUTED)}{t("No sound", 14, MUTED)}</div>')
    on = playing is not None
    bg = ACC if on else SURF
    ink = BG if on else (MUTED if off else INK)
    sub = BG if on else MUTED
    nm = 20 if big else 14
    prog = (f'<div style="position: absolute; left: 0; bottom: 0; height: 5px; width: {playing}%; background: {BG}; opacity: .55; border-radius: 0 3px 0 8px"></div>' if on else "")
    right = t("■ Stop", 14, BG) if on else t(ln, 14, sub)
    return (f'<div style="position: absolute; left: {x}px; top: {y}px; width: {w}px; height: {h}px; box-sizing: border-box; border-radius: 8px; background: {bg}; overflow: hidden; '
            f'{"border: 3px solid " + ACC + "; box-shadow: inset 0 0 0 2px " + BG + ";" if hl else ""} padding: {6 if big else 5}px {10 if big else 7}px; display: flex; flex-direction: column; justify-content: space-between">'
            f'<div style="display: flex; justify-content: space-between; align-items: center">{t(str(i + 1), 14, sub)}{icon("wave", 16, sub, 2) if big else ""}</div>'
            f'<span style="font-size: {nm}px; line-height: {round(nm * 1.2)}px; color: {ink}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">{name}</span>'
            f'<div style="display: flex; justify-content: {"space-between" if big else "flex-start"}">{right}</div>{prog}</div>')

def snd_grid4(playing_i=None, pct=40, hl=None, off=False):
    """No music: 4 x 3 big tiles."""
    w, h, gx, gy = 110, 86, 8, 9
    return "".join(snd_tile(i, 8 + (i % 4) * (w + gx), 36 + (i // 4) * (h + gy), w, h, pct if i == playing_i else None, hl == i, off) for i in range(12))

def snd_grid6(playing_i=None, pct=40, hl=None):
    """Music playing: 6 x 2 smaller tiles under the song strip."""
    w, h, gx, gy = 72, 90, 6, 8
    return "".join(snd_tile(i, 8 + (i % 6) * (w + gx), 124 + (i // 6) * (h + gy), w, h, pct if i == playing_i else None, hl == i, big=False) for i in range(12))

def song_strip(playing=True):
    def b(ic, primary=False):
        return (f'<div style="width: 46px; height: 40px; border-radius: 20px; background: {ACC if primary else BG}; border: 1px solid {ACC if primary else LINE}; '
                f'display: flex; align-items: center; justify-content: center; flex: none">{icon(ic, 18, BG if primary else INK, 2)}</div>')
    return card(8, 36, 464, 80,
                f'<div style="height: 100%; box-sizing: border-box; padding: 6px 10px 12px; display: flex; align-items: center; gap: 12px; position: relative">'
                f'{cover(58, "")}<div style="flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 1px">'
                f'<div style="display: flex; align-items: center; gap: 6px">{icon("music", 14, ACC, 2)}{t(("Spotify" if playing else "Paused, Spotify"), 14, MUTED)}</div>'
                f'<span style="font-size: 20px; line-height: 24px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">[Song title]</span>'
                f'<span style="font-size: 14px; line-height: 17px; color: {MUTED}; white-space: nowrap; overflow: hidden; text-overflow: ellipsis">[Artist] · 1:42 / 3:58</span></div>'
                f'<div style="display: flex; gap: 6px">{b("prev")}{b("pause" if playing else "play", True)}{b("next")}</div>'
                f'<div style="position: absolute; left: 80px; right: 10px; bottom: 5px">{bar(43, ACC, 3)}</div></div>')

def snd_status(right):
    return status("Sounds", 2, clock=False).replace('<div style="flex: 1"></div>', '<div style="flex: 1"></div>' + right, 1)

def vol_pill(v=70):
    return (f'<div style="display: flex; align-items: center; gap: 4px; height: 22px; padding: 0 8px 0 6px; border-radius: 11px; background: {SURF}">'
            f'{icon("volume", 14, INK, 2)}{t(f"{v}%", 14)}</div>')

sounds2 = snd_status(vol_pill()) + snd_grid4()
sounds2_play = snd_status(vol_pill()) + snd_grid4(playing_i=2, pct=55)
sounds2_music = snd_status(vol_pill()) + song_strip() + snd_grid6(playing_i=0, pct=30)
sounds2_hl = snd_status(vol_pill()) + song_strip() + snd_grid6(hl=4)
sounds2_hl_nomusic = snd_status(vol_pill()) + snd_grid4(hl=5)
sounds2_off = (snd_status(vol_pill()) + snd_grid4(off=True)
               + card(64, 132, 352, 88, f'<div style="height: 100%; box-sizing: border-box; padding: 12px 16px; display: flex; align-items: center; gap: 14px">{icon("pcoff", 36, HIGH)}'
                      f'<div style="display: flex; flex-direction: column; gap: 2px">{t("Sounds play on the PC", 20)}{t("Open the Streamdeck app to use them", 14, MUTED)}</div></div>',
                      f"border: 2px solid {LINE}"))

files_snd2 = {
 "Sounds2.dc.html": ("Sounds, new: the 12 sounds right on the page (tap one to play)", sounds2),
 "Sounds2Playing.dc.html": ("Sounds, new: Drums playing (the tile fills; tap it again to stop)", sounds2_play),
 "Sounds2HighlightNoMusic.dc.html": ("Sounds, new: Knob 4 turns through the tiles, press plays", sounds2_hl_nomusic),
 "Sounds2Music.dc.html": ("Sounds, new: music playing: the song strip on top, smaller tiles", sounds2_music),
 "Sounds2Highlight.dc.html": ("Sounds, new: Knob 4 highlighter with music", sounds2_hl),
 "Sounds2NoPc.dc.html": ("Sounds, new: PC app not connected", sounds2_off),
 "SoundsOld.dc.html": ("Sounds today", sound),
 "SoundsMusicOld.dc.html": ("Sounds today, with music", sounds_controls),
}

# ---- Sound pictures: a picture from the PC app fills the tile; name and length on a dark fade ----
PICS = {0: ("#F2B544", "#E5575B", "horn"), 1: ("#8E6CF0", "#2E9BE8", "smile"), 2: ("#3A3550", "#7D5BA6", "drum"),
        4: ("#3CCB7F", "#1E7A5C", "star"), 5: ("#5B6170", "#2A313B", "flag"), 6: ("#2E9BE8", "#173A5C", "music"),
        8: ("#E5575B", "#6A2230", "smile"), 10: ("#C98A3A", "#5A3A1A", "drum")}

def pic_bg(i, w, h):
    a, b, ic = PICS[i]
    glyph = icon(ic if ic in ICONS else "wave", int(min(w, h) * .62), "rgba(255,255,255,.55)", 1.5)
    return (f'<div role="img" aria-label="[Picture]" style="position: absolute; inset: 0; background: linear-gradient(135deg, {a}, {b}); display: flex; align-items: center; justify-content: center; padding-bottom: {h // 5}px">'
            f'{glyph}</div><div style="position: absolute; left: 0; right: 0; bottom: 0; height: 60%; background: linear-gradient(transparent, rgba(0,0,0,.78))"></div>')

def pic_tile(i, x, y, w, h, playing=None, hl=False, big=True, off=False):
    if i not in PICS:
        return snd_tile(i, x, y, w, h, playing, hl, off, big)
    name, ln = SND2[i]
    on = playing is not None
    nm = 20 if big else 14
    border = ""
    num = f'<span style="position: absolute; left: 6px; top: 5px; min-width: 18px; height: 18px; padding: 0 4px; box-sizing: border-box; border-radius: 9px; background: rgba(0,0,0,.55); font-size: 12px; line-height: 18px; color: #fff; text-align: center">{i + 1}</span>'
    stop = (f'<span style="position: absolute; right: 6px; top: 5px; height: 18px; padding: 0 6px; border-radius: 9px; background: {ACC}; font-size: 12px; line-height: 18px; color: {BG}">{"■ Stop" if big else "■"}</span>' if on else "")
    prog = f'<div style="position: absolute; left: 0; bottom: 0; height: 5px; width: {playing}%; background: {ACC}"></div>' if on else ""
    dim = '<div style="position: absolute; inset: 0; background: rgba(14,17,22,.6)"></div>' if off else ""
    ring = (f'<div style="position: absolute; inset: 0; border-radius: 8px; border: 3px solid {ACC}"></div>' if (on or hl) else "")
    return (f'<div style="position: absolute; left: {x}px; top: {y}px; width: {w}px; height: {h}px; border-radius: 8px; overflow: hidden; {border}">'
            f'{pic_bg(i, w, h)}{num}{stop}'
            f'<div style="position: absolute; left: {8 if big else 6}px; right: {8 if big else 6}px; bottom: {8 if big else 6}px; display: flex; flex-direction: column">'
            f'<span style="font-size: {nm}px; line-height: {round(nm * 1.2)}px; color: #fff; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; text-shadow: 0 1px 2px #000">{name}</span>'
            f'{t(ln, 12 if not big else 14, "rgba(255,255,255,.75)")}</div>{prog}{dim}{ring}</div>')

def pic_grid4(playing_i=None, pct=40, hl=None, off=False):
    w, h, gx, gy = 110, 86, 8, 9
    return "".join(pic_tile(i, 8 + (i % 4) * (w + gx), 36 + (i // 4) * (h + gy), w, h, pct if i == playing_i else None, hl == i, True, off) for i in range(12))

def pic_grid6(playing_i=None, pct=40, hl=None):
    w, h, gx, gy = 72, 90, 6, 8
    return "".join(pic_tile(i, 8 + (i % 6) * (w + gx), 124 + (i // 6) * (h + gy), w, h, pct if i == playing_i else None, hl == i, False) for i in range(12))

sounds_pics = snd_status(vol_pill()) + pic_grid4()
sounds_pics_play = snd_status(vol_pill()) + pic_grid4(playing_i=2, pct=55)
sounds_pics_music = snd_status(vol_pill()) + song_strip() + pic_grid6(playing_i=0, pct=30)
sounds_pics_hl = snd_status(vol_pill()) + pic_grid4(hl=4)

files_snd2.update({
 "SoundPics.dc.html": ("Sound pictures: a picture fills the tile (sounds without one stay plain)", sounds_pics),
 "SoundPicsPlaying.dc.html": ("Sound pictures: Drums playing (blue outline, bar, Stop)", sounds_pics_play),
 "SoundPicsHighlight.dc.html": ("Sound pictures: Knob 4 highlighter", sounds_pics_hl),
 "SoundPicsMusic.dc.html": ("Sound pictures: with music (the same picture, cropped to the small tile)", sounds_pics_music),
})

files_more = {
 "MusicControls.dc.html": ("Sounds: Previous, Play/Pause, Next (tap, or Knob 4)", sounds_controls),
 "LockMusicControls.dc.html": ("Lock screen: the song line gets the same three buttons", lock_music_ctrl),
 "HomeSong.dc.html": ("Home: the song in the status bar (tap: Sounds)", home_song),
 "MicOff.dc.html": ("Mic mute light: Home", home_mic),
 "MicOffLock.dc.html": ("Mic mute light: lock screen", lock_mic),
 "NotifyDiscord.dc.html": ("Notification: an app (Discord)", notify_discord),
 "NotifyDownload.dc.html": ("Notification: download finished", notify_download),
 "NotifyCalendar.dc.html": ("Notification: calendar reminder (the deck's own calendar)", notify_calendar),
 "AppSwitch.dc.html": ("App switch: which app is now in front (1.5 s)", app_switch_board),
 "SchedSoon.dc.html": ("Scheduled key: 5 s countdown, Cancel stops it", sched_soon_board),
 "SchedDone.dc.html": ("Scheduled key: pressed on the PC", sched_done_board),
 "SchedMissed.dc.html": ("Scheduled key: missed (not connected to the PC)", sched_missed_board),
 "SchedList.dc.html": ("Settings, Scheduled keys: the list (tap: on or off)", sched_list_board),
 "KnobRecent.dc.html": ("Knob on recent apps: the app in front is silent, so Spotify", knob_recent_bg),
 "KnobRecentNext.dc.html": ("Knob press: the next recent app (dots: which of 3)", knob_recent_next),
 "KnobBackground.dc.html": ("Knob 3 on the background app: whatever plays behind the app in front", knob_background),
 "KeyIcons.dc.html": ("Your keys with the new icons (Unlock, SpeedDown, SpeedUP, Lock) and an uploaded one (pass)", key_icons_board),
 "KeyIconSheet.dc.html": ("The new icons, at full size", icon_sheet_board),
 "AboutDeck.dc.html": ("Settings, About: the deck, the PC app, who made it (QR: the website)", about_deck_board),
 "NotifyHub.dc.html": ("Notifications: the latest ones, kept on the deck (tap: read it)", hub_list_board),
 "NotifyHubOpen.dc.html": ("Notifications: one opened (Knob 4 turns to the next)", hub_detail_board),
 "HomeUnread.dc.html": ("Home: a bell with the unread count (tap: the list)", home_unread),
 "HomeNotesCal.dc.html": ("Home: Notifications (tap: the list) and Calendar, in place of the usage cards", home2),
 "HomeNotesCalSoon.dc.html": ("Home: an event starting soon", home2_soon),
 "HomeNotesCalEmpty.dc.html": ("Home: nothing new, no calendar linked", home2_empty),
}
files = {
 "Main.dc.html": ("Device layout", 1046, 693, device),
 "Style.dc.html": ("Style and layout", 1240, 480, style),
 "Lock.dc.html": ("Lock screen", 480, 320, lock),
 "Controls.dc.html": ("Hold Knob 4: Home controls", 480, 320, controls),
 "ControlsSounds.dc.html": ("Hold Knob 4: Sounds controls", 480, 320, controls_snd),
 "SettingsHighlight.dc.html": ("Settings: highlighter on", 480, 320, settings_hl),
 "ThemePicker.dc.html": ("Settings: choose theme", 480, 320, themepick),
 "MonitorHighlight.dc.html": ("Monitor: highlighter on", 480, 320, monitor_hl),
 "MonitorFocus.dc.html": ("Monitor: GPU focused", 480, 320, monitor_focus),
 "SoundsHighlight.dc.html": ("Sounds: highlighter on", 480, 320, sound_pick),
 "SoundsFocus.dc.html": ("Sounds: item focused", 480, 320, sound_focus),
 "WeatherIcons.dc.html": ("Weather icons", 480, 320, weather_icons),
 "HomeNoWifi.dc.html": ("Home: no Wi-Fi", 480, 320, home_offline),
 "LockNoWifi.dc.html": ("Lock screen: no Wi-Fi", 480, 320, lock_offline),
 "SettingsRegion.dc.html": ("Settings: Region row", 480, 320, settings_region),
 "CountryPick.dc.html": ("Region: choose country", 480, 320, country_pick),
 "CityPick.dc.html": ("Region: choose city", 480, 320, city_pick),
 "UnitPick.dc.html": ("Temperature unit", 480, 320, unit_pick),
 "WifiSetup.dc.html": ("Wi-Fi setup on the deck", 480, 320, wifi_setup),
 "PhoneSetup.dc.html": ("Wi-Fi setup page on a phone", 390, 844, phone),
 "Timer.dc.html": ("Timer: ready", 480, 320, timer_idle),
 "TimerRunning.dc.html": ("Timer: focus running, highlighter on Pause", 480, 320, timer_run_hl),
 "TimerSettings.dc.html": ("Timer: highlighter on Focus length", 480, 320, timer_set),
 "TimerBreak.dc.html": ("Timer: short break", 480, 320, timer_break),
 "TimerDone.dc.html": ("Timer: focus finished", 480, 320, done_overlay),
 "HomeTimer.dc.html": ("Home: timer running", 480, 320, home_timer),
 "LockTimer.dc.html": ("Lock screen: timer running", 480, 320, lock_timer),
 "RobotHappy.dc.html": ("Lock screen: robot face", 480, 320, robot_happy),
 "RobotSleepy.dc.html": ("Lock screen: robot at night", 480, 320, robot_sleepy),
 "RobotFaces.dc.html": ("Robot expressions", 480, 320, robot_sheet),
 "RobotPick.dc.html": ("Settings: robot face", 480, 320, robot_pick),
 "SleepDoze.dc.html": ("Night: dozing off", 480, 320, sleep_doze),
 "SleepAsleep.dc.html": ("Night: asleep (dimmed)", 480, 320, sleep_asleep),
 "SleepStir.dc.html": ("Night: stirs when a key is pressed", 480, 320, sleep_stir),
 "SleepWake.dc.html": ("Night: waking up (Knob 4)", 480, 320, sleep_wake),
 "SettingsSleep.dc.html": ("Settings: night sleep row", 480, 320, settings_sleep),
 "SleepPick.dc.html": ("Settings: night hours", 480, 320, sleep_pick),
 "ForecastOpen.dc.html": ("Home: Knob 4 pressed twice", 480, 320, fc_open),
 "ForecastHours.dc.html": ("Forecast: next hours", 480, 320, fc_hours),
 "ForecastDays.dc.html": ("Forecast: next days (Knob 4 turned)", 480, 320, fc_days),
 "ForecastOffline.dc.html": ("Forecast: no Wi-Fi, last saved", 480, 320, fc_offline),
 "ReactBattery.dc.html": ("Reaction: worried at low battery", 480, 320, react_battery),
 "ReactBluetooth.dc.html": ("Reaction: surprised, Bluetooth connected", 480, 320, react_bt),
 "ReactKnob.dc.html": ("Reaction: glancing at the knob", 480, 320, react_knob),
 "ReactTimer.dc.html": ("Reaction: happy, session done", 480, 320, react_timer),
 "TimerTitle.dc.html": ("Timer: highlighter on the title", 480, 320, timer_title_hl),
 "TimerMenu.dc.html": ("Timer menu (press the title)", 480, 320, timer_menu),
 "TimerStopwatch.dc.html": ("Stopwatch, highlighter on Lap", 480, 320, timer_sw),
 "TimerCountdown.dc.html": ("Countdown", 480, 320, timer_cd),
 "CountdownPick.dc.html": ("Countdown length", 480, 320, cd_pick),
 "TimerWorld.dc.html": ("World clocks", 480, 320, timer_world),
 "WorldPick.dc.html": ("Settings: world clocks", 480, 320, world_pick),
 "HomeCalendar.dc.html": ("Home: next event", 480, 320, home_cal),
 "HomeCalendarSoon.dc.html": ("Home: event starting soon", 480, 320, home_cal_soon),
 "HomeCalendarNone.dc.html": ("Home: no more events today", 480, 320, home_cal_none),
 "HomeCalendarUnlinked.dc.html": ("Home: no calendar linked, usage cards stay", 480, 320, home_cal_unlinked),
 "SettingsCalendar.dc.html": ("Settings: calendar and world clocks", 480, 320, settings_cal),
 "PhoneCalendar.dc.html": ("Phone page: calendar link", 390, 844, phone_cal),
 "LockTwo.dc.html": ("Lock screen: two clocks, side by side", 480, 320, lock_two),
 "LockTwoStacked.dc.html": ("Lock screen: two clocks, big and small", 480, 320, lock_two_stacked),
 "LockTwoNextDay.dc.html": ("Lock screen: second city is on the next day", 480, 320, lock_two_nextday),
 "LockTwoTimer.dc.html": ("Lock screen: two clocks, timer running", 480, 320, lock_two_timer),
 "SettingsLockClocks.dc.html": ("Settings: Lock screen clocks row", 480, 320, settings_lockclocks),
 "LockClocksPick.dc.html": ("Lock screen clocks", 480, 320, lockclocks_pick),
 "LockClocksLayout.dc.html": ("Lock screen clocks: layout", 480, 320, lockclocks_layout),
 "WorldTop.dc.html": ("World clocks: 6 clocks, top of the list", 480, 320, world_top),
 "WorldScrolled.dc.html": ("World clocks: scrolled with Knob 4", 480, 320, world_scrolled),
 "WorldSettings.dc.html": ("Settings: World clocks", 480, 320, world_settings),
 "WorldCountPick.dc.html": ("World clocks: how many", 480, 320, world_count_pick),
 "SoundsMusic.dc.html": ("Sounds: music playing on the PC", 480, 320, sounds_music),
 "LockMusic.dc.html": ("Lock screen: music playing", 480, 320, lock_music),
 "HomeMusicPill.dc.html": ("Home: song in the status bar (optional)", 480, 320, home_music_pill),
 "HomeProfile.dc.html": ("Home: keys for the app in front", 480, 320, home_profile),
 "ProfileToast.dc.html": ("Keys switched to another app", 480, 320, profile_toast),
 "MonitorNoTemp.dc.html": ("Monitor: real stats, CPU temperature not allowed yet", 480, 320, monitor_notemp),
 "ReactKnobApp.dc.html": ("Knob 2 set to Discord's volume (from the PC app)", 480, 320, react_knob_app),
 "Home.dc.html": ("Home", 480, 320, home),
 "Monitor.dc.html": ("Monitor", 480, 320, monitor),
 "Sounds.dc.html": ("Sounds", 480, 320, sound),
 "Settings.dc.html": ("Settings", 480, 320, settings),
 "KnobTurn.dc.html": ("Knob being turned", 480, 320, hud),
 "PageSwitch.dc.html": ("Switching page", 480, 320, pswitch),
 "PcOffline.dc.html": ("PC not connected", 480, 320, offline),
 "LowBattery.dc.html": ("Low battery", 480, 320, lowb),
}
for fn, (ti, body) in files_touch.items():
    files[fn] = (ti, 480, 320, body)
for fn, (ti, body) in files_games.items():
    files[fn] = (ti, 480, 320, body)
for fn, (ti, body) in files_remote.items():
    files[fn] = (ti, 480, 320, body)
for fn, (ti, body) in files_more.items():
    files[fn] = (ti, 480, 320, body)
for fn, (ti, body) in files_mon2.items():
    files[fn] = (ti, 480, 320, body)
for fn, (ti, body) in files_snd2.items():
    files[fn] = (ti, 480, 320, body)
os.makedirs(OUT, exist_ok=True)
for fn, (ti, w, h, body) in files.items():
    with open(os.path.join(OUT, fn), "w", encoding="utf-8", newline="\n") as fh:
        black = fn in ("Lock.dc.html", "LockTimer.dc.html", "RobotHappy.dc.html", "RobotSleepy.dc.html", "RobotFaces.dc.html", "SleepDoze.dc.html", "SleepAsleep.dc.html", "SleepStir.dc.html", "SleepWake.dc.html",
                      "LockTwo.dc.html", "LockTwoStacked.dc.html", "LockTwoNextDay.dc.html", "LockTwoTimer.dc.html", "LockMusic.dc.html",
                      "LockMusicControls.dc.html", "MicOffLock.dc.html")
        fh.write(page(ti, w, h, body, bg=("#000000" if black else BG), fonts=(THEME_FONTS if fn == "ThemePicker.dc.html" else FONTS_DEFAULT)))
for fn, (ti, body, b0, f0, fonts0, ink0) in theme_files.items():
    with open(os.path.join(OUT, fn), "w", encoding="utf-8", newline="\n") as fh:
        fh.write(page(ti, 480, 320, body, bg=b0, font=f0, fonts=fonts0, ink=ink0))
boards = {
 "Main.dc.html": dict(x=0, y=0, w=1046, h=693, title="Device layout (true scale)"),
 "Style.dc.html": dict(x=1126, y=0, w=1240, h=480, title="Style and layout"),
}
for i, fn in enumerate(["Lock", "Home", "Monitor", "Sounds", "Settings"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=1040, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, fn in enumerate(["Controls", "ControlsSounds", "KnobTurn", "PageSwitch", "PcOffline", "LowBattery"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=1740, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, fn in enumerate(["SettingsHighlight", "ThemePicker", "MonitorHighlight", "MonitorFocus", "SoundsHighlight", "SoundsFocus"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=2440, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, key in enumerate(THEMES):
    for j, kind in enumerate(("Home", "Monitor")):
        fn = f"Theme{key}{kind}.dc.html"
        boards[fn] = dict(x=i * 560, y=3140 + j * 440, w=480, h=320, title=theme_files[fn][0])
for i, fn in enumerate(["WeatherIcons", "HomeNoWifi", "LockNoWifi", "SettingsRegion", "CountryPick", "CityPick", "UnitPick", "WifiSetup"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=4280, w=480, h=320, title=files[fn + ".dc.html"][0])
boards["PhoneSetup.dc.html"] = dict(x=8 * 560, y=4280, w=390, h=844, title=files["PhoneSetup.dc.html"][0])
for i, fn in enumerate(["Timer", "TimerRunning", "TimerSettings", "TimerBreak", "TimerDone", "HomeTimer", "LockTimer"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=5480, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, fn in enumerate(["RobotHappy", "RobotSleepy", "RobotFaces", "RobotPick"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=6180, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, fn in enumerate(["SleepDoze", "SleepAsleep", "SleepStir", "SleepWake", "SettingsSleep", "SleepPick"]):
    boards[fn + ".dc.html"] = dict(x=i * 560, y=6880, w=480, h=320, title=files[fn + ".dc.html"][0])
rows_new = [("forecast", 7580, ["ForecastOpen", "ForecastHours", "ForecastDays", "ForecastOffline"]),
            ("reactions", 8280, ["ReactBattery", "ReactBluetooth", "ReactKnob", "ReactTimer"]),
            ("timers", 8980, ["TimerTitle", "TimerMenu", "TimerStopwatch", "TimerCountdown", "CountdownPick", "TimerWorld", "WorldPick"]),
            ("calendar", 9680, ["HomeCalendar", "HomeCalendarSoon", "HomeCalendarNone", "HomeCalendarUnlinked", "SettingsCalendar"])]
for _, y, names in rows_new:
    for i, fn in enumerate(names):
        boards[fn + ".dc.html"] = dict(x=i * 560, y=y, w=480, h=320, title=files[fn + ".dc.html"][0])
boards["PhoneCalendar.dc.html"] = dict(x=5 * 560, y=9680, w=390, h=844, title=files["PhoneCalendar.dc.html"][0])
for y, names in ((10780, ["LockTwo", "LockTwoStacked", "LockTwoNextDay", "LockTwoTimer", "SettingsLockClocks", "LockClocksPick", "LockClocksLayout"]),
                 (11480, ["WorldTop", "WorldScrolled", "WorldSettings", "WorldCountPick"]),
                 (12180, ["SoundsMusic", "LockMusic", "HomeMusicPill", "HomeProfile", "ProfileToast", "MonitorNoTemp", "ReactKnobApp"])):
    for i, fn in enumerate(names):
        boards[fn + ".dc.html"] = dict(x=i * 560, y=y, w=480, h=320, title=files[fn + ".dc.html"][0])
for i, fn in enumerate(files_touch):
    boards[fn] = dict(x=i * 560, y=12880, w=480, h=320, title=files[fn][0])
for i, fn in enumerate(files_games):
    boards[fn] = dict(x=i * 560, y=13580, w=480, h=320, title=files[fn][0])
for i, fn in enumerate(files_remote):
    boards[fn] = dict(x=i * 560, y=14280, w=480, h=320, title=files[fn][0])
for i, fn in enumerate(files_more):
    boards[fn] = dict(x=(i % 4) * 560, y=14980 + (i // 4) * 440, w=480, h=320, title=files[fn][0])
for i, fn in enumerate(files_mon2):
    boards[fn] = dict(x=2480 + (i % 3) * 560, y=(i // 3) * 440, w=480, h=320, title=files[fn][0])
for i, fn in enumerate(files_snd2):
    boards[fn] = dict(x=2880 + (i % 4) * 560, y=1040 + (i // 4) * 440, w=480, h=320, title=files[fn][0])
canvas = {"v": 3, "createdOnFiles": {"v": 1, "at": "2026-11-06T00:00:00Z"}, "title": "StreamdeckV2 UI Design", "launch": {"view": "canvas"}, "pages": [], "boards": boards, "order": list(boards),
 "notes": {"snd2": {"x": 2880, "y": 950, "text": "Sounds, redesigned (Nov 27)", "kind": "title1", "maxW": 2200}, "mon2": {"x": 2480, "y": -90, "text": "Monitor, redesigned (Nov 27)", "kind": "title1", "maxW": 1600}, "pages": {"x": 0, "y": 800, "text": "Lock screen and pages", "kind": "title1", "maxW": 2720}, "states": {"x": 0, "y": 1500, "text": "Shown only when needed", "kind": "title1", "maxW": 3280}, "highlight": {"x": 0, "y": 2200, "text": "Knob 4 highlighter and focus", "kind": "title1", "maxW": 3280}, "themes": {"x": 0, "y": 2900, "text": "Themes", "kind": "title1", "maxW": 3280}, "weather": {"x": 0, "y": 4040, "text": "Weather, region and Wi-Fi", "kind": "title1", "maxW": 4870}, "timer": {"x": 0, "y": 5240, "text": "Timer (Pomodoro)", "kind": "title1", "maxW": 3840}, "robot": {"x": 0, "y": 5940, "text": "Robot face", "kind": "title1", "maxW": 2160}, "sleep": {"x": 0, "y": 6640, "text": "Night sleep", "kind": "title1", "maxW": 3280}, "forecast": {"x": 0, "y": 7340, "text": "Forecast (Home, press Knob 4 twice; press once or hold to go back)", "kind": "title1", "maxW": 2160}, "reactions": {"x": 0, "y": 8040, "text": "Robot reactions", "kind": "title1", "maxW": 2160}, "timers": {"x": 0, "y": 8740, "text": "More timers (press the timer's title to pick one)", "kind": "title1", "maxW": 3840}, "calendar": {"x": 0, "y": 9440, "text": "Calendar (replaces the usage cards once linked)", "kind": "title1", "maxW": 3190}, "lockclocks": {"x": 0, "y": 10540, "text": "Two clocks on the lock screen (optional: Settings, Lock screen clocks)", "kind": "title1", "maxW": 3840}, "worldmany": {"x": 0, "y": 11240, "text": "World clocks: choose how many, scroll with Knob 4", "kind": "title1", "maxW": 2160}, "companion": {"x": 0, "y": 11940, "text": "With the PC companion app: music, keys per app, real stats", "kind": "title1", "maxW": 3840}, "touch": {"x": 0, "y": 12640, "text": "Touch: swipe between pages, tap anything Knob 4 can highlight", "kind": "title1", "maxW": 2720}, "games": {"x": 0, "y": 13340, "text": "PC games: frame rate on Monitor (PresentMon, through the PC app)", "kind": "title1", "maxW": 1040}, "remote": {"x": 0, "y": 14040, "text": "From anywhere: the deck reaches the PC over the internet (encrypted, through a relay)", "kind": "title1", "maxW": 2720}, "more": {"x": 0, "y": 14740, "text": "Music controls, song line on Home, mic mute light, notifications", "kind": "title1", "maxW": 2160}}, "designSystems": []}
with open(os.path.join(OUT, "canvas.json"), "w", encoding="utf-8", newline="\n") as fh:
    json.dump(canvas, fh, indent=1)
print("wrote", len(files) + 1, "files")
