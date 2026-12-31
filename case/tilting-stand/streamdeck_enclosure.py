# StreamdeckV2 enclosure - parametric FreeCAD script
# Run:  "C:\Program Files\FreeCAD 1.1\bin\freecadcmd.exe" streamdeck_enclosure.py
#
# TOP PART - the deck (PCB, switches, encoders, display)
#   1. front_plate   bezel: display window, key opening, encoder well
#   2. middle_plate  MX switch plate, encoder hood, display standoffs (flat bottom)
#   3. back_plate    tray under the PCB: hinge inserts, cable pocket on the hinge
#                    axis, strut notches on the underside
# BOTTOM PART - the power base (21700 + TP4056 + toggle), deck hinges on its front edge
#   4. base_tray     open tray: battery cradle, TP4056 bay, toggle + USB-C in the back
#                    wall, hinge ears, hollow cable knuckle, strut trough
#   5. base_lid      flat lid, the deck rests on it at 0 deg
#   6. strut         kickstand; pivots in the base, tip drops into notches under the
#                    deck for 30/45/60/90 deg, folds flat into the base for 0 deg
#
# Battery wires: tray -> up inside the knuckle tower -> along the hinge axis through
# the knuckle -> into the pocket inside the deck -> J_CHG1 / J_BAT1. Only twists.
#
# Frame: X right, Y toward the back of the deck, Z up. Origin = PCB centre,
# Z=0 = PCB bottom face.  KiCad (kx,ky) -> (kx-143.5, 104-ky)

import os, math
import FreeCAD as App
import Part
import Mesh, MeshPart

V = App.Vector
OUT = os.path.dirname(os.path.abspath(__file__))

# ---------------------------------------------------------------- deck parameters
PCB_T      = 1.6
PCB_W, PCB_H, PCB_R = 155.0, 110.0, 3.0
PCB_CX, PCB_CY = 143.5, 104.0
CLR        = 0.5
WALL       = 3.0
FLOOR_T    = 1.6
UNDER_PCB  = 12.0     # room under the PCB: ESP32 (7.4) + hinge cable pocket
Z_BOT      = -(UNDER_PCB + FLOOR_T)
Z_FLOOR    = Z_BOT + FLOOR_T
PLATE_T    = 1.5
PLATE_TOP  = PCB_T + 5.0
SW_CUT     = 14.0
DISP_PCB_Z = PCB_T + 8.5 + 2.5
DISP_THICK = 6.4
DISP_WIN   = (74.0, 50.0)
DISP_OFF   = (0.0, 0.0)
WIN_CHAMF  = 1.2
SKIN       = 1.6
FRONT_TOP  = DISP_PCB_Z + DISP_THICK + 0.4 + SKIN
ENC_BODY_TOP = PCB_T + 7.5
HOOD_TOP   = 15.0
BUSH_D     = 7.6
INSERT_D   = 4.0
POST_D     = 9.0
STUB_D     = 6.6

# ---------------------------------------------------------------- hinge
HR         = 7.0      # hinge axis: HR behind the deck front face and HR above its bottom
ANGLES     = [0, 30, 45, 60, 90]
EAR_T      = 5.0
EAR_GAP    = 0.5
EAR_R      = 8.0
KN_X       = (-57.0, -45.0)   # cable knuckle X range (near J_CHG1/J_BAT1, clear of PCB bosses)
KN_R       = 4.0
KN_BORE    = 5.0      # wire bore (4-5 thin wires; crimp the JST pins after threading)
KN_WEB     = 8.0
POCKET_CLR = 0.5

# ---------------------------------------------------------------- strut
STRUT_B    = 50.0     # pivot behind the hinge axis (base frame)
STRUT_BZ   = -HR - 3.0
STRUT_S    = 52.0     # pivot-to-tip
STRUT_T    = 6.0      # thickness (= 2 x end radius)
STRUT_W    = 12.0
STRUT_X    = 40.0
TIP_Z      = -HR + 1.0          # tip centre in deck frame (1 mm above deck bottom)
NOTCH_L, NOTCH_D = 9.0, 4.6     # notch length along Y, depth from deck bottom

