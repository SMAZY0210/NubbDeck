"""
StreamdeckV2 enclosure, parametric (CadQuery).

Parts:
  1. bottom_case  - tray with sloped floor (~11 deg desk tilt), 21700 cradle, TP4056 pad
  2. plate        - 1.5 mm MX switch plate, clamped between case rim and cover
  3. top_cover    - bezel that hides the display edges, key well, knob rings
  (+) spacer      - only for the CNC/sheet plate: 3.5 mm corner spacer (print or buy)

All positions come from the KiCad files (StreamdeckV2-all-pos / gerbers).
KiCad coords (kx, ky, y down) are converted with X = kx - 143.5, Y = 104 - ky.
Z = 0 is the top surface of the main PCB.

Run:  python streamdeck_case.py            -> writes ./out/{print,cnc}/...
"""
import math, os, json
import cadquery as cq

# ----------------------------------------------------------------------------
# Parameters
# ----------------------------------------------------------------------------
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")

# Main PCB (from Edge_Cuts)
PCB_X0, PCB_X1, PCB_Y0, PCB_Y1 = 66.0, 221.0, 49.0, 159.0
PCB_R, PCB_T = 3.0, 1.6
PCB_HOLES = [(70, 53), (217, 53), (70, 155), (217, 155)]

# Shell
CLR = 0.5            # PCB edge to inner wall
WALL = 3.0
OUT_R = PCB_R + CLR + WALL
IN_R = PCB_R + CLR

# PCB revision needed: move SW1-SW14 + D1-D14 down by this much (see README)
KEY_SHIFT = 5.0
KEY_X = [88.89 + 19.05 * i for i in range(7)]
KEY_Y = [119.345 + KEY_SHIFT, 138.395 + KEY_SHIFT]
KEY_PITCH = 19.05
KEY_MARGIN = 0.75    # opening beyond the 19.05 grid cell (caps are ~18 mm)
MX_CUT = 14.0

# Display MSP3520 (corrected footprint: holes 92.0 x 49.5, headers +-47)
DISP_C = (121.0, 83.0)
DISP_L, DISP_W = 98.0, 56.34
DISP_HOLES = [(75.0, 58.25), (167.0, 58.25), (75.0, 107.75), (167.0, 107.75)]
DISP_AA = (73.44, 48.96)
DISP_AA_C = (72.0 + 9.95 + 73.44 / 2, 83.0)   # AA sits 2.33 mm toward the SD header
DISP_Z0 = 11.0       # module PCB underside: 8.5 mm female header + 2.5 mm male plastic
DISP_STACK = 5.8     # PCB+tape+LCD+touch, from the MSP3520 drawing
DISP_TOP = DISP_Z0 + DISP_STACK
WINDOW_MARGIN = 0.6
HDR_J2_X, HDR_J4_X = 168.0, 74.0

# EC11 encoders
ENC = [(176, 68.5), (200, 68.5), (176, 92.5), (200, 92.5)]
ENC_BODY = 12.0
SHAFT_HOLE = 9.0
KNOB_D = 20.0
KNOB_RING_D = KNOB_D + 1.5
KNOB_RING_DEPTH = 1.0

# Z stack
PLATE_T = 1.5
PLATE_TOP = 5.0      # MX spec: plate top 5.0 above PCB
PLATE_Z0 = PLATE_TOP - PLATE_T
COVER_Z0 = PLATE_TOP
SKIN = 2.2
COVER_TOP = DISP_TOP + 0.5 + SKIN   # 0.5 air gap so the bezel never presses the touch panel
COVER_FILLET = 2.0
WELL_RIB = 2.0
DISP_RIB = 1.2

# Screws / inserts
CASE_BOSS_D = 8.5
CLEAR_D = 3.4
CB_D = 6.2           # M3 socket head 5.5
INSERT = {"print": (4.0, 6.0), "cnc": (2.5, 9.0)}   # (hole dia, depth): heat-set vs tapped M3

# Battery 21700 (along X, against the back wall, right of the ESP32)
BAT_D = 21.2
BAT_R = BAT_D / 2
BAT_L = 74.0         # cradle inner length (cell 70 + tabs). Protected cells: raise to ~77
BAT_X0 = 136.0
BAT_TOP = -5.0       # clears THT leads / axial parts on PCB underside
BAT_KY = PCB_Y0 - CLR + BAT_R + 0.6
BAT_CZ = BAT_TOP - BAT_R

