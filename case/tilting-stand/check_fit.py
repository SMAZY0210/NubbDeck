# Interference / tilt checks. Run with freecadcmd after streamdeck_enclosure.py
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ['ENCL_NO_BUILD'] = '1'
import FreeCAD as App, Part
import streamdeck_enclosure as E
V = App.Vector
HERE = os.path.dirname(os.path.abspath(__file__))
parts = {n: Part.read(os.path.join(HERE, n + ".step")) for n in E.DECK + E.BASE + [E.STRUT]}
B, C, K = E.box, E.cyl, E.K

def report(a, an, b, bn, tol=0.01):
    v = a.common(b).Volume
    if v > tol:
        print("  %s x %s : %.3f mm3" % (an, bn, v))
        return 1
    return 0

# real PCB + back-side THT parts from the KiCad STEP
pcb = Part.read(os.path.join(HERE, "..", "..", "pcb", "fab", "StreamdeckV2.step"))
board = max(pcb.Solids, key=lambda s: s.BoundBox.XLength * s.BoundBox.YLength)
bb = board.BoundBox
pcb.translate(V(-bb.Center.x, -bb.Center.y, -bb.ZMin))
pcb_solids = [s for s in pcb.Solids if s.BoundBox.ZLength >= 0.1]   # skip copper/mask films (contact only)

# proxies for parts without 3D models (deck)
deck_prox = {}
for i, (x, y) in enumerate(E.SWITCHES):
    deck_prox["sw%d_bottom" % i] = B(x - 6.9, x + 6.9, y - 6.9, y + 6.9, E.PCB_T, E.PLATE_TOP - E.PLATE_T - 0.01)
    deck_prox["sw%d_top" % i] = B(x - 7.8, x + 7.8, y - 7.8, y + 7.8, E.PLATE_TOP + 0.01, E.PLATE_TOP + 6.6)
    deck_prox["cap%d" % i] = B(x - 9.1, x + 9.1, y - 9.1, y + 9.1, E.PLATE_TOP + 4.0, E.PLATE_TOP + 20)
for i, (x, y) in enumerate(E.ENCODERS):
    deck_prox["enc%d_body" % i] = B(x - 6, x + 6, y - 6, y + 6, E.PCB_T, E.PCB_T + 6.5)
    deck_prox["enc%d_bush" % i] = C(x, y, 3.5, E.PCB_T + 6.5, E.PCB_T + 13.5)
    deck_prox["enc%d_shaft" % i] = C(x, y, 3.0, E.PCB_T + 13.5, E.PCB_T + 20)
cx, cy = E.DISP_C
deck_prox["display"] = B(cx - 49, cx + 49, cy - 28, cy + 28, E.DISP_PCB_Z + 0.01, E.DISP_PCB_Z + E.DISP_THICK)
x, y = K(168.55, 83.15); deck_prox["disp_J2"] = B(x - 1.27, x + 1.27, y - 17.8, y + 17.8, E.PCB_T, E.DISP_PCB_Z)
x, y = K(73.75, 82.94); deck_prox["disp_J4"] = B(x - 1.27, x + 1.27, y - 5.1, y + 5.1, E.PCB_T, E.DISP_PCB_Z)
x0, _ = K(66, 0); ux, uy = E.USB_C
deck_prox["esp32_board"] = B(x0, x0 + 56.8, uy - 14.1, uy + 14.1, -4.1, -2.5)
deck_prox["esp32_parts"] = B(x0 + 1, x0 + 56.8, uy - 13, uy + 13, -7.4, -4.1)
for s in (-1, 1):
    deck_prox["esp_usbc%d" % s] = B(x0 - 1.2, x0 + 6.3, uy + s * 7 - 4.5, uy + s * 7 + 4.5, -7.4, -4.1)
plugs = {s: B(-E.OUT_W / 2 - 30, -E.OUT_W / 2 - 0.05, uy + s * 7 - 6, uy + s * 7 + 6, -5.75 - 4, -5.75 + 4) for s in (-1, 1)}   # 12 x 8 mm overmold