# ---------------------------------------------------------------- base
B_WALL     = 2.0
B_FLOOR    = 1.6
LID_T      = 2.0
BAT_D      = 21.7
BAT_L      = 76.0
BAT_XC     = -44.0
TP_W, TP_L, TP_T = 17.8, 28.5, 1.6
TP_PAD     = 2.0
TP_XC      = 12.0
USBC_W, USBC_H = 9.6, 3.9
USBC_RECESS = (12.5, 7.5, 1.0)
TOG_HOLE   = 6.3
TOG_X      = 66.0
LID_SCREW  = 2.5

# ---------------------------------------------------------------- derived
OUT_W = PCB_W + 2 * (CLR + WALL)
OUT_H = PCB_H + 2 * (CLR + WALL)
OUT_R = PCB_R + CLR + WALL
IN_W, IN_H, IN_R = PCB_W + 2 * CLR, PCB_H + 2 * CLR, PCB_R + CLR
YP = -OUT_H / 2 + HR            # hinge axis
ZP = Z_BOT + HR
BASE_IN_H = BAT_D + 1.3
BASE_H = B_FLOOR + BASE_IN_H + LID_T
Z_DESK = Z_BOT - BASE_H
WALL_TOP = Z_BOT - LID_T
BX = OUT_W / 2 + EAR_GAP + EAR_T          # base half width (ears flush with the sides)
BY0, BY1 = YP, OUT_H / 2                   # base front face on the hinge axis, back flush with deck
BZ_FLOOR = Z_DESK + B_FLOOR
EAR_X0 = OUT_W / 2 + EAR_GAP

def K(kx, ky):
    return (kx - PCB_CX, PCB_CY - ky)

HOLES = [K(70, 53), K(217, 53), K(70, 155), K(217, 155)]
SWITCHES = [K(fx - 2.54, fy + 5.08)
            for fy in (119.345, 138.395)
            for fx in (88.89, 107.94, 126.99, 146.04, 165.09, 184.14, 203.19)]
ENCODERS = [K(ex + 7.5, ey + 2.5) for (ex, ey) in ((176, 68.5), (200, 68.5), (176, 92.5), (200, 92.5))]
DISP_C = K(121, 83)
DISP_HOLES = [K(121 + dx, 83 + dy) for dx in (-46.25, 46.25) for dy in (-24.75, 24.75)]
USB_C = K(66, 83)

def notch_s(a):
    """Deck-frame distance behind the hinge of the notch for tilt angle a."""
    ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
    A = -TIP_Z * sa - STRUT_B
    Bv = TIP_Z * ca - STRUT_BZ
    p = 2 * (A * ca + Bv * sa)
    q = A * A + Bv * Bv - STRUT_S ** 2
    return (-p + math.sqrt(p * p - 4 * q)) / 2

NOTCHES = {a: notch_s(a) for a in ANGLES if a > 0}
STRUT_FWD  = 16.0     # trough extends this far in front of the pivot (strut leans past vertical at 90 deg)

# battery / charger positions (absolute)
BAT_Y = BY0 + B_WALL + 30.0
BAT_Z = BZ_FLOOR + 0.4 + BAT_D / 2
TP_Z0 = BZ_FLOOR + TP_PAD
USBC_Z = TP_Z0 + TP_T + 1.6
TOG_Z = BZ_FLOOR + 11.5

# ---------------------------------------------------------------- helpers
def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))

def cyl(cx, cy, r, z0, z1):
    return Part.makeCylinder(r, z1 - z0, V(cx, cy, z0))

def cylx(cy, cz, r, x0, x1):
    return Part.makeCylinder(r, x1 - x0, V(x0, cy, cz), V(1, 0, 0))

def cyly(cx, cz, r, y0, y1):
    return Part.makeCylinder(r, y1 - y0, V(cx, y0, cz), V(0, 1, 0))