# Floor
FRONT_FLOOR = -7.5   # inner floor at the front wall
FLOOR_T = 2.5

# TP4056 module (USB-C w/ protection, 28 x 17.5) on a flat pad, back-left
# Turned so its USB-C exits the back wall. Long side runs front-to-back; it slides
# under the edge of the DevKit, so the receptacle top stays below the DevKit's header tails.
TP_X0 = 81.0             # left edge of the module (kx)
TP_L, TP_W = 28.0, 17.5  # length (front-back), width
TP_USB_OVERHANG = 0.5    # receptacle past the module PCB edge (measure yours)
TP_KY0 = PCB_Y0 - CLR + 0.3 + TP_USB_OVERHANG    # module PCB back edge, mouth 0.3 mm behind the wall
TP_USB_H = 3.3
TP_TOP_LIMIT = -9.5      # DevKit header tails reach ~-8.7
TP_POCKET = 1.2
TP_PCB_TOP = TP_TOP_LIMIT - TP_USB_H
TP_Z = TP_PCB_TOP - 1.6 + TP_POCKET               # pad top
TP_USB_Z = TP_PCB_TOP + TP_USB_H / 2
TP_USB_SLOT = (12.5, 7.0)
TP_SCREW_DEPTH = 4.5  # M2x6 through module + washer
TP_SCREW_D = {"print": 1.7, "cnc": 1.6}   # M2 self-tap / M2 tap drill

# ESP32-S3-DevKitC-1 (socketed under the PCB), USB at the left wall
# Board geometry measured from Espressif's DXF_ESP32-S3-DevKitC-1_V1.1_20220429.dxf
# (local x across the board 0..25.4, local y along it, 0 = USB edge):
#   header rows x = 1.27 / 24.13, pin nearest USB at y = 7.96, board end y = 62.87,
#   WROOM antenna to y = 69.15, USB-C bodies x 2.3-9.7 (UART) and 15.7-23.1 (USB),
#   receptacle mouths 0.87 past the board edge.
# Mapped onto the main PCB through U1 pads: pin 22 at (67.76, 94.43), pin 44 at (67.76, 71.57).
ESP_SOCKETED = False      # soldered straight to the PCB underside (2.5 mm header plastic)
DK_PIN22 = (67.76, 94.43)
DK_ROW_KY = (94.43, 71.57)
def dk_kx(y_local): return DK_PIN22[0] + (y_local - 7.96)
def dk_ky(x_local): return DK_ROW_KY[0] - (x_local - 1.27)
DK_EDGE_KX = dk_kx(0.0)                 # 59.80, 6.2 mm past the main PCB edge
DK_MOUTH_KX = dk_kx(-0.87)              # 58.93
ESP_PCB_BOT = -PCB_T - (8.5 + 2.5 if ESP_SOCKETED else 2.5) - 1.6   # DevKit component face (faces down)
USBC_H = 3.26
USB_Z = ESP_PCB_BOT - USBC_H / 2        # -7.33
USB_KY = dk_ky((15.7 + 23.1) / 2)       # native "USB" port, 76.30
UART_KY = dk_ky((2.3 + 9.7) / 2)        # "UART" port, 89.70
USB_UART_HOLE = True                    # both DevKit ports open (one shared bay: they are only 13.4 mm apart)
USB_SLOT = (12.5, 7.0)                  # per-port opening; cable overmold passes the whole wall

# Mini toggle switch (MTS-102 style, 1/4"-40 bushing), left wall behind the USB bay
TOGGLE_KY, TOGGLE_Z = 62.0, -15.0
TOGGLE_HOLE = 6.6
TOGGLE_BODY = (8.0, 13.0, 18.0)         # (along wall, height, depth incl. lugs) for the clash check
USB_MOUTH_GAP = 0.3                     # receptacle mouth to the wall's inner face
PORT_SKIN = 1.2                         # wall left around every USB-C opening (outer pocket takes the rest)
PORT_RECESS_MARGIN = 1.75               # pocket beyond the opening on each side, fits ~16 x 10.5 mm overmolds

FEET_D, FEET_DEPTH, FEET_INSET = 10.0, 1.0, 16.0

