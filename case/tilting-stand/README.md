# StreamdeckV2 enclosure

Based on the "Smashing Rottis" concept: a base that holds the battery, a deck hinged on its front edge, and a kickstand strut that drops into notches.

- **Top part (deck):** `1_front_plate`, `2_middle_plate` and `3_back_plate`. Holds the PCB, switches, encoders and display.
- **Bottom part (base):** `4_base_tray`, `5_base_lid` and `6_strut`. Holds the 21700, the TP4056 and the toggle switch. USB-C and the switch are on the back wall.

Tilt angles: **0°** (deck flat on the base, strut folded into the base) and **30 / 45 / 60 / 90°** (strut tip in one of the four notches under the deck).

Rebuild after editing parameters:

    "C:\Program Files\FreeCAD 1.1\bin\freecadcmd.exe" streamdeck_enclosure.py
    "C:\Program Files\FreeCAD 1.1\bin\freecadcmd.exe" check_fit.py

## Battery wiring (inside the hinge)
1. From the battery, TP4056 and toggle in the tray, the wires go through a window in the front wall into the **knuckle tower**.
2. They run up the tower to the hinge axis, then along the axis out of the knuckle's end.
3. They pass straight into a pocket in the deck back plate, through a 5 mm hole, and on to J_CHG1 / J_BAT1.

The wires sit on the hinge axis, so tilting only twists them a little. Nothing shows outside at any angle, and nothing gets pinched. The bore is 5 mm, which fits 4-5 thin (26-28 AWG) silicone wires. Thread the bare wires first, then crimp the JST-PH pins.

## Printing (no supports needed)
| Part | Orientation | Notes |
|---|---|---|
| 1_front_plate | top face down | |
| 2_middle_plate | flat plate side down | 14 mm bridges over the encoder pockets |
| 3_back_plate | floor down | notches and hinge pocket are 13-14 mm bridges |
| 4_base_tray | floor down | ears and knuckle have 45° undersides |
| 5_base_lid | top face down | |
| 6_strut | on its side (pivot hole vertical) | |

The remaining overhangs are short bridges and small hole tops only.

## Hardware
- Deck: 4x M3x14 from below into 4x M3 heat-set inserts in the front-plate posts.
- Hinge: 2x M3 heat-set inserts in the deck sides on the hinge axis, plus 2x M3x10 button-head screws through the ears.
- Strut pivot: 1x M3x25 screw + nut (or a 3 mm rod) through the trough walls.
- Lid: 4x M3x8 countersunk self-tapping screws.
- Display: 4x M2.5 self-tapping screws.

## Sizes
- Deck 162 x 117 x 34.6 mm, base 173 x 110 x 26.6 mm; 61.2 mm tall when flat.
- Notches are 17.7 / 46.6 / 65.4 / 82.3 mm behind the hinge, for 90 / 60 / 45 / 30°.
- At 90° the combined centre of gravity stays about 12 mm inside the base footprint (rough weights for the PCB and cell).

## To verify before printing
- **TP4056 output:** a bare TP4056 outputs battery voltage (3.0-4.2 V), not 5 V. If J_CHG1 feeds +5V, add a 5 V boost module after the switch.
- **Display:** module height and window position (`DISP_PCB_Z`, `DISP_THICK`, `DISP_OFF`).
- **Charger and switch:** TP4056 board size (`TP_W`, `TP_L`) and toggle hole (`TOG_HOLE`, 6.3 mm for an M6 bushing).
- **Cell bay:** 76 mm between end stops, which fits protected cells. Pad bare cells with foam.
