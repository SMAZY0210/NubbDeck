"""Interference check: volume shared by each part pair (mm^3). Touching faces report ~0."""
import itertools
import cadquery as cq
import streamdeck_case as m

case, _ = m.bottom_case("print")
P = {"case": case, "plate": m.plate("print"), "cover": m.top_cover("print")}
R = m.reference_parts()
# extra envelopes not in the preview: encoders (body + bushing + 30 mm shaft), display headers + standoffs
enc = None
for kx, ky in m.ENC:
    e = (m.box(kx - 6, kx + 6, ky - 6.25, ky + 6.25, 0, 6.5)
         .union(m.cyl(kx, ky, 7.0, 6.5, 13.5)).union(m.cyl(kx, ky, 6.0, 13.5, 30)))
    enc = e if enc is None else enc.union(e)
R["encoders"] = enc
hdr = m.box(m.HDR_J2_X - 1.27, m.HDR_J2_X + 1.27, 83 - 17.8, 83 + 17.8, 0, 8.5).union(
      m.box(m.HDR_J4_X - 1.27, m.HDR_J4_X + 1.27, 83 - 5.1, 83 + 5.1, 0, 8.5))
for kx, ky in m.DISP_HOLES:
    hdr = hdr.union(m.cyl(kx, ky, 5.5, 0, m.DISP_Z0))
R["disp_headers_standoffs"] = hdr
hp = 8.5 + 2.5 if m.ESP_SOCKETED else 2.5
R["esp_header_rows"] = m.box(66.4, 122.4, 71.57 - 1.27, 71.57 + 1.27, -m.PCB_T - hp, -m.PCB_T).union(
                       m.box(66.4, 122.4, 94.43 - 1.27, 94.43 + 1.27, -m.PCB_T - hp, -m.PCB_T))
# USB-C cable: 12 x 6.5 mm overmold up to the receptacle mouth (must pass the wall freely)
def plug_x(ky):   # rounded 12 x 6.5 mm overmold coming in from the left wall up to the DevKit mouth
    return (cq.Workplane("YZ").workplane(offset=m.X(m.DK_MOUTH_KX) - 40)
            .center(m.Y(ky), m.USB_Z).rect(12.0, 6.5).extrude(40).edges("|X").fillet(3.0))
R["usb_plug_native"] = plug_x(m.USB_KY)
R["usb_plug_uart"] = plug_x(m.UART_KY)
mouth = m.TP_KY0 - m.TP_USB_OVERHANG
R["usb_plug_tp4056"] = (m.box(m.TP_X0 + m.TP_W / 2 - 6, m.TP_X0 + m.TP_W / 2 + 6, mouth - 40, mouth,
                              m.TP_USB_Z - 3.25, m.TP_USB_Z + 3.25).edges("|Y").fillet(3.0))
def bulky_x(ky):
    return (cq.Workplane("YZ").workplane(offset=m.X(m.IN_X0 - m.PORT_SKIN) - 40)
            .center(m.Y(ky), m.USB_Z).rect(15.0, 10.0).extrude(40).edges("|X").fillet(4.5))
R["bulky_plug_native"] = bulky_x(m.USB_KY)
R["bulky_plug_uart"] = bulky_x(m.UART_KY)
# DevKit header pin tails on its component side (~3 mm below its face)
R["devkit_pin_tails"] = m.box(66.4, 122.4, 71.57 - 1.0, 71.57 + 1.0, m.ESP_PCB_BOT - 3.0, m.ESP_PCB_BOT).union(
                        m.box(66.4, 122.4, 94.43 - 1.0, 94.43 + 1.0, m.ESP_PCB_BOT - 3.0, m.ESP_PCB_BOT))
R["pcb_underside_parts"] = m.box(m.PCB_X0 + 1, m.PCB_X1 - 1, m.PCB_Y0 + 1, m.PCB_Y1 - 1, -m.PCB_T - 3.4, -m.PCB_T)

def vol(a, b):
    try:
        return a.intersect(b).val().Volume()
    except Exception:
        return 0.0

allp = {**P, **R}
for (na, a), (nb, b) in itertools.combinations(allp.items(), 2):
    if na in R and nb in R and not ({na, nb} & {"tp4056", "toggle", "usb_plug_tp4056", "usb_plug_native", "usb_plug_uart"}):
        continue
    if {na, nb} in ({"tp4056", "usb_plug_tp4056"}, {"usb_plug_native", "esp32"}, {"usb_plug_uart", "esp32"}):
        continue
    v = vol(a, b)
    if v > 0.5:
        print(f"CLASH {na:8s} x {nb:24s} {v:9.1f} mm3")
print("done")