STD_M3 = [8, 10, 12, 16, 20, 25, 30, 35, 40, 45]


# ----------------------------------------------------------------------------
# helpers
# ----------------------------------------------------------------------------
def X(kx): return kx - 143.5
def Y(ky): return 104.0 - ky
# the left wall moves out to clear the overhanging DevKit
IN_X0 = min(PCB_X0 - CLR, DK_MOUTH_KX - USB_MOUTH_GAP)
IN_X1 = PCB_X1 + CLR
CX, CY = X((IN_X0 + IN_X1) / 2), Y((PCB_Y0 + PCB_Y1) / 2)
IN_W, IN_D = IN_X1 - IN_X0, (PCB_Y1 - PCB_Y0) + 2 * CLR
OUT_W, OUT_D = IN_W + 2 * WALL, IN_D + 2 * WALL


def rrect(w, d, r, z0, z1, cx=0.0, cy=0.0):
    return (cq.Workplane("XY").workplane(offset=z0).center(cx, cy)
            .rect(w, d).extrude(z1 - z0).edges("|Z").fillet(r))


def box(kx0, kx1, ky0, ky1, z0, z1):
    x0, x1 = sorted((X(kx0), X(kx1)))
    y0, y1 = sorted((Y(ky0), Y(ky1)))
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def cyl(kx, ky, d, z0, z1):
    return cq.Workplane("XY").workplane(offset=z0).center(X(kx), Y(ky)).circle(d / 2).extrude(z1 - z0)


# floor plane z_in(ky) = A + S*ky, through (front inner wall, FRONT_FLOOR),
# tangent-plus-0.5 mm to the battery
def _solve_plane():
    ky_f = PCB_Y1 + CLR
    D = BAT_R + 0.5
    lo, hi = 0.0, 1.0
    for _ in range(100):
        s = (lo + hi) / 2
        a = FRONT_FLOOR - s * ky_f
        dist = (BAT_CZ - (a + s * BAT_KY)) / math.sqrt(1 + s * s)
        lo, hi = (s, hi) if dist < D else (lo, s)
    s = hi
    return FRONT_FLOOR - s * ky_f, s


A, S = _solve_plane()
TILT = math.degrees(math.atan(S))
def z_in(ky): return A + S * ky
def z_out(ky): return z_in(ky) - FLOOR_T * math.sqrt(1 + S * S)


def slab_under(zfun, w, d, r, ztop, cx=0.0, cy=0.0):
    """Rounded-rect prism whose bottom follows the sloped plane zfun(ky)."""
    prism = rrect(w, d, r, -80, ztop, cx, cy)
    ky_back, ky_front = 104.0 - (cy + d / 2) - 5, 104.0 - (cy - d / 2) + 5
    pts = [(Y(ky_back), zfun(ky_back)), (Y(ky_front), zfun(ky_front)),
           (Y(ky_front), ztop + 1), (Y(ky_back), ztop + 1)]
    wedge = (cq.Workplane("YZ").workplane(offset=-200).polyline(pts).close().extrude(400))
    return prism.intersect(wedge)


