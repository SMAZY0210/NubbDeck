"""Pack parts + reference components into a light GLB for the web viewer (Y-up, metres->mm kept)."""
import os, tempfile
import cadquery as cq, trimesh, numpy as np
import streamdeck_case as m

COL = {"1_bottom_case": (40, 41, 46), "2_plate": (150, 154, 160), "3_top_cover": (48, 49, 54),
       "pcb": (22, 92, 58), "display_pcb": (178, 30, 34), "display_glass": (14, 14, 16), "display_aa": (30, 58, 96),
       "keys": (64, 160, 220), "knobs": (205, 207, 212), "battery": (52, 120, 70), "tp4056": (30, 70, 160), "toggle": (200, 202, 208), "esp32": (20, 20, 22)}

def mesh(wp, name):
    with tempfile.NamedTemporaryFile(suffix=".stl", delete=False) as f:
        cq.exporters.export(wp, f.name, tolerance=0.05, angularTolerance=0.2)
        t = trimesh.load(f.name)
    os.unlink(f.name)
    c = COL[name]
    metal = name in ("2_plate", "knobs")
    t.visual = trimesh.visual.TextureVisuals(material=trimesh.visual.material.PBRMaterial(
        baseColorFactor=[(c[0]/255)**2.2, (c[1]/255)**2.2, (c[2]/255)**2.2, 1.0], metallicFactor=0.85 if metal else 0.05,
        roughnessFactor=0.35 if metal else 0.6, name=name))
    t.apply_transform(trimesh.transformations.rotation_matrix(-np.pi/2, [1, 0, 0]))  # Z-up -> Y-up
    return t

case, _ = m.bottom_case("print")
parts = {"1_bottom_case": case, "2_plate": m.plate("print"), "3_top_cover": m.top_cover("print")}
parts.update(m.reference_parts())
sc = trimesh.Scene()
for k, wp in parts.items():
    sc.add_geometry(mesh(wp, k), node_name=k, geom_name=k)
sc.export(os.path.join(m.OUT_DIR, "streamdeck_v2.glb"))
print(os.path.getsize(os.path.join(m.OUT_DIR, "streamdeck_v2.glb")))