# proxies (base)
yw = E.BY1 - E.B_WALL
base_prox = {
    "battery_21700": E.cylx(E.BAT_Y, E.BAT_Z, E.BAT_D / 2, E.BAT_XC - 35.5, E.BAT_XC + 35.5),
    "tp4056_pcb": B(E.TP_XC - E.TP_W / 2, E.TP_XC + E.TP_W / 2, yw - 0.6 - E.TP_L, yw - 0.6, E.TP_Z0, E.TP_Z0 + E.TP_T),
    "tp4056_usbc": B(E.TP_XC - 4.47, E.TP_XC + 4.47, yw - 7.3, yw, E.TP_Z0 + E.TP_T, E.TP_Z0 + E.TP_T + 3.2),
    "toggle_body": B(E.TOG_X - 4, E.TOG_X + 4, yw - 16, yw - 0.01, E.TOG_Z - 6.5, E.TOG_Z + 6.5),
    "toggle_bushing": E.cyly(E.TOG_X, E.TOG_Z, 3.0, yw - 0.01, yw + 8),
    "usbc_plug": B(E.TP_XC - 6, E.TP_XC + 6, E.BY1 + 0.01, E.BY1 + 25, E.USBC_Z - 3.5, E.USBC_Z + 3.5),
}
strut = parts[E.STRUT]

bad = 0
print("-- deck parts vs PCB + components")
for n in E.DECK:
    for s in pcb_solids:
        bad += report(parts[n], n, s, "PCB-STEP@(%.0f,%.0f,%.1f)" % tuple(s.BoundBox.Center))
    for pn, ps in deck_prox.items():
        bad += report(parts[n], n, ps, pn)
for i, a in enumerate(E.DECK):
    for b in E.DECK[i + 1:]:
        bad += report(parts[a], a, parts[b], b)
print("-- base parts vs contents / each other")
for n in E.BASE + [E.STRUT]:
    for pn, ps in base_prox.items():
        bad += report(parts[n], n, ps, pn)
bad += report(parts["4_base_tray"], "4_base_tray", parts["5_base_lid"], "5_base_lid")
for n in E.BASE:
    bad += report(parts[n], n, strut, "strut(folded)")
inner = list(base_prox)
for i, a in enumerate(inner):
    for b in inner[i + 1:]:
        bad += report(base_prox[a], a, base_prox[b], b)
print("  interferences:", bad)

print("-- tilt")
deck = Part.makeCompound([parts[n] for n in E.DECK])
base = Part.makeCompound([parts[n] for n in E.BASE])
plug = Part.makeCompound(list(plugs.values()))
dvol = sum(s.Volume for s in deck.Solids); bvol = sum(s.Volume for s in base.Solids)
bcg = sum(s.CenterOfMass.y * s.Volume for s in base.Solids) / bvol
for a in E.ANGLES:
    t = E.tilted(deck, a)
    st = E.strut_at(strut, a)
    col = t.common(base).Volume
    pc = E.tilted(plug, a).common(base).Volume
    sd = st.common(t).Volume
    sb = st.common(base).Volume
    # gap between strut tip and the notch it should sit in (0 = seated)
    gap = st.distToShape(t)[0]
    dcg = sum(s.CenterOfMass.y * s.Volume for s in t.Solids) / dvol
    m_deck, m_base = dvol / 1000 * 1.24 * 0.5 + 200, bvol / 1000 * 1.24 * 0.5 + 75
    cg = (dcg * m_deck + bcg * m_base) / (m_deck + m_base)
    print("  %2d deg: deck/base %.3f, strut/deck %.3f, strut/base %.3f, ESP plug/base %.3f mm3, strut-deck gap %.2f mm, "
          "strut angle %.1f, system CG Y=%.1f (base %.1f..%.1f)" % (a, col, sd, sb, pc, gap, E.strut_angle(a), cg, E.BY0, E.BY1))