# ----------------------------------------------------------------------------
# Part 1: bottom case
# ----------------------------------------------------------------------------
def bottom_case(variant):
    rim = PLATE_Z0
    outer = slab_under(z_out, OUT_W, OUT_D, OUT_R, rim, CX, CY)
    cavity = slab_under(z_in, IN_W, IN_D, IN_R, rim + 1, CX, CY)
    body = outer.cut(cavity)

    feats = []
    # PCB support bosses (top = PCB underside)
    for kx, ky in PCB_HOLES:
        feats.append(cyl(kx, ky, CASE_BOSS_D, -80, -PCB_T))
    # battery cradle: two saddles + end stops
    bx0, bx1 = BAT_X0, BAT_X0 + BAT_L
    for sx in (bx0 + 12, bx1 - 12):
        feats.append(box(sx - 1.5, sx + 1.5, PCB_Y0 - CLR, BAT_KY + 9, -80, BAT_CZ - 2))
    for ex in ((bx0 - 2, bx0), (bx1, bx1 + 2)):
        feats.append(box(ex[0], ex[1], PCB_Y0 - CLR, BAT_KY + 8, -80, BAT_CZ))
    # TP4056 pad
    feats.append(box(TP_X0 - 3, TP_X0 + TP_W + 3, PCB_Y0 - CLR, TP_KY0 + TP_L + 3, -80, TP_Z))

    f = feats[0]
    for x in feats[1:]:
        f = f.union(x)
    body = body.union(f.intersect(outer))

    # battery bore through saddles/stops
    bat = (cq.Workplane("YZ").workplane(offset=X(bx0) - 0.0)
           .center(Y(BAT_KY), BAT_CZ).circle(BAT_R + 0.2).extrude(BAT_L))
    body = body.cut(bat)

    # TP4056 locating pocket (+1.5 mm at the USB end) and 2 diagonal M2 clamp screws
    body = body.cut(box(TP_X0 - 0.3, TP_X0 + TP_W + 0.3,
                        PCB_Y0 - CLR - 1, TP_KY0 + TP_L + 0.3, TP_Z - TP_POCKET, TP_Z + 1))
    for kx, ky in ((TP_X0 - 1.2, TP_KY0 + 6), (TP_X0 + TP_W + 1.2, TP_KY0 + TP_L - 5)):
        body = body.cut(cyl(kx, ky, TP_SCREW_D[variant], TP_Z - TP_SCREW_DEPTH, TP_Z + 1))

    # corner screws: through hole + counterbore from below, pick standard length
    screws = []
    for kx, ky in PCB_HOLES:
        body = body.cut(cyl(kx, ky, CLEAR_D, -80, 10))
        zbot = max(z_out(ky - CB_D / 2), z_out(ky + CB_D / 2))
        ins_d, ins_depth = INSERT[variant]
        tip_max, tip_min = COVER_Z0 + ins_depth - 0.5, COVER_Z0 + 3.0
        for L in sorted(STD_M3, reverse=True):
            seat = tip_max - L
            if zbot + 3.0 <= seat <= -PCB_T - 2.0:
                break
        else:
            raise RuntimeError("no standard screw fits")
        seat = max(seat, zbot + 3.0)
        assert seat + L >= tip_min
        body = body.cut(cyl(kx, ky, CB_D, -80, seat))
        screws.append({"hole": (kx, ky), "length_mm": L, "head_seat_z": round(seat, 2)})

    # DevKit USB slot in left wall
    # DevKit port bay (left wall): one rounded slot over both ports, or a single port
    kys = [USB_KY] + ([UART_KY] if USB_UART_HOLE else [])
    bay_w = max(kys) - min(kys) + USB_SLOT[0]
    bay_c = (max(kys) + min(kys)) / 2
    slot = (cq.Workplane("YZ").workplane(offset=X(IN_X0) - WALL - 1)
            .center(Y(bay_c), USB_Z).rect(bay_w, USB_SLOT[1]).extrude(WALL + 2)
            .edges("|X").fillet(USB_SLOT[1] / 2 - 0.01))
    body = body.cut(slot)
    m_, rh = PORT_RECESS_MARGIN, USB_SLOT[1] + 2 * PORT_RECESS_MARGIN
    body = body.cut(box(IN_X0 - WALL - 1, IN_X0 - PORT_SKIN, bay_c - bay_w / 2 - m_, bay_c + bay_w / 2 + m_,
                        USB_Z - rh / 2, USB_Z + rh / 2).edges("|X").fillet(rh / 2 - 0.01))
    _chamfer = lambda b, sel: b.faces(sel[0]).edges(cq.selectors.BoxSelector(*sel[1])).chamfer(0.6)
    try:
        body = _chamfer(body, ("<X", ((X(IN_X0) - WALL - 0.1, Y(bay_c) - bay_w, USB_Z - 7),
                                      (X(IN_X0) - WALL + 0.1, Y(bay_c) + bay_w, USB_Z + 7))))
    except Exception as e:
        print("usb chamfer skipped:", e)

    # TP4056 USB-C (back wall)
    tp_cx = TP_X0 + TP_W / 2
    tslot = (box(tp_cx - TP_USB_SLOT[0] / 2, tp_cx + TP_USB_SLOT[0] / 2,
                 PCB_Y0 - CLR - WALL - 1, PCB_Y0 - CLR + 1,
                 TP_USB_Z - TP_USB_SLOT[1] / 2, TP_USB_Z + TP_USB_SLOT[1] / 2)
             .edges("|Y").fillet(TP_USB_SLOT[1] / 2 - 0.01))
    body = body.cut(tslot)
    th = TP_USB_SLOT[1] + 2 * PORT_RECESS_MARGIN
    body = body.cut(box(tp_cx - TP_USB_SLOT[0] / 2 - PORT_RECESS_MARGIN, tp_cx + TP_USB_SLOT[0] / 2 + PORT_RECESS_MARGIN,
                        PCB_Y0 - CLR - WALL - 1, PCB_Y0 - CLR - PORT_SKIN,
                        TP_USB_Z - th / 2, TP_USB_Z + th / 2).edges("|Y").fillet(th / 2 - 0.01))
    try:
        body = _chamfer(body, (">Y", ((X(tp_cx) - 10, Y(PCB_Y0 - CLR - WALL) - 0.1, TP_USB_Z - 7),
                                      (X(tp_cx) + 10, Y(PCB_Y0 - CLR - WALL) + 0.1, TP_USB_Z + 7))))
    except Exception as e:
        print("tp4056 chamfer skipped:", e)

    # mini toggle switch hole (left wall)
    body = body.cut(cq.Workplane("YZ").workplane(offset=X(IN_X0) - WALL - 1)
                    .center(Y(TOGGLE_KY), TOGGLE_Z).circle(TOGGLE_HOLE / 2).extrude(WALL + 2))

    # rubber-foot recesses, normal to the sloped bottom
    n = cq.Vector(0, S, 1).normalized()          # in model coords (Y = -ky)
    for kx, ky in ((PCB_X0 + FEET_INSET, PCB_Y0 + FEET_INSET), (PCB_X1 - FEET_INSET, PCB_Y0 + FEET_INSET),
                   (PCB_X0 + FEET_INSET, PCB_Y1 - FEET_INSET), (PCB_X1 - FEET_INSET, PCB_Y1 - FEET_INSET)):
        base = cq.Vector(X(kx), Y(ky), z_out(ky))
        pl = cq.Plane(origin=base - n * 1.0, xDir=(1, 0, 0), normal=n)
        body = body.cut(cq.Workplane(pl).circle(FEET_D / 2).extrude(1.0 + FEET_DEPTH))

    # soften the bottom perimeter
    try:
        solid = body.val()
        bot = [f for f in solid.Faces() if f.normalAt().z < -0.9 and f.Area() > 5000]
        try:
            body = cq.Workplane("XY").add(solid.fillet(1.5, bot[0].Edges()))
        except Exception:
            body = cq.Workplane("XY").add(solid.chamfer(1.0, None, bot[0].Edges()))
    except Exception as e:
        print("bottom edge break skipped:", e)
    return body, screws


