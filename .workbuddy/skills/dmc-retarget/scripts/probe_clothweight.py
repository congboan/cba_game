"""Which cloth bones actually carry weight on this build?

Run: blender -b --python probe_clothweight.py -- <role>

A cloth chain whose _start/_end nodes are empty is expected (they are markers),
but if no bone in the chain holds weight the coat is still glued to the spine and
a cloth solver has nothing to grab.
"""
import bpy
import sys
import json
import os
import re

BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROLE = argv[0] if argv else "Dante"

data = json.load(open(f"{BASE}/mannequin_bones.json", encoding="utf-8"))
cloth = (data.get("cloth_by_role", {}).get(ROLE) or {}).get("bones") \
    or data.get("cloth_bones", [])
cloth = set(cloth)

bpy.ops.wm.open_mainfile(filepath=f"{BASE}/{ROLE}_Mannequin.blend")
mesh = next(o for o in bpy.data.objects if o.type == 'MESH')
gn = {vg.index: vg.name for vg in mesh.vertex_groups}

mass = {}
for v in mesh.data.vertices:
    for g in v.groups:
        if g.weight <= 1e-6:
            continue
        n = gn.get(g.group)
        if n in cloth:
            mass[n] = mass.get(n, 0.0) + g.weight

print(f"{ROLE}: cloth bones in list={len(cloth)}  carrying weight={len(mass)}")
print(f"total cloth weight mass = {sum(mass.values()):.0f}")
for n, w in sorted(mass.items(), key=lambda kv: -kv[1])[:20]:
    print(f"   {n:34s} {w:8.1f}")
empty = sorted(cloth - set(mass))
print(f"cloth bones with NO weight ({len(empty)}): {empty[:20]}")
print("DONE")
