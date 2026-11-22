"""Are the Mannequin twist bones actually ON the forearm axis?

Run: blender -b --python probe_axis.py -- [<blend>]

Rolling a bone about a line through its own head is only a pure "roll of the
limb" if that head sits on the limb axis. Any perpendicular offset turns the
roll into roll+translation, which shears the skin instead of twisting it.
"""
import bpy
import sys
import os
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
BLEND = argv[0] if argv else f"{BASE}/Nero_Mannequin.blend"

bpy.ops.wm.open_mainfile(filepath=BLEND)
arm = bpy.data.objects["Armature"]
B = arm.data.bones
print(f"{'bone':26s} {'parent':22s} {'length(mm)':>10s} {'off-axis(mm)':>12s} {'off/forearm':>12s}")
for s in ("l", "r"):
    el = B[f"lowerarm_{s}"].head_local
    wr = B[f"hand_{s}"].head_local
    axis = wr - el
    L = axis.length
    axis.normalize()
    for name in (f"lowerarm_twist_01_{s}", f"lowerarm_twist_02_{s}", f"hand_{s}"):
        b = B[name]
        d = b.head_local - el
        perp = (d - axis * d.dot(axis)).length
        print(f"{name:26s} {(b.parent.name if b.parent else '-'):22s} {b.length*1000:10.1f} "
              f"{perp*1000:12.1f} {perp/L:12.3f}   head_t={(d.dot(axis)/L):.3f}")
    # how far along the forearm does each twist bone's TAIL sit?
    for name in (f"lowerarm_twist_01_{s}", f"lowerarm_twist_02_{s}"):
        b = B[name]
        d = b.tail_local - el
        print(f"    {name} tail: t={d.dot(axis)/L:.3f} perp={(d - axis*d.dot(axis)).length*1000:.1f}mm")
print("DONE")