# ----------------------------------------------------------------------------
# Part 2: plate
# ----------------------------------------------------------------------------
def plate(variant):
    p = rrect(OUT_W, OUT_D, OUT_R, PLATE_Z0, PLATE_TOP, CX, CY)
    r_cut = 0.3 if variant == "print" else 0.5     # small corner relief, laser/CNC friendly
    for ky in KEY_Y:
        for kx in KEY_X:
            p = p.cut(rrect(MX_CUT, MX_CUT, r_cut, PLATE_Z0 - 1, PLATE_TOP + 1, X(kx), Y(ky)))
    for kx, ky in ENC:
        p = p.cut(rrect(ENC_BODY + 1.5, ENC_BODY + 1.5, 1.0, PLATE_Z0 - 1, PLATE_TOP + 1, X(kx), Y(ky)))
    # display header slots (fit both the old 168.55/73.75 and fixed 168.0/74.0 footprints)
    p = p.cut(box(HDR_J2_X - 2.2, HDR_J2_X + 2.8, 83 - 18.5, 83 + 18.5, PLATE_Z0 - 1, PLATE_TOP + 1))
    p = p.cut(box(HDR_J4_X - 2.5, HDR_J4_X + 2.0, 83 - 6.0, 83 + 6.0, PLATE_Z0 - 1, PLATE_TOP + 1))
    for kx, ky in DISP_HOLES:
        p = p.cut(cyl(kx, ky, 8.0, PLATE_Z0 - 1, PLATE_TOP + 1))
    for kx, ky in PCB_HOLES:
        if variant == "print":
            p = p.union(cyl(kx, ky, 6.5, 0, PLATE_Z0 + 0.1))   # spacer bosses down to the PCB
        p = p.cut(cyl(kx, ky, CLEAR_D, -1, PLATE_TOP + 1))
    return p


