"""Tight wrist close-up: ground truth vs the current build.

Run: blender -b --python render_wrist.py -- [<source_anim.glb> <target.fbx> <character.glb> [<out_prefix>]]

Both rigs are rendered from the SAME three directions centred on the wrist, so
any difference is skinning, not camera. Source clips are proxy meshes, so the GT
panel (source rig driving the character mesh) is the one to compare against.
"""
import bpy
import math
import sys
import os
import numpy as np
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
# Working directory for ReExtractor output. Override with DMC5_BUILD_DIR so the
# script is not pinned to one machine's absolute path.
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
SRC = argv[0] if argv else f"{BASE}/pl0000_br.motlist.mot6.glb"
FBX = argv[1] if argv else f"{BASE}/Nero_BR_Reload.fbx"
CHAR = argv[2] if len(argv) > 2 else f"{BASE}/Nero.glb"
PREFIX = argv[3] if len(argv) > 3 else "W"
OUT = f"{BASE}/renders"
T = 0.70
SIDE = "r"          # the bare demon hand - the one the crease shows on
os.makedirs(OUT, exist_ok=True)

VIEWS = [
    ("front", Vector((0, -1, 0))),
    ("side", Vector((1, 0, 0))),
    ("top", Vector((0, 0, 1))),
]


def setup():
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = sc.render.resolution_y = 460
    sc.render.film_transparent = False
    sc.render.image_settings.file_format = 'PNG'
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'SINGLE'
    sc.display.shading.single_color = (0.55, 0.55, 0.58)
    cd = bpy.data.cameras.new("C")
    cd.type = 'ORTHO'
    cd.ortho_scale = 0.34
    cam = bpy.data.objects.new("C", cd)
    bpy.context.collection.objects.link(cam)
    sc.camera = cam
    return cam


def aim(cam, centre, direction):
    d = direction.normalized()
    cam.location = centre - d * 3.0
    cam.rotation_euler = (-d).to_track_quat('Z', 'Y').to_euler()


def shoot(cam, centre, tag):
    for name, d in VIEWS:
        aim(cam, centre, d)
        bpy.context.scene.render.filepath = f"{OUT}/{PREFIX}_{tag}_{name}.png"
        bpy.ops.render.render(write_still=True)


def load(p):
    i = bpy.data.images.load(p)
    w, h = i.size
    a = np.array(i.pixels[:], dtype=np.float32).reshape(h, w, 4)
    bpy.data.images.remove(i)
    return a


def sheet(rows, out, gap=6):
    ts = [[load(p) for p in r] for r in rows]
    h, w, _ = ts[0][0].shape
    W = w * len(ts[0]) + gap * (len(ts[0]) - 1)
    H = h * len(ts) + gap * (len(ts) - 1)
    c = np.ones((H, W, 4), dtype=np.float32)
    c[..., :3] = 0.10
    for ri, row in enumerate(ts):
        x = 0
        for t in row:
            # numpy row 0 is the BOTTOM of a Blender image
            c[H - (ri + 1) * h - ri * gap: H - ri * h - ri * gap, x:x + w] = t
            x += w + gap
    sc = bpy.context.scene
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    i = bpy.data.images.new("sheet", width=W, height=H, alpha=True)
    i.pixels = c.ravel().tolist()
    i.filepath_raw = out
    i.file_format = 'PNG'
    i.save()
    bpy.data.images.remove(i)
    print("sheet ->", out)


# ------------------------------------------------------------ target
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=FBX)
ta = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
sc = bpy.context.scene
t0 = int(round(ta.animation_data.action.frame_range[0]))
fr = t0 + T * sc.render.fps
sc.frame_set(int(fr), subframe=fr - int(fr))
wrist = ta.pose.bones[f"hand_{SIDE}"].matrix.translation.copy()
elbow = ta.pose.bones[f"lowerarm_{SIDE}"].matrix.translation.copy()
print(f"target wrist {wrist} elbow {elbow}  forearm len={(wrist-elbow).length:.3f}")
cam = setup()
shoot(cam, wrist, "cur")

# ------------------------------------------------------------ ground truth
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=CHAR)
armN = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
_before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=SRC)
anim = next(o for o in bpy.data.objects if o not in _before and o.type == 'ARMATURE')
for o in list(bpy.data.objects):
    if o.type == 'MESH' and o.name.startswith("Icosphere"):
        bpy.data.objects.remove(o, do_unlink=True)
sc = bpy.context.scene
_drv = set()
for _l in anim.animation_data.action.layers:
    for _s in _l.strips:
        for _cb in getattr(_s, "channelbags", []):
            for _fc in _cb.fcurves:
                if 'pose.bones["' in _fc.data_path:
                    _drv.add(_fc.data_path.split('"')[1])


def _depth(b):
    d, p = 0, b.parent
    while p is not None:
        d += 1
        p = p.parent
    return d


_order = sorted((n for n in _drv if n in armN.data.bones), key=lambda n: _depth(armN.data.bones[n]))
gt_fps = float(sc.render.fps)
fr = T * gt_fps
sc.frame_set(int(fr), subframe=fr - int(fr))
for n in _order:
    armN.pose.bones[n].matrix = anim.pose.bones[n].matrix.copy()
    bpy.context.view_layer.update()
gwrist = armN.pose.bones[f"R_Hand"].matrix.translation.copy()
print(f"gt wrist {gwrist}  delta from target {(gwrist-wrist).length*100:.2f} cm")
cam = setup()
shoot(cam, gwrist, "gt")

sheet([[f"{OUT}/{PREFIX}_gt_{n}.png" for n, _ in VIEWS],
       [f"{OUT}/{PREFIX}_cur_{n}.png" for n, _ in VIEWS]],
      f"{OUT}/{PREFIX}_sheet.png")
print("DONE_RENDER_WRIST")
