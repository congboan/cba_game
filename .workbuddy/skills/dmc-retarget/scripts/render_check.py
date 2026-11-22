"""Side-by-side visual check: source motion vs retargeted rig.

Run:  blender -b --python render_check.py -- [<source_anim.glb> <target.fbx> <character.glb>]

Writes renders/CMP_<t>.png with three panels:

    [ source clip on its own mesh | source rig on the CHARACTER mesh (GT) | retarget ]

The middle panel is the only apples-to-apples comparison: the clip GLB ships a
low-detail proxy mesh, so comparing it directly against the character mesh mostly
shows missing shoulder pads, not skinning error. Caveat: the GT head is not valid -
its __skin1_*/__skin2_* cluster hangs off __part1_root, which the motion never
drives - so judge the head on the left/right panels only.

Time is sampled with subframes so both clips are compared at the same instant.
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
OUT = f"{BASE}/renders"
TIMES = [0.35, 0.70, 1.05]
os.makedirs(OUT, exist_ok=True)


def setup(scale, z, transparent=False):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x, sc.render.resolution_y = 480, 640
    sc.render.film_transparent = transparent
    sc.render.image_settings.file_format = 'PNG'
    sc.display.shading.light = 'FLAT' if transparent else 'STUDIO'
    sc.display.shading.color_type = 'SINGLE'
    sc.display.shading.single_color = (1, 1, 1) if transparent else (0.55, 0.55, 0.58)
    cd = bpy.data.cameras.new("C")
    cd.type = 'ORTHO'
    cd.ortho_scale = scale
    cam = bpy.data.objects.new("C", cd)
    bpy.context.collection.objects.link(cam)
    cam.location = Vector((0, -6, z))
    cam.rotation_euler = (math.radians(90), 0, 0)
    sc.camera = cam
    return cam


def shot(path, frame, sub):
    sc = bpy.context.scene
    sc.frame_set(int(frame), subframe=sub)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def load(p):
    i = bpy.data.images.load(p)
    w, h = i.size
    a = np.array(i.pixels[:], dtype=np.float32).reshape(h, w, 4)
    bpy.data.images.remove(i)
    return a


def sheet(paths, out, gap=6):
    ts = [load(p) for p in paths]
    h, w, _ = ts[0].shape
    W = w * len(ts) + gap * (len(ts) - 1)
    c = np.ones((h, W, 4), dtype=np.float32)
    c[..., :3] = 0.10
    x = 0
    for t in ts:
        c[:, x:x + w] = t
        x += w + gap
    i = bpy.data.images.new("sheet_out", width=W, height=h, alpha=True)
    i.pixels = c.ravel().tolist()
    # image.save() inherits the scene's image_settings; setup() leaves them on RGB,
    # which makes writing a 4-channel composite fail with "Could not open file"
    sc = bpy.context.scene
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    i.filepath_raw = out
    i.file_format = 'PNG'
    i.save()
    bpy.data.images.remove(i)
    print("sheet ->", out)


# ---------------- source
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=SRC)
for o in list(bpy.data.objects):
    if o.type == 'MESH' and o.name.startswith("Icosphere"):
        bpy.data.objects.remove(o, do_unlink=True)
sc = bpy.context.scene
src_fps = float(sc.render.fps)
setup(2.2, 1.0)
for t in TIMES:
    shot(f"{OUT}/SRC_{int(t*1000):04d}.png", t * src_fps, (t * src_fps) % 1.0)
setup(0.85, 1.25)
for t in TIMES:
    shot(f"{OUT}/SRC_arm_{int(t*1000):04d}.png", t * src_fps, (t * src_fps) % 1.0)

# ---------------- target
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=FBX)
sc = bpy.context.scene
tgt_fps = float(sc.render.fps)
t0 = 1.0
setup(2.2, 1.0)
for t in TIMES:
    k = int(t * 1000)
    fr = t0 + t * tgt_fps
    shot(f"{OUT}/CUR_{k:04d}.png", fr, fr % 1.0)
setup(0.85, 1.25)
for t in TIMES:
    k = int(t * 1000)
    fr = t0 + t * tgt_fps
    shot(f"{OUT}/CUR_arm_{k:04d}.png", fr, fr % 1.0)

# ---------------- ground truth: source rig driving the character mesh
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
gt_fps = float(sc.render.fps)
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


def pose_gt(frame, sub):
    sc.frame_set(int(frame), subframe=sub)
    for n in _order:
        armN.pose.bones[n].matrix = anim.pose.bones[n].matrix.copy()
        bpy.context.view_layer.update()


setup(2.2, 1.0)
for t in TIMES:
    pose_gt(t * gt_fps, (t * gt_fps) % 1.0)
    sc.render.filepath = f"{OUT}/GT_{int(t*1000):04d}.png"
    bpy.ops.render.render(write_still=True)
setup(0.85, 1.25)
for t in TIMES:
    pose_gt(t * gt_fps, (t * gt_fps) % 1.0)
    sc.render.filepath = f"{OUT}/GT_arm_{int(t*1000):04d}.png"
    bpy.ops.render.render(write_still=True)

for t in TIMES:
    k = int(t * 1000)
    sheet([f"{OUT}/SRC_{k:04d}.png", f"{OUT}/GT_{k:04d}.png", f"{OUT}/CUR_{k:04d}.png"],
          f"{OUT}/CMP_{k:04d}.png")
    sheet([f"{OUT}/SRC_arm_{k:04d}.png", f"{OUT}/GT_arm_{k:04d}.png", f"{OUT}/CUR_arm_{k:04d}.png"],
          f"{OUT}/CMP_arm_{k:04d}.png")
print("DONE_RENDER_CHECK")