def spacer():
    return (cq.Workplane("XY").circle(3.25).circle(CLEAR_D / 2).extrude(PLATE_Z0))


# ----------------------------------------------------------------------------
# Part 3: top cover
# ----------------------------------------------------------------------------
def top_cover(variant):
    under = COVER_TOP - SKIN
    c = rrect(OUT_W, OUT_D, OUT_R, COVER_Z0, COVER_TOP, CX, CY).edges(">Z").fillet(COVER_FILLET)
    c = c.cut(rrect(IN_W, IN_D, IN_R, COVER_Z0 - 1, under, CX, CY))

    # key well
    kx0, kx1 = KEY_X[0] - KEY_PITCH / 2 - KEY_MARGIN, KEY_X[-1] + KEY_PITCH / 2 + KEY_MARGIN
    ky0, ky1 = KEY_Y[0] - KEY_PITCH / 2 - KEY_MARGIN, KEY_Y[-1] + KEY_PITCH / 2 + KEY_MARGIN
    well_w, well_d = kx1 - kx0, ky1 - ky0
    wcx, wcy = X((kx0 + kx1) / 2), Y((ky0 + ky1) / 2)
    well_r = 1.5
    c = c.union(rrect(well_w + 2 * WELL_RIB, well_d + 2 * WELL_RIB, well_r + WELL_RIB, COVER_Z0, under + 0.1, wcx, wcy))

    # display locating rib (stops light bleed, centres the module)
    mx0, mx1 = DISP_C[0] - DISP_L / 2 - 0.4, DISP_C[0] + DISP_L / 2 + 0.4
    my0, my1 = DISP_C[1] - DISP_W / 2 - 0.4, DISP_C[1] + DISP_W / 2 + 0.4
    ring = box(mx0 - DISP_RIB, mx1 + DISP_RIB, my0 - DISP_RIB, my1 + DISP_RIB, DISP_TOP - 3.5, under + 0.1)
    ring = ring.cut(box(mx0, mx1, my0, my1, DISP_TOP - 5, under + 1))
    c = c.union(ring)

    # corner bosses
    ins_d, ins_depth = INSERT[variant]
    for kx, ky in PCB_HOLES:
        c = c.union(cyl(kx, ky, 7.0, COVER_Z0, under + 0.1))
    # keep everything out of the display module envelope
    c = c.cut(box(mx0, mx1, my0, my1, DISP_Z0 - 0.3, under))
    for kx, ky in PCB_HOLES:
        c = c.cut(cyl(kx, ky, ins_d, COVER_Z0 - 1, COVER_Z0 + ins_depth))

    # openings
    c = c.cut(rrect(well_w, well_d, well_r, COVER_Z0 - 1, COVER_TOP + 1, wcx, wcy))
    ww, wd = DISP_AA[0] + 2 * WINDOW_MARGIN, DISP_AA[1] + 2 * WINDOW_MARGIN
    win_r = 0.8 if variant == "print" else 1.0
    c = c.cut(rrect(ww, wd, win_r, under - 1, COVER_TOP + 1, X(DISP_AA_C[0]), Y(DISP_AA_C[1])))
    try:  # bevel the window edge
        c = c.faces(">Z").edges(cq.selectors.BoxSelector(
            (X(DISP_AA_C[0]) - ww / 2 - 0.1, Y(DISP_AA_C[1]) - wd / 2 - 0.1, COVER_TOP - 0.1),
            (X(DISP_AA_C[0]) + ww / 2 + 0.1, Y(DISP_AA_C[1]) + wd / 2 + 0.1, COVER_TOP + 0.1))).chamfer(1.0)
    except Exception as e:
        print("window chamfer skipped:", e)
    for kx, ky in ENC:
        c = c.cut(cyl(kx, ky, SHAFT_HOLE, under - 1, COVER_TOP + 1))
        c = c.cut(cyl(kx, ky, KNOB_RING_D, COVER_TOP - KNOB_RING_DEPTH, COVER_TOP + 1))
    return c