def rrect(cx, cy, w, h, r, z0, z1):
    r = min(r, w / 2 - 0.01, h / 2 - 0.01)
    s = box(cx - w / 2 + r, cx + w / 2 - r, cy - h / 2, cy + h / 2, z0, z1)
    s = s.fuse(box(cx - w / 2, cx + w / 2, cy - h / 2 + r, cy + h / 2 - r, z0, z1))
    for sx in (-1, 1):
        for sy in (-1, 1):
            s = s.fuse(cyl(cx + sx * (w / 2 - r), cy + sy * (h / 2 - r), r, z0, z1))
    return s.removeSplitter()

def rrect_k(kx0, kx1, ky0, ky1, r, z0, z1):
    (x0, y1), (x1, y0) = K(kx0, ky0), K(kx1, ky1)
    return rrect((x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0, r, z0, z1)

def stadium_y(cx, cz, w, h, y0, y1):
    r = h / 2
    s = box(cx - w / 2 + r, cx + w / 2 - r, y0, y1, cz - r, cz + r)
    return s.fuse([cyly(cx - w / 2 + r, cz, r, y0, y1), cyly(cx + w / 2 - r, cz, r, y0, y1)]).removeSplitter()

def fuse_all(shapes):
    s = shapes[0]
    for o in shapes[1:]:
        s = s.fuse(o)
    return s.removeSplitter()

def yz_prism(pts, x0, x1):
    """Prism from a polygon in the YZ plane, extruded from x0 to x1."""
    p = [V(x0, y, z) for y, z in pts]
    return Part.Face(Part.makePolygon(p + [p[0]])).extrude(V(x1 - x0, 0, 0))

def front_chamfer_cutter(c):
    pts = [(YP, ZP - c), (YP - c, ZP), (YP - c - 80, ZP), (YP - c - 80, ZP - c - 80), (YP, ZP - c - 80)]
    return yz_prism(pts, -150, 150)

def rect_wire(x0, x1, y0, y1, z):
    p = [V(x0, y0, z), V(x1, y0, z), V(x1, y1, z), V(x0, y1, z)]
    return Part.makePolygon(p + [p[0]])

def kn_notch_box():
    """Region the base knuckle + web sweep through in the deck frame (0..90 deg)."""
    h = KN_WEB / 2 + POCKET_CLR
    return box(KN_X[0] - POCKET_CLR, KN_X[1] + POCKET_CLR, YP - 30, YP + h, ZP - 30, ZP + h)

# ================================================================ TOP PART
def make_back():
    outer = rrect(0, 0, OUT_W, OUT_H, OUT_R, Z_BOT, PLATE_TOP)
    outer = outer.cut(front_chamfer_cutter(HR))
    cav = rrect(0, 0, IN_W, IN_H, IN_R, Z_FLOOR, PLATE_TOP + 1)
    cav = cav.cut(front_chamfer_cutter(HR - FLOOR_T * math.sqrt(2)))
    tub = outer.cut(cav)

    zf = Z_FLOOR - 0.2
    add = [cyl(x, y, POST_D / 2, zf, 0) for x, y in HOLES]
    for s in (-1, 1):                                   # hinge-screw bosses
        xa, xb = s * (IN_W / 2 + 1), s * (IN_W / 2 - 3)
        add.append(box(min(xa, xb), max(xa, xb), YP - 4.5, YP + 4.5, zf, ZP + 4.0))
    # cable pocket around the knuckle: shell + end walls
    ro = KN_R + POCKET_CLR + 1.4
    pocket = cylx(YP, ZP, ro, KN_X[0] - POCKET_CLR - 1.4, KN_X[1] + POCKET_CLR + 1.4)
    pocket = pocket.fuse(box(KN_X[0] - POCKET_CLR - 1.4, KN_X[1] + POCKET_CLR + 1.4, YP - ro, YP + ro, zf, ZP))
    add.append(pocket)
    # strut notch rail
    nspans = notch_spans()
    add.append(box(STRUT_X - STRUT_W / 2 - 3, STRUT_X + STRUT_W / 2 + 3,
                   min(y0 for y0, y1 in nspans.values()) - 3, max(y1 for y0, y1 in nspans.values()) + 3,
                   zf, Z_BOT + NOTCH_D + 1.6))
    tub = tub.fuse(fuse_all(add)).common(outer).removeSplitter()

    cuts = []
    for x, y in HOLES:
        cuts.append(cyl(x, y, 1.7, Z_BOT - 1, 1))
        cuts.append(cyl(x, y, 3.2, Z_BOT - 1, -9.0))          # M3x14 from below
    for s in (-1, 1):                                       # hinge screw inserts on the axis
        xo, xi = s * (OUT_W / 2 + 1), s * (OUT_W / 2 - 4.5)
        cuts.append(cylx(YP, ZP, INSERT_D / 2, min(xo, xi), max(xo, xi)))
    # knuckle pocket: swept space + opening toward the base
    cuts.append(cylx(YP, ZP, KN_R + POCKET_CLR, KN_X[0] - POCKET_CLR, KN_X[1] + POCKET_CLR))
    cuts.append(kn_notch_box())
    cuts.append(cylx(YP, ZP, KN_BORE / 2, KN_X[1], KN_X[1] + POCKET_CLR + 3))   # wires into the deck
    # strut notches
    for a, (y0, y1) in nspans.items():
        cuts.append(box(STRUT_X - STRUT_W / 2 - 0.6, STRUT_X + STRUT_W / 2 + 0.6,
                        y0, y1, Z_BOT - 1, Z_BOT + NOTCH_D))
    ux0, ux1 = -OUT_W / 2 - 1, -IN_W / 2 + 1.5              # ESP32 USB-C slot
    uy, half, zc, rz = USB_C[1], 11.0, -5.75, 3.5
    cuts += [box(ux0, ux1, uy - half, uy + half, zc - rz, zc + rz),
             cylx(uy - half, zc, rz, ux0, ux1), cylx(uy + half, zc, rz, ux0, ux1)]
    return tub.cut(fuse_all(cuts)).removeSplitter()

def make_middle():
    ow, oh, orr = IN_W - 0.5, IN_H - 0.5, IN_R - 0.25
    z_pl0 = PLATE_TOP - PLATE_T
    slab = rrect(0, 0, ow, oh, orr, z_pl0, PLATE_TOP)
    hood = rrect_k(173, 218, 60.5, 105.5, 4, z_pl0, HOOD_TOP)
    stand = [cyl(x, y, 2.75, PLATE_TOP - 0.01, DISP_PCB_Z) for x, y in DISP_HOLES]
    mid = fuse_all([slab, hood] + stand)
    cuts = []
    for x, y in SWITCHES:
        cuts.append(box(x - SW_CUT / 2, x + SW_CUT / 2, y - SW_CUT / 2, y + SW_CUT / 2, 0, PLATE_TOP + 1))
    cuts.append(rrect_k(166.0, 171.0, 64.5, 101.8, 1, 0, PLATE_TOP + 1))
    cuts.append(rrect_k(71.25, 76.25, 77.0, 89.0, 1, 0, PLATE_TOP + 1))
    for x, y in ENCODERS:
        cuts.append(box(x - 8, x + 8, y - 7, y + 7, 0, ENC_BODY_TOP))
        cuts.append(cyl(x, y, BUSH_D / 2, 0, HOOD_TOP + 1))
    for x, y in HOLES:
        cuts.append(cyl(x, y, STUB_D / 2 + 0.3, 0, PLATE_TOP + 1))
    for x, y in DISP_HOLES:
        cuts.append(cyl(x, y, 1.1, z_pl0 - 0.1, DISP_PCB_Z + 0.1))
    return mid.cut(fuse_all(cuts)).removeSplitter()

def make_front():
    z_skin = FRONT_TOP - SKIN
    fo = rrect(0, 0, OUT_W, OUT_H, OUT_R, PLATE_TOP, FRONT_TOP)
    fi = rrect(0, 0, IN_W, IN_H, IN_R, PLATE_TOP - 1, z_skin)
    front = fo.cut(fi)
    posts = []
    for x, y in HOLES:
        posts.append(cyl(x, y, POST_D / 2, PLATE_TOP, z_skin + 0.01))
        wx = math.copysign(IN_W / 2 + 0.5, x)
        wy = math.copysign(IN_H / 2 + 0.5, y)
        posts.append(box(min(x, wx), max(x, wx), min(y, wy), max(y, wy), PLATE_TOP, z_skin + 0.01))
    posts = fuse_all(posts)
    (ax0, ay1), (ax1, ay0) = K(71.4, 54.4), K(170.6, 111.6)
    ko = box(ax0, ax1, ay0, ay1, DISP_PCB_Z - 0.4, z_skin + 0.02)
    ko = ko.fuse(Part.makeLoft([rect_wire(ax0 + 3, ax1 - 3, ay0 + 3, ay1 - 3, DISP_PCB_Z - 3.4),
                                rect_wire(ax0, ax1, ay0, ay1, DISP_PCB_Z - 0.39)], True))
    posts = posts.cut(ko)
    posts = posts.cut(fuse_all([cyl(x, y, 2.75 + 0.5, PLATE_TOP - 1, z_skin + 1) for x, y in DISP_HOLES]))
    stubs = fuse_all([cyl(x, y, STUB_D / 2, PCB_T, PLATE_TOP + 0.01) for x, y in HOLES])
    front = front.fuse(posts).common(fo).fuse(stubs).removeSplitter()
    cuts = []
    for x, y in HOLES:
        cuts.append(cyl(x, y, INSERT_D / 2, PCB_T - 1, PCB_T + 5.5))
    xs = [p[0] for p in SWITCHES]; ys = [p[1] for p in SWITCHES]
    m = 19.05 / 2 + 0.75
    kx0, kx1, ky0, ky1 = min(xs) - m, max(xs) + m, min(ys) - m, max(ys) + m
    cuts.append(rrect((kx0 + kx1) / 2, (ky0 + ky1) / 2, kx1 - kx0, ky1 - ky0, 1.5, 0, FRONT_TOP + 1))
    cuts.append(rrect_k(172.5, 218.5, 60.0, 106.0, 4.5, 0, FRONT_TOP + 1))
    cx, cy = K(121 + DISP_OFF[0], 83 + DISP_OFF[1])
    w, h = DISP_WIN
    cuts.append(box(cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2, 0, FRONT_TOP + 1))
    c = WIN_CHAMF
    cuts.append(Part.makeLoft([rect_wire(cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2, FRONT_TOP - c),
                               rect_wire(cx - w / 2 - c - 0.1, cx + w / 2 + c + 0.1, cy - h / 2 - c - 0.1, cy + h / 2 + c + 0.1, FRONT_TOP + 0.1)], True))
    return front.cut(fuse_all(cuts)).removeSplitter()

# ================================================================ BOTTOM PART
def lid_screws():
    xi = BX - B_WALL
    return [(-xi + 3.6, BY1 - B_WALL - 3.6), (xi - 3.6, BY1 - B_WALL - 3.6),
            (-EAR_X0 + 4.5, BY0 + B_WALL + 3.6), (EAR_X0 - 4.5, BY0 + B_WALL + 3.6)]

def trough_dims():
    x0, x1 = STRUT_X - STRUT_W / 2 - 0.4, STRUT_X + STRUT_W / 2 + 0.4
    y0, y1 = BY0 + STRUT_B - STRUT_FWD, BY0 + STRUT_B + STRUT_S + 4.0
    return x0, x1, y0, y1

def ear_profile(x0, x1):
    """Ear: disc around the hinge axis, lower-front quadrant replaced by a 45 deg chord
    (prints without support), joined down into the tray corner."""
    disc = cylx(YP, ZP, EAR_R, x0, x1)
    chord = yz_prism([(YP - EAR_R - 1, ZP), (YP, ZP - EAR_R - 1), (YP - EAR_R - 20, ZP - EAR_R - 20), (YP - EAR_R - 20, ZP)], x0, x1)
    chord = yz_prism([(YP - EAR_R, ZP), (YP, ZP - EAR_R), (YP - 40, ZP - 40), (YP - 40, ZP)], x0, x1)
    disc = disc.cut(chord)
    block = box(x0, x1, YP, YP + EAR_R + 6, Z_DESK, ZP)
    return disc.fuse(block).removeSplitter()

def make_tray():
    cy = (BY0 + BY1) / 2
    w, d = 2 * BX, BY1 - BY0
    shell = rrect(0, cy, w, d, 3, Z_DESK, WALL_TOP)
    inner = rrect(0, cy, w - 2 * B_WALL, d - 2 * B_WALL, 1.5, BZ_FLOOR, WALL_TOP + 1)
    tray = shell.cut(inner)
    zf = BZ_FLOOR - 0.2
    add = []
    # hinge ears (top is above the lid, so they run up through lid notches)
    for s in (-1, 1):
        xa, xb = s * EAR_X0, s * BX
        add.append(ear_profile(min(xa, xb), max(xa, xb)))
    # cable knuckle tower: knuckle on the axis, web straight down onto the front wall
    kx0, kx1 = KN_X
    add.append(cylx(YP, ZP, KN_R, kx0, kx1))
    add.append(box(kx0, kx1, YP - KN_WEB / 2, YP + KN_WEB / 2, Z_DESK, ZP))
    # lid screw bosses
    for x, y in lid_screws():
        add.append(cyl(x, y, 3.4, zf, WALL_TOP))
    # strut trough walls (up to the base top, through a slot in the lid)
    tx0, tx1, ty0, ty1 = trough_dims()
    add.append(box(tx0 - 2, tx1 + 2, ty0 - 2, min(ty1 + 2, BY1), zf, Z_BOT).cut(box(tx0, tx1, ty0, ty1, zf - 1, Z_BOT + 1)))
    # 21700 saddles + end stops
    for dx in (-BAT_L / 2 + 14, BAT_L / 2 - 14):
        x = BAT_XC + dx
        add.append(box(x - 3, x + 3, BAT_Y - BAT_D / 2 - 1.5, BAT_Y + BAT_D / 2 + 1.5, zf, BZ_FLOOR + BAT_D * 0.5)
                   .cut(cylx(BAT_Y, BAT_Z, BAT_D / 2 + 0.3, x - 4, x + 4)))
    for s in (-1, 1):
        x0 = BAT_XC + s * BAT_L / 2
        stop = box(min(x0, x0 + s * 2.4), max(x0, x0 + s * 2.4), BAT_Y - 8, BAT_Y + 8, zf, BZ_FLOOR + 15)
        stop = stop.cut(box(min(x0, x0 + s * 2.4) - 1, max(x0, x0 + s * 2.4) + 1, BAT_Y - 3, BAT_Y + 3, BZ_FLOOR + 5, BZ_FLOOR + 16))
        add.append(stop)
    # TP4056 pad + fence against the back wall
    yw = BY1 - B_WALL
    add.append(box(TP_XC - TP_W / 2 + 1, TP_XC + TP_W / 2 - 1, yw - TP_L + 2, yw - 2, zf, TP_Z0))
    fence = box(TP_XC - TP_W / 2 - 1.8, TP_XC + TP_W / 2 + 1.8, yw - TP_L - 2.4, yw + 0.5, zf, TP_Z0 + TP_T + 1.5)
    fence = fence.cut(box(TP_XC - TP_W / 2 - 0.3, TP_XC + TP_W / 2 + 0.3, yw - TP_L - 1.2, yw + 1, TP_Z0 - 5, TP_Z0 + 10))
    fence = fence.cut(box(TP_XC - 4, TP_XC + 4, yw - TP_L - 4, yw - TP_L, TP_Z0 - 0.5, TP_Z0 + 10))
    add.append(fence)
    tray = tray.fuse(fuse_all(add)).removeSplitter()

    cuts = []
    for x, y in lid_screws():
        cuts.append(cyl(x, y, LID_SCREW / 2, WALL_TOP - 10, WALL_TOP + 1))
    for s in (-1, 1):                                         # hinge screw holes in the ears
        cuts.append(cylx(YP, ZP, 1.7, s * EAR_X0 - 1, s * BX + 1) if s > 0 else cylx(YP, ZP, 1.7, -BX - 1, -EAR_X0 + 1))
    # wire path: along the knuckle axis, then down the tower into the tray
    cuts.append(cylx(YP, ZP, KN_BORE / 2, (kx0 + kx1) / 2 - KN_BORE / 2, kx1 + 1))
    cuts.append(cyl((kx0 + kx1) / 2, YP, KN_BORE / 2 - 0.3, BZ_FLOOR + 3, ZP))
    cuts.append(box((kx0 + kx1) / 2 - 2.2, (kx0 + kx1) / 2 + 2.2, YP, YP + B_WALL + 2, BZ_FLOOR + 3, BZ_FLOOR + 3 + 2 * 2.2))
    # strut pivot pin
    tx0, tx1, ty0, ty1 = trough_dims()
    cuts.append(cylx(YP + STRUT_B, ZP + STRUT_BZ, 1.65, tx0 - 3, tx1 + 3))
    # back wall: USB-C + recess, toggle
    yo = BY1
    cuts.append(stadium_y(TP_XC, USBC_Z, USBC_W, USBC_H, yw - 1, yo + 1))
    rw, rh, rd = USBC_RECESS
    cuts.append(stadium_y(TP_XC, USBC_Z, rw, rh, yo - rd, yo + 1))
    cuts.append(cyly(TOG_X, TOG_Z, TOG_HOLE / 2, yw - 1, yo + 1))
    return tray.cut(fuse_all(cuts)).removeSplitter()

def make_lid():
    cy = (BY0 + BY1) / 2
    w, d = 2 * BX, BY1 - BY0
    lid = rrect(0, cy, w, d, 3, WALL_TOP, Z_BOT)
    cuts = []
    for s in (-1, 1):                                          # ear notches
        xa, xb = s * (EAR_X0 - 0.3), s * (BX + 1)
        cuts.append(box(min(xa, xb), max(xa, xb), BY0 - 1, YP + EAR_R + 6.3, WALL_TOP - 1, Z_BOT + 1))
    kx0, kx1 = KN_X                                            # knuckle tower notch
    cuts.append(box(kx0 - 0.3, kx1 + 0.3, BY0 - 1, YP + KN_WEB / 2 + 0.3, WALL_TOP - 1, Z_BOT + 1))
    tx0, tx1, ty0, ty1 = trough_dims()                         # strut slot
    cuts.append(box(tx0 - 2.3, tx1 + 2.3, ty0 - 2.3, min(ty1 + 2.3, BY1 + 1), WALL_TOP - 1, Z_BOT + 1))
    for x, y in lid_screws():
        cuts.append(cyl(x, y, 1.7, WALL_TOP - 1, Z_BOT + 1))
        cuts.append(Part.makeCone(1.7, 3.3, 1.6, V(x, y, Z_BOT - 1.6)))
        cuts.append(cyl(x, y, 3.3, Z_BOT - 0.001, Z_BOT + 1))
    return lid.cut(fuse_all(cuts)).removeSplitter()

def make_strut():
    """Built folded (0 deg position): pivot at (STRUT_B, STRUT_BZ), tip toward the back."""
    r = STRUT_T / 2
    y0, z0 = YP + STRUT_B, ZP + STRUT_BZ
    x0, x1 = STRUT_X - STRUT_W / 2, STRUT_X + STRUT_W / 2
    s = cylx(y0, z0, r, x0, x1).fuse([box(x0, x1, y0, y0 + STRUT_S, z0 - r, z0 + r),
                                     cylx(y0 + STRUT_S, z0, r, x0, x1)])
    s = s.cut(cylx(y0, z0, 1.7, x0 - 1, x1 + 1))
    return s.removeSplitter()

def notch_spans():
    """Y range of each notch = footprint of the seated strut in the deck underside (+0.5 mm),
    so the strut body never touches the notch edges at shallow angles."""
    st = make_strut()
    slab = box(STRUT_X - 20, STRUT_X + 20, -200, 200, Z_BOT - 2, Z_BOT + NOTCH_D)
    spans = {}
    for a in NOTCHES:
        s = st.copy()
        s.rotate(V(0, YP + STRUT_B, ZP + STRUT_BZ), V(1, 0, 0), strut_angle(a))
        s.rotate(V(0, YP, ZP), V(1, 0, 0), -a)            # into the deck frame
        bb = s.common(slab).BoundBox
        spans[a] = (bb.YMin - 0.5, bb.YMax + 0.5)
    return spans

def strut_angle(a):
    """Strut rotation (deg, about its pivot, + lifts the tip) for deck tilt a."""
    if a == 0:
        return 0.0
    s = NOTCHES[a]
    ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
    ty, tz = s * ca - TIP_Z * sa, s * sa + TIP_Z * ca
    return math.degrees(math.atan2(tz - STRUT_BZ, ty - STRUT_B))

# ---------------------------------------------------------------- build + export
DECK = ["1_front_plate", "2_middle_plate", "3_back_plate"]
BASE = ["4_base_tray", "5_base_lid"]
STRUT = "6_strut"

def export(shape, name):
    shape.exportStep(os.path.join(OUT, name + ".step"))
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.03, AngularDeflection=0.25, Relative=False)
    mesh.write(os.path.join(OUT, name + ".stl"))
    bb = shape.BoundBox
    print("%-14s vol=%6.1f cm3  bbox X[%7.2f %7.2f] Y[%7.2f %7.2f] Z[%7.2f %7.2f] valid=%s solids=%d" % (
        name, shape.Volume / 1000, bb.XMin, bb.XMax, bb.YMin, bb.YMax, bb.ZMin, bb.ZMax,
        shape.isValid(), len(shape.Solids)))