# ----------------------------------------------------------------------------
# Reference parts (preview only, not for manufacturing)
# ----------------------------------------------------------------------------
def reference_parts():
    ref = {}
    ref["pcb"] = rrect(PCB_X1 - PCB_X0, PCB_Y1 - PCB_Y0, PCB_R, -PCB_T, 0,
                       X((PCB_X0 + PCB_X1) / 2), Y((PCB_Y0 + PCB_Y1) / 2))
    ref["display_pcb"] = box(DISP_C[0] - DISP_L / 2, DISP_C[0] + DISP_L / 2,
                             DISP_C[1] - DISP_W / 2, DISP_C[1] + DISP_W / 2, DISP_Z0, DISP_Z0 + 1.6)
    ref["display_glass"] = box(DISP_C[0] - 84.96 / 2, DISP_C[0] + 84.96 / 2, 83 - 27.75, 83 + 27.75,
                               DISP_Z0 + 1.6, DISP_TOP)
    ref["display_aa"] = box(DISP_AA_C[0] - DISP_AA[0] / 2, DISP_AA_C[0] + DISP_AA[0] / 2,
                            83 - DISP_AA[1] / 2, 83 + DISP_AA[1] / 2, DISP_TOP, DISP_TOP + 0.05)
    keys = None
    for ky in KEY_Y:
        for kx in KEY_X:
            sw = rrect(15.6, 15.6, 1.0, PLATE_TOP - 0.01, PLATE_TOP + 6.6, X(kx), Y(ky))
            cap = (cq.Workplane("XY").workplane(offset=PLATE_TOP + 6.9).center(X(kx), Y(ky))
                   .rect(18.0, 18.0).workplane(offset=8.5).rect(12.5, 13.5).loft()
                   .edges("|Z or (not |X and not |Y)").fillet(0.8))
            k = sw.union(cap)
            keys = k if keys is None else keys.union(k)
    ref["keys"] = keys
    knobs = None
    for kx, ky in ENC:
        k = cyl(kx, ky, KNOB_D, COVER_TOP + 0.5, COVER_TOP + 15.5).faces(">Z").edges().fillet(1.0)
        knobs = k if knobs is None else knobs.union(k)
    ref["knobs"] = knobs
    ref["battery"] = (cq.Workplane("YZ").workplane(offset=X(BAT_X0 + 2))
                      .center(Y(BAT_KY), BAT_CZ).circle(BAT_R - 0.1).extrude(70.2))
    tp = box(TP_X0, TP_X0 + TP_W, TP_KY0, TP_KY0 + TP_L, TP_PCB_TOP - 1.6, TP_PCB_TOP)
    tp = tp.union(box(TP_X0 + TP_W / 2 - 4.5, TP_X0 + TP_W / 2 + 4.5, TP_KY0 - TP_USB_OVERHANG, TP_KY0 + 7.0,
                      TP_PCB_TOP, TP_PCB_TOP + TP_USB_H))
    ref["tp4056"] = tp
    tw, th, td = TOGGLE_BODY
    tg = box(IN_X0, IN_X0 + td, TOGGLE_KY - tw / 2, TOGGLE_KY + tw / 2, TOGGLE_Z - th / 2, TOGGLE_Z + th / 2)
    tg = tg.union(cq.Workplane("YZ").workplane(offset=X(IN_X0) - WALL - 6).center(Y(TOGGLE_KY), TOGGLE_Z)
                  .circle(3.17).extrude(WALL + 6 + 0.01))                       # bushing
    tg = tg.union(cq.Workplane("YZ").workplane(offset=X(IN_X0) - WALL - 6 - 10).center(Y(TOGGLE_KY), TOGGLE_Z)
                  .circle(1.5).extrude(10))                                     # lever
    ref["toggle"] = tg
    esp = box(dk_kx(62.87), DK_EDGE_KX, dk_ky(0), dk_ky(25.4), ESP_PCB_BOT, ESP_PCB_BOT + 1.6)
    esp = esp.union(box(dk_kx(62.87 - 25.5), dk_kx(69.15), dk_ky(12.75 - 9), dk_ky(12.75 + 9),
                        ESP_PCB_BOT - 3.1, ESP_PCB_BOT))                      # WROOM-1 module
    for x0, x1 in ((2.3, 9.7), (15.7, 23.1)):                                 # USB-C receptacles
        esp = esp.union(box(DK_MOUTH_KX, dk_kx(5.8), dk_ky(x0), dk_ky(x1), ESP_PCB_BOT - USBC_H, ESP_PCB_BOT))
    ref["esp32"] = esp
    return ref


# ----------------------------------------------------------------------------
def checks():
    out = {}
    out["tilt_deg"] = round(TILT, 1)
    out["inner_floor_back"] = round(z_in(PCB_Y0 - CLR), 2)
    out["inner_floor_front"] = round(z_in(PCB_Y1 + CLR), 2)
    out["height_back_mm"] = round(COVER_TOP - z_out(PCB_Y0 - CLR - WALL), 1)
    out["height_front_mm"] = round(COVER_TOP - z_out(PCB_Y1 + CLR + WALL), 1)
    out["footprint_mm"] = (round(OUT_W, 2), round(OUT_D, 2))
    out["esp_clearance_to_floor"] = round(ESP_PCB_BOT - USBC_H - z_in(dk_ky(0)), 2)
    out["usb_port"] = {"ky": round(USB_KY, 2), "z_centre": round(USB_Z, 2), "mouth_to_inner_wall": USB_MOUTH_GAP,
                       "devkit_overhang_past_pcb": round(PCB_X0 - DK_EDGE_KX, 2)}
    keycap_top_edge = KEY_Y[0] - 9.0
    out["display_to_keycap_gap"] = round(keycap_top_edge - (DISP_C[1] + DISP_W / 2), 2)
    out["well_wall_thickness"] = round((KEY_Y[0] - KEY_PITCH / 2 - KEY_MARGIN) - (DISP_C[1] + DISP_W / 2 + 0.4), 2)
    out["encoder_shaft_needed_mm"] = round(COVER_TOP + 0.5 + 10, 1)
    assert out["esp_clearance_to_floor"] > 0.5, out
    assert out["well_wall_thickness"] > 1.0, out
    return out


def export_all():
    os.makedirs(OUT_DIR, exist_ok=True)
    info = {"checks": checks()}
    for variant in ("print", "cnc"):
        d = os.path.join(OUT_DIR, variant)
        os.makedirs(d, exist_ok=True)
        case, screws = bottom_case(variant)
        parts = {"1_bottom_case": case, "2_plate": plate(variant), "3_top_cover": top_cover(variant)}
        if variant == "cnc":
            parts["4_corner_spacer_x4"] = spacer()
        info[f"screws_{variant}"] = screws
        for name, wp in parts.items():
            cq.exporters.export(wp, os.path.join(d, f"{name}.step"))
            cq.exporters.export(wp, os.path.join(d, f"{name}.stl"), tolerance=0.02, angularTolerance=0.1)
        if variant == "print":
            assy = cq.Assembly(name="StreamdeckV2")
            colors = {"1_bottom_case": (0.13, 0.13, 0.15), "2_plate": (0.55, 0.57, 0.6), "3_top_cover": (0.16, 0.16, 0.18)}
            for name, wp in parts.items():
                assy.add(wp, name=name, color=cq.Color(*colors[name], 1))
            ref_col = {"pcb": (0.1, 0.45, 0.25), "display_pcb": (0.75, 0.1, 0.1), "display_glass": (0.05, 0.05, 0.06),
                       "display_aa": (0.15, 0.3, 0.55), "keys": (0.2, 0.6, 0.9), "knobs": (0.8, 0.8, 0.82),
                       "battery": (0.2, 0.5, 0.2), "tp4056": (0.1, 0.3, 0.8), "toggle": (0.8, 0.8, 0.82), "esp32": (0.1, 0.1, 0.1)}
            for name, wp in reference_parts().items():
                assy.add(wp, name="ref_" + name, color=cq.Color(*ref_col[name], 1))
            assy.save(os.path.join(OUT_DIR, "assembly_preview.step"))
            assy.save(os.path.join(OUT_DIR, "assembly_preview.glb"))
    with open(os.path.join(OUT_DIR, "build_info.json"), "w") as f:
        json.dump(info, f, indent=2)
    print(json.dumps(info, indent=2))


if __name__ == "__main__":
    export_all()