def tilted(shape, angle):
    s = shape.copy()
    s.rotate(V(0, YP, ZP), V(1, 0, 0), angle)
    return s

def strut_at(strut, a):
    s = strut.copy()
    s.rotate(V(0, YP + STRUT_B, ZP + STRUT_BZ), V(1, 0, 0), strut_angle(a))
    return s

if __name__ in ("__main__", "streamdeck_enclosure") and os.environ.get("ENCL_NO_BUILD") != "1":
    print("deck %.1f mm + base %.1f mm = %.1f mm; hinge Y=%.2f Z=%.2f" % (
        FRONT_TOP - Z_BOT, BASE_H, FRONT_TOP - Z_DESK, YP, ZP))
    print("notches (mm behind hinge): " + ", ".join("%d deg: %.1f" % (a, s) for a, s in NOTCHES.items()))
    os.makedirs(os.path.join(OUT, "preview"), exist_ok=True)
    for old in ("4_stand_left", "5_stand_right", "4_base", "5_base_lid"):
        for ext in (".step", ".stl"):
            p = os.path.join(OUT, old + ext)
            if os.path.exists(p):
                os.remove(p)
    parts = {"1_front_plate": make_front(), "2_middle_plate": make_middle(), "3_back_plate": make_back(),
             "4_base_tray": make_tray(), "5_base_lid": make_lid(), "6_strut": make_strut()}
    for n, s in parts.items():
        export(s, n)
    for a in ANGLES:
        comp = Part.makeCompound([tilted(parts[n], a) for n in DECK] + [parts[n] for n in BASE]
                                 + [strut_at(parts[STRUT], a)])
        comp.exportStep(os.path.join(OUT, "assembly_%02ddeg.step" % a))
        mesh = MeshPart.meshFromShape(Shape=comp, LinearDeflection=0.08, AngularDeflection=0.4, Relative=False)
        mesh.write(os.path.join(OUT, "preview", "assembly_%02ddeg.stl" % a))
