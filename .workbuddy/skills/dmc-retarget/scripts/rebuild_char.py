import bpy
import bmesh
import json
import math
import os
import re
from mathutils import Vector, Matrix

# Working directory for ReExtractor output. Override with DMC5_BUILD_DIR so the
# script is not pinned to one machine's absolute path.
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
CHAR = bpy.app.driver_namespace.get("char") if False else None
import sys
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
NAME = argv[0] if argv else "Nero"

# A/B switches, kept as env vars so both variants can be produced without editing
# code back and forth. TAG only changes the output filenames.
# TWIST=1 turns the forearm twist redistribution back on - REJECTED, see the
# measurement block above TWIST_SPLIT.
TWIST_ON = os.environ.get("TWIST", "0") == "1"
TAG = os.environ.get("TAG", "")

# ORIENT=uefn: take bone orientation from the UEFN skeleton instead of the DMC
# source. Along with it the FBX export switches to primary_bone_axis=X /
# secondary_bone_axis=Z, which is what the import side uses - without the
# symmetric pair the round trip silently rewrites roll (measured: a uniform
# 120 deg offset that no bone-direction check can see).
ORIENT = os.environ.get("ORIENT", "dmc")
UEFN_FBX = os.environ.get(
    "UEFN_FBX", r"E:\Unreal Projects\cba_game\SKM_UEFN_Mannequin.FBX")
# Dump of every bone's matrix_local right before export. retarget_char.py reads
# the same numbers as its target rest, so comparing this against the UE
# reference pose is the only way to prove both sides agree on roll.
REST_DUMP = os.environ.get("REST_DUMP", "")

GLB = f"{BASE}/{NAME}.glb"
OUT_BLEND = f"{BASE}/{NAME}_Mannequin{TAG}.blend"
OUT_FBX = f"{BASE}/{NAME}_Mannequin{TAG}.fbx"
MANNEQUIN = json.load(open(f"{BASE}/mannequin_bones.json", encoding="utf-8"))
# Cloth chains are appended after the Mannequin core. They exist so a cloth solver
# (Chaos Cloth / AnimDynamics) has a bendable kinematic base; no motion clip drives
# them, so they sit at ref pose and are driven by physics instead.
# Per-role lists: Dante's coat chains are almost entirely disjoint from Nero's, so
# reusing one list for the other leaves most of the coat unpinned. Nero also keeps
# the legacy top-level keys, so cloth_by_role is preferred but not required.
# Chaos Cloth Asset 路线不需要骨架里的布料骨：模拟链定义在 cloth asset 内部，
# 与 SkeletalMesh 的骨架无关。布料顶点只要有个刚性基座即可 —— resolve_group 的
# 层级上溯会把 CoatCloth/CollarCloth/... 兜底到 spine_05 / clavicle / pelvis / head。
# DMC5_CLOTH_BONES=1 可恢复旧行为（AnimDynamics 路线需要这些骨链做模拟）。
CLOTH_BONES_ON = os.environ.get("DMC5_CLOTH_BONES", "0") == "1"
_ROLE_CLOTH = MANNEQUIN.get("cloth_by_role", {}).get(NAME, {}) if CLOTH_BONES_ON else {}
if not CLOTH_BONES_ON:
    CLOTH_BONES = []
    CLOTH_PARENTS = {}
    CLOTH_HEADS = {}
    print("cloth bones: disabled (Chaos Cloth Asset owns the simulation chains)")
elif _ROLE_CLOTH:
    CLOTH_BONES = _ROLE_CLOTH.get("bones", [])
    CLOTH_PARENTS = _ROLE_CLOTH.get("parents", {})
    CLOTH_HEADS = _ROLE_CLOTH.get("heads", {})
    print(f"cloth chains from cloth_by_role[{NAME}]: {len(CLOTH_BONES)}")
else:
    CLOTH_BONES = MANNEQUIN.get("cloth_bones", [])
    CLOTH_PARENTS = MANNEQUIN.get("cloth_parents", {})
    CLOTH_HEADS = MANNEQUIN.get("cloth_heads", {})
    print(f"cloth chains from legacy top-level keys: {len(CLOTH_BONES)}")
TARGET_BONES = list(MANNEQUIN["bones"]) + list(CLOTH_BONES)
PARENTS = dict(MANNEQUIN["parents"])
PARENTS.update(CLOTH_PARENTS)

# ---------------------------------------------------------------- source skeleton
# ORIENT=uefn needs the UEFN skeleton's world matrices *before* the DMC GLB is
# loaded, because read_factory_settings() below wipes the scene.
uefn_world = {}
if ORIENT == "uefn":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _kw = dict(filepath=UEFN_FBX, primary_bone_axis='X', secondary_bone_axis='Z')
    try:
        bpy.ops.import_scene.fbx(**_kw, automatic_bone_orientation=False)
    except TypeError:
        bpy.ops.import_scene.fbx(**_kw)
    _ua = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    for _b in _ua.data.bones:
        uefn_world[_b.name] = _ua.matrix_world @ _b.matrix_local
    print("uefn orientation source:", _ua.name, len(uefn_world), "bones")

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=GLB)

junk = [o for o in bpy.data.objects if o.type == 'MESH' and o.name.startswith("Icosphere")]
for o in junk:
    junk_name = o.name
    bpy.data.objects.remove(o, do_unlink=True)
    print("dropping junk mesh", junk_name)

arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
mesh = next(o for o in bpy.data.objects if o.type == 'MESH' and len(o.data.vertices) > 1000)
print("source", arm.name, "bones", len(arm.data.bones), "mesh verts", len(mesh.data.vertices))

# vertices of the bare right hand (m_handR). This section is re-skinned further down.
HAND_R_SECTION = set()
for poly in mesh.data.polygons:
    if poly.material_index >= len(mesh.data.materials):
        continue
    mat = mesh.data.materials[poly.material_index]
    if mat and "handr" in mat.name.lower():
        HAND_R_SECTION.update(poly.vertices)
print("bare right hand section:", len(HAND_R_SECTION), "verts")

src_world = {}
src_head = {}
for b in arm.data.bones:
    m = arm.matrix_world @ b.matrix_local
    src_world[b.name] = m
    src_head[b.name] = m.translation.copy()

# ---------------------------------------------------------------- densify right wrist
# The bare right wrist is modelled far more coarsely than the left one: inside the
# band around the wrist joint (t=0.95 of the upperarm->hand axis) the left hand has
# 1281 vertices and the right hand only 74, even though the forearm/hand weight ramp
# along that axis is identical on both sides. At the ~55 deg wrist rotation this clip
# uses, those few large faces fold into hard facets, which reads as a stiff cuff.
# Subdividing the band fixes it where the problem actually is - in the geometry.
# TRIED AND REVERTED. The right wrist is modelled much more coarsely than the left
# (74 verts vs 1281 in the band around the joint, identical weight ramp), so a
# subdivision pass was added here to see whether the hard facet was tessellation.
# It was not: the crease looked the same after subdividing, so the mesh is back to
# the source topology. Kept behind a flag so the finding is not lost.
DENSIFY_RIGHT_WRIST = False
if DENSIFY_RIGHT_WRIST and HAND_R_SECTION:
    up_h0 = src_head["R_UpperArm"]
    wr_h0 = src_head["R_Hand"]
    ax = wr_h0 - up_h0
    L2 = max(ax.length_squared, 1e-12)
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    bm.verts.ensure_lookup_table()
    sel = {v for v in bm.verts
           if v.index in HAND_R_SECTION and 0.80 <= (v.co - up_h0).dot(ax) / L2 <= 1.12}
    edges = [e for e in bm.edges if e.verts[0] in sel and e.verts[1] in sel]
    before_v = len(bm.verts)
    if edges:
        bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True)
    bm.to_mesh(mesh.data)
    bm.free()
    mesh.data.update()
    print(f"densified right wrist: {len(sel)} verts in band, "
          f"{before_v} -> {len(mesh.data.vertices)} total")
    # indices moved, so rebuild the section map
    HAND_R_SECTION = set()
    for poly in mesh.data.polygons:
        if poly.material_index >= len(mesh.data.materials):
            continue
        mat = mesh.data.materials[poly.material_index]
        if mat and "handr" in mat.name.lower():
            HAND_R_SECTION.update(poly.vertices)
    print("bare right hand section now:", len(HAND_R_SECTION), "verts")

# ---------------------------------------------------------------- CORE mapping
# DMC5 names by anatomy, the same way the Mannequin rig does: its L_* bones sit on
# +X, which is the character's LEFT (it faces -Y). _flip_side below converts that to
# the Mannequin suffix.
GAME_BONES = [
    ("root", "root"),
    ("Hip", "pelvis"),
    ("Waist", "spine_01"),
    ("Stomach", "spine_03"),
    ("Chest", "spine_05"),
    ("Neck", "neck_01"),
    ("Neck_Middle", "neck_02"),
    ("Head", "head"),
    ("L_Shoulder", "clavicle_r"),
    ("L_UpperArm", "upperarm_r"),
    ("L_Forearm", "lowerarm_r"),
    ("L_Hand", "hand_r"),
    ("L_IndexF1", "index_01_r"), ("L_IndexF2", "index_02_r"), ("L_IndexF3", "index_03_r"),
    ("L_MiddleF1", "middle_01_r"), ("L_MiddleF2", "middle_02_r"), ("L_MiddleF3", "middle_03_r"),
    ("L_RingF1", "ring_01_r"), ("L_RingF2", "ring_02_r"), ("L_RingF3", "ring_03_r"),
    ("L_PinkyF1", "pinky_01_r"), ("L_PinkyF2", "pinky_02_r"), ("L_PinkyF3", "pinky_03_r"),
    ("L_Thumb1", "thumb_01_r"), ("L_Thumb2", "thumb_02_r"), ("L_Thumb3", "thumb_03_r"),
    ("L_Thigh", "thigh_r"),
    ("L_Shin", "calf_r"),
    ("L_Foot", "foot_r"),
    ("L_Toe", "ball_r"),
    ("R_Shoulder", "clavicle_l"),
    ("R_UpperArm", "upperarm_l"),
    ("R_Forearm", "lowerarm_l"),
    ("R_Hand", "hand_l"),
    ("R_IndexF1", "index_01_l"), ("R_IndexF2", "index_02_l"), ("R_IndexF3", "index_03_l"),
    ("R_MiddleF1", "middle_01_l"), ("R_MiddleF2", "middle_02_l"), ("R_MiddleF3", "middle_03_l"),
    ("R_RingF1", "ring_01_l"), ("R_RingF2", "ring_02_l"), ("R_RingF3", "ring_03_l"),
    ("R_PinkyF1", "pinky_01_l"), ("R_PinkyF2", "pinky_02_l"), ("R_PinkyF3", "pinky_03_l"),
    ("R_Thumb1", "thumb_01_l"), ("R_Thumb2", "thumb_02_l"), ("R_Thumb3", "thumb_03_l"),
    ("R_Thigh", "thigh_l"),
    ("R_Shin", "calf_l"),
    ("R_Foot", "foot_l"),
    ("R_Toe", "ball_l"),
]

# The character faces -Y, so its LEFT hand is at +X, and DMC5's L_* bones sit at +X
# (L_Hand head x=+0.539). The glove shell is on +X as well, i.e. on the character's
# LEFT hand; the bare hand at -X is Nero's Devil Breaker, on the right. DMC5 therefore
# names by anatomy, exactly like the Mannequin rig, so L_ must feed *_l.
# The table above had it inverted (an old comment claimed "L_ is the character's
# right"), which mislabelled every left/right bone: the exported "hand_r" was
# physically the gloved LEFT hand.
def _flip_side(name):
    if name.endswith("_r"):
        return name[:-2] + "_l"
    if name.endswith("_l"):
        return name[:-2] + "_r"
    return name


GAME_BONES = [(s, _flip_side(t)) for s, t in GAME_BONES]

# Helper bones (twists, _SR rotate / _ST translate variants, cloth, armour pads) are
# NOT listed by hand. The DMC5 rig already tells us who they follow, and a hand
# written table gets it wrong: L_ShoulderPad_SR hangs off L_Shoulder (the clavicle)
# in the source, so binding it to upperarm_r made the pad swing out and balloon the
# upper arm whenever the arm rotated. resolve_group() walks the source hierarchy
# instead, which reproduces the rig's own parenting for every helper bone.
EXPLICIT = {
    # Intentionally empty. The hierarchy walk already resolves every helper bone to the
    # right side (L_ShoulderPad_SR -> L_Shoulder -> clavicle_l), and the hand-written
    # overrides that used to live here were built on the inverted L/R assumption, so
    # they routed L_ helpers to *_r bones. Keep this empty unless a case is measured.
}

remap = {}
rev = {}
for s, t in GAME_BONES:
    if s in src_head:
        remap[s] = t
        rev.setdefault(t, []).append(s)
    else:
        print("  MISSING SOURCE", s, "->", t)

# cloth weights stay on their own bone instead of folding into the spine/head
for c in CLOTH_BONES:
    remap[c] = c

print("=== CORE MAP ===")
for t in TARGET_BONES:
    if t in rev:
        print(f"  {t:14s} <- {len(rev[t])} src e.g. {rev[t][:3]}")


def strip_skin(name):
    """Skin duplicates are named __skin0_10_R_UpperArm; the weight lives there while
    only the canonical R_UpperArm is in the mapping table."""
    if not name:
        return name
    if name.startswith("__skin"):
        m = re.match(r"^__skin\d+_\d+_(.+)$", name)
        if m:
            return m.group(1)
    return name


# DMC5 carries per-finger/foot helper bones (_SR rotate, _SS scale, _ST translate,
# _rev/_top/_push mirrored variants). They hold a LOT of weight; dropping them
# leaves those vertices unskinned, which is exactly what produced the shoe "planks"
# and the strips hanging off the shoulder.
SUFFIXES = ("_rev_top", "_Glove_SR", "_Glove", "_rev_SR", "_rev", "_top",
            "_push_ST", "_push", "_pull_ST", "_pull", "_front_ST", "_front",
            "_back_ST", "_back", "_side_ST", "_side",
            "_upper_ST", "_upper", "_under_ST", "_under",
            "_SR", "_SS", "_ST", "_base_SS", "_base")


# FACIAL_* and HairCloth* hang straight off the armature root in the DMC5 rig (no
# parent bone), and the Mannequin skeleton has no facial bones at all. The
# hierarchy walk below can never reach a mapped ancestor for them, so they need an
# explicit family binding.
FAMILY_TO = (
    ("FACIAL_", "head"),      # jaw / eyelids / lips / tongue / eyeballs
    ("HairCloth", "head"),    # hair cards follow the head
)


def resolve_group(name):
    """Source vertex-group name -> target bone name (None when truly unmappable).

    Order: explicit overrides, core table, helper-suffix strip, pairless families,
    source-hierarchy walk, longest-prefix guess.

    The hierarchy walk is the important one: DMC5 encodes what every helper bone
    follows, so reading the parent chain reproduces the rig's own behaviour. A
    hand-written table is where the shoulder pad went wrong.
    """
    if not name:
        return None
    if name in EXPLICIT:
        return EXPLICIT[name]
    if name in remap:
        return remap[name]

    # 1) strip DMC5 helper suffixes, allow two stacked ones (e.g. _rev_SR)
    for suf in SUFFIXES:
        if name.endswith(suf):
            cand = name[: -len(suf)]
            if cand in EXPLICIT:
                return EXPLICIT[cand]
            if cand in remap:
                return remap[cand]
            for suf2 in SUFFIXES:
                if cand.endswith(suf2):
                    c2 = cand[: -len(suf2)]
                    if c2 in EXPLICIT:
                        return EXPLICIT[c2]
                    if c2 in remap:
                        return remap[c2]

    # NOTE Hand_twist*_SR never reaches here: the weight loop intercepts those
    # groups and bakes a forearm->hand ramp instead (see the band blend below).

    # 3) families whose bones are not in the skinned hierarchy at all
    for pref, tgt in FAMILY_TO:
        if name.startswith(pref):
            return tgt

    # 4) walk up the SOURCE hierarchy to the nearest core bone
    # The remap keys are names with __partN_/__skinN_ stripped, so each hop has to
    # be cleaned before it is looked up - otherwise every __part2_* bone (Dante's
    # hair cards, his <letter>_HairCloth chains) walks straight past its own mapped
    # ancestors and resolves to nothing.
    def _clean(n):
        return re.sub(r"^__part\d+_", "", n)

    probe = _clean(name)
    b = arm.data.bones.get(name) or arm.data.bones.get(probe)
    hops = 0
    while b is not None and hops < 64:
        key = _clean(b.name)
        if key in remap:
            return remap[key]
        b = b.parent
        hops += 1

    # 5) longest explicit prefix (L_IndexF1_Glove -> L_IndexF1)
    best = None
    for k in list(remap) + list(EXPLICIT):
        if name.startswith(k) and (best is None or len(k) > len(best)):
            best = k
    if best in EXPLICIT:
        return EXPLICIT[best]
    return remap[best] if best else None

# ---------------------------------------------------------------- target skeleton
tgt_arm_data = bpy.data.armatures.new("MannequinData")
tgt = bpy.data.objects.new("Armature", tgt_arm_data)
bpy.context.collection.objects.link(tgt)
bpy.context.view_layer.objects.active = tgt
bpy.ops.object.mode_set(mode='EDIT')

target_head = {}
for t in TARGET_BONES:
    if t in CLOTH_HEADS:
        # captured from the DMC5 cloth chain itself; the source bone name may carry a
        # __partN_ prefix that does not exist in src_head
        target_head[t] = Vector(CLOTH_HEADS[t])
    elif t in rev:
        h = Vector((0, 0, 0))
        for s in rev[t]:
            h += src_head[s]
        target_head[t] = h / len(rev[t])
    else:
        target_head[t] = None

# interpolate unmapped bones between their nearest mapped ancestor and any
# mapped descendant in TARGET order
for t in TARGET_BONES:
    if target_head[t] is not None:
        continue
    par = PARENTS.get(t, "")
    anc = par
    anchor_p = None
    while anc:
        if target_head.get(anc) is not None:
            anchor_p = anc
            break
        anc = PARENTS.get(anc, "")
    desc = None
    for cand in TARGET_BONES:
        if PARENTS.get(cand) == t and target_head.get(cand) is not None:
            desc = target_head[cand]
            break
    if anchor_p and desc:
        target_head[t] = (target_head[anchor_p] + desc) * 0.5
    elif anchor_p:
        target_head[t] = target_head[anchor_p].copy()
    else:
        last = None
        for cand in TARGET_BONES:
            if target_head.get(cand) is not None:
                last = target_head[cand]
        target_head[t] = last.copy() if last else Vector((0, 0, 0))

_interp = [t for t in TARGET_BONES if t not in rev and t not in CLOTH_HEADS]
print("interpolated core joints:", len(_interp), _interp)

# Match the SOURCE bone orientation instead of deriving roll from head->tail. Without
# this the two rigs end up with bone axes rotated up to 160 deg about the bone axis
# (measured on hand_r: local Y differs by -160 deg). Deformation is identical either
# way, because skinning applies pose * rest^-1 and we set pose from world matrices -
# but any tool that works in LOCAL bone space (twist correctives, IK, additive layers,
# re-applying the original DMC5 curves) then rotates around the wrong axis. It also
# makes the isolated-rotation test produce different results on the two rigs.

edit_bones = {}
for t in TARGET_BONES:
    eb = tgt_arm_data.edit_bones.new(t)
    edit_bones[t] = eb

# parent + head/tail
children = {}
for t in TARGET_BONES:
    p = PARENTS.get(t, "")
    if p and p in edit_bones:
        edit_bones[t].parent = edit_bones[p]
        children.setdefault(p, []).append(t)

mapped = set(rev.keys())
for t in TARGET_BONES:
    eb = edit_bones[t]
    eb.head = target_head[t]
    kids = children.get(t, [])
    # prefer mapped children: twist/helper chains sit right next to the parent and
    # would give a meaningless (near-zero) bone length, which OrientAndScale then
    # uses as its scale reference
    cand = [k for k in kids if k in mapped] or kids
    if cand:
        best = max(cand, key=lambda k: (target_head[k] - eb.head).length)
        d = target_head[best] - eb.head
        length = min(max(d.length, 0.02), 0.6)
        if d.length < 1e-5:
            eb.tail = eb.head + Vector((0, 0, 0.05))
        else:
            eb.tail = eb.head + d.normalized() * length
    else:
        eb.tail = eb.head + Vector((0, 0, 0.05))

# now copy the source rest orientation (head stays where it is, only the axes change)
aligned = 0
for t in TARGET_BONES:
    if ORIENT == "uefn":
        m = uefn_world.get(t)          # same-named bone, already UEFN-oriented
        if m is None and t == "root":
            # The UEFN FBX carries its root as the armature OBJECT, so no bone
            # named root comes through and this bone would keep the DMC root
            # orientation - 180 deg away from UE's SK_UEFN_Mannequin root, whose
            # reference pose rotation is identity. That gap gets propagated to
            # the whole skeleton by the retarget Root chain, which is what made
            # every "clear the retarget pose offsets" attempt look worse.
            m = Matrix.Identity(4)
    else:
        srcs = rev.get(t)
        if not srcs:
            continue
        m = src_world.get(srcs[0])
    if m is None:
        continue
    eb = edit_bones[t]
    keep_len = max(eb.length, 0.02)
    if ORIENT == "uefn":
        # Hand over the FULL rotation part (direction AND roll), moving only the
        # head. Assigning m straight then restoring eb.head leaves the tail
        # behind, so Blender re-derives roll from the new head->tail vector and
        # the UEFN roll is dropped - a bone-direction check cannot see that.
        _m4 = (m.to_3x3().normalized() * keep_len).to_4x4()
        _m4.translation = target_head[t]
        eb.matrix = _m4
    else:
        eb.matrix = m
        eb.head = target_head[t]          # matrix carries the source head; pin ours
        eb.length = keep_len
    aligned += 1
print("bones aligned to source rest orientation:", aligned, "/", len(rev))

bpy.ops.object.mode_set(mode='OBJECT')
print("built target armature bones:", len(tgt_arm_data.bones))

# ---------------------------------------------------------------- skin remap
mod = next((m for m in mesh.modifiers if m.type == 'ARMATURE'), None)
if mod:
    mesh.modifiers.remove(mod)

old_groups = {vg.index: vg.name for vg in mesh.vertex_groups}

# collect first: clearing the groups before reading v.groups wipes the very data
# we need, which silently produced a zero-weight (rigid) skin
print("DEBUG vgroups", len(mesh.vertex_groups), "remap", len(remap), "rev", len(rev))
_dbg_v0 = mesh.data.vertices[0]
print("DEBUG v0 groups", [(g.group, round(g.weight, 3)) for g in _dbg_v0.groups])
print("DEBUG v0 names", [(old_groups.get(g.group), round(g.weight, 3)) for g in _dbg_v0.groups])
print("DEBUG remap keys", list(remap.keys())[:15])
print("DEBUG old_groups head", list(old_groups.items())[:3])
collected = []
dropped = 0
weightless = []
drop_by_group = {}
for v in mesh.data.vertices:
    acc = {}
    for g in v.groups:
        src_name = strip_skin(old_groups.get(g.group))
        tgt_name = resolve_group(src_name)
        if tgt_name and g.weight > 0:
            acc[tgt_name] = acc.get(tgt_name, 0.0) + g.weight
        else:
            dropped += 1
            if g.weight > 0 and src_name:
                drop_by_group[src_name] = drop_by_group.get(src_name, 0) + 1
    total = sum(acc.values())
    if total > 0:
        collected.append((v.index, {k: w / total for k, w in acc.items()}))
    else:
        weightless.append(v.index)

# The Hand_twistX*_SR wrist bands are deliberately left on the forearm (resolved by
# the hierarchy walk). Three bindings were measured and rendered at 0.7s:
#   forearm : the source behaviour, and the only one that matches the ground truth
#   hand    : drags the band off the arm, 31mm mean displacement - visible bulge
#   gradient: spreads the cords along the forearm, worse than either
# DMC5 twists those bones procedurally and the clips carry no curves for them, so the
# faithful binding is the ceiling here. Do not "improve" it without new evidence.

print("dropped group entries:", dropped)
if drop_by_group:
    print("still-dropped source groups:",
          sorted(drop_by_group.items(), key=lambda x: -x[1])[:15])
print("verts left with NO weight:", len(weightless))

# A vertex with no weight stays pinned to the bind pose while the rest of the body
# moves, which stretches its edges into needles. Bind any leftover to the nearest
# bone segment so the skin is always closed.
if weightless:
    def nearest_bone(co, names):
        best = None
        for n in names:
            b = tgt_arm_data.bones[n]
            h, t = b.head_local, b.tail_local
            seg = t - h
            L2 = seg.length_squared
            u = 0.0 if L2 < 1e-12 else max(0.0, min(1.0, (co - h).dot(seg) / L2))
            d = (co - (h + seg * u)).length
            if best is None or d < best[0]:
                best = (d, n)
        return best[1]

    for idx in weightless:
        collected.append((idx, {nearest_bone(mesh.data.vertices[idx].co, TARGET_BONES): 1.0}))
    print("bound", len(weightless), "leftover verts to their nearest bone")

# ---------------------------------------------------------------- bare right hand
# TRIED AND REVERTED. Rebuilding m_handR as a positional upperarm->lowerarm->hand ramp
# ("clean hand, no glove helpers") was measured and rendered against the source weights
# on the same mesh: it did reduce the glove-like wrist band, but it added visible
# creases of its own - a hard diagonal fold on the forearm and a notch at the wrist that
# the source weights do not have. A positional ramp cannot reproduce what DMC5's
# runtime _ST/_SR helpers were doing, so the source weights are the smoother result.
# Keep this off unless there is a proper twist-bone solution to replace it with.
RESKIN_RIGHT_HAND = False
if RESKIN_RIGHT_HAND and HAND_R_SECTION:
    FINGER_PREFIX = ("index_", "middle_", "ring_", "pinky_", "thumb_")
    up_h = tgt_arm_data.bones["upperarm_r"].head_local
    wr_h = tgt_arm_data.bones["hand_r"].head_local
    arm_axis = wr_h - up_h
    arm_L2 = max(arm_axis.length_squared, 1e-12)

    def _ramp(x, a, b):
        s = (x - a) / (b - a)
        s = 0.0 if s < 0.0 else (1.0 if s > 1.0 else s)
        return s * s * (3.0 - 2.0 * s)

    acc_map = {i: a for i, a in collected}
    reskinned = 0
    for vi in HAND_R_SECTION:
        acc = acc_map.get(vi)
        if acc is None:
            continue
        fingers = {k: w for k, w in acc.items()
                   if k.startswith(FINGER_PREFIX) and k.endswith("_r")}
        fsum = sum(fingers.values())
        if fsum >= 0.999:
            continue
        t = (mesh.data.vertices[vi].co - up_h).dot(arm_axis) / arm_L2
        # Cross-fade from the source weights into the rebuilt ramp instead of
        # switching at a hard t threshold: an abrupt boundary between "source blend"
        # and "my blend" left a visible step / dent right at the wrist.
        mix = _ramp(t, 0.78, 0.94)
        if mix <= 1e-4:
            continue
        wu = 1.0 - _ramp(t, 0.45, 0.72)
        wl = _ramp(t, 0.45, 0.72) * (1.0 - _ramp(t, 0.94, 1.06))
        wh = _ramp(t, 0.94, 1.06)
        tot = wu + wl + wh
        if tot <= 1e-9:
            continue
        rem = max(0.0, 1.0 - fsum)
        ramped = dict(fingers)
        ramped["upperarm_r"] = ramped.get("upperarm_r", 0.0) + rem * wu / tot
        ramped["lowerarm_r"] = ramped.get("lowerarm_r", 0.0) + rem * wl / tot
        ramped["hand_r"] = ramped.get("hand_r", 0.0) + rem * wh / tot
        merged = {}
        for bone in set(acc) | set(ramped):
            merged[bone] = (1.0 - mix) * acc.get(bone, 0.0) + mix * ramped.get(bone, 0.0)
        s = sum(merged.values())
        if s > 0:
            acc_map[vi] = {b: w / s for b, w in merged.items() if w > 1e-6}
            reskinned += 1
    collected = list(acc_map.items())
    print("re-skinned bare right hand:", reskinned, "verts")

# ---------------------------------------------------------------- twist split
# REJECTED EXPERIMENT - kept behind TWIST=1 so the finding is reproducible.
#
# Idea: the source spreads the forearm's rotation along the limb with
# Hand_twistX1/2/3 (pure skinning helpers, zero curves), so giving Mannequin's
# lowerarm_twist_01/02 a 1/3-2/3 share of the wrist twist should smooth the joint.
# A static 55 deg pure-twist A/B indeed looked better, so it was built in.
#
# It fails on the real clip. At t=0.70s the wrist carries 43 deg of BEND on top of
# the twist, and rolling the mid-forearm skin about the forearm axis while it is
# bent sweeps that cross-section into a cone: the forearm balloons and the wrist
# pinches. Measured at frame 43, twist off -> on:
#     edges stretched >3x   50  ->  76
#     worst edge ratio   11.83x -> 15.96x
#     hand_l deviation   0.32mm -> 5.99mm   (hand_r 1.03 -> 4.51)
# Rows top->bottom of renders/AB_wrist.png are GT / twist off / twist on; row 2 is
# pixel-identical to GT, row 3 is visibly lumpy. So: weights stay folded into
# lowerarm, and the leftover wrist crease is inherent to the source data.
def _ramp_tw(x, a, b):
    s = (x - a) / (b - a)
    s = 0.0 if s < 0.0 else (1.0 if s > 1.0 else s)
    return s * s * (3.0 - 2.0 * s)


TWIST_SPLIT = [
    ("l", "lowerarm_l", "lowerarm_twist_01_l", "lowerarm_twist_02_l", "hand_l"),
    ("r", "lowerarm_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r", "hand_r"),
]
acc_split = {i: a for i, a in collected}
for side, lower, tw1, tw2, hand in TWIST_SPLIT if TWIST_ON else []:
    up_t = tgt_arm_data.bones[f"upperarm_{side}"].head_local
    wr_t = tgt_arm_data.bones[hand].head_local
    ax_t = wr_t - up_t
    L2_t = max(ax_t.length_squared, 1e-12)
    n = 0
    for vi, acc in acc_split.items():
        wl = acc.get(lower, 0.0)
        if wl <= 1e-6:
            continue
        t = (mesh.data.vertices[vi].co - up_t).dot(ax_t) / L2_t
        if not (0.70 <= t <= 1.06):
            continue
        s1 = _ramp_tw(t, 0.70, 0.88)
        s2 = _ramp_tw(t, 0.88, 1.04)
        del acc[lower]
        for bone, w in ((lower, wl * (1.0 - s1)),
                        (tw1, wl * s1 * (1.0 - s2)),
                        (tw2, wl * s1 * s2)):
            if w > 1e-6:
                acc[bone] = acc.get(bone, 0.0) + w
        n += 1
    print(f"twist split {side}: {n} verts re-spread over {tw1} / {tw2}")
collected = list(acc_split.items())

mesh.vertex_groups.clear()
new_groups = {}
for t in TARGET_BONES:
    new_groups[t] = mesh.vertex_groups.new(name=t)

for idx, acc in collected:
    for tgt_name, w in acc.items():
        new_groups[tgt_name].add([idx], w, 'REPLACE')

weighted = {}
for idx, acc in collected:
    for tgt_name in acc:
        weighted[tgt_name] = weighted.get(tgt_name, 0) + 1
print("weighted verts per bone:", sorted(((c, n) for n, c in weighted.items()), reverse=True)[:12])
print("bones with NO weight:", [t for t in TARGET_BONES if t not in weighted])

# hard gate: a vertex with no weight is pinned to bind pose and tears the mesh,
# so never let it through silently again (the old check ran after
# vertex_groups.clear(), where v.groups is always empty and the check was a no-op)
still_bare = 0
for v in mesh.data.vertices:
    if not [g for g in v.groups if g.weight > 1e-6]:
        still_bare += 1
print("ASSERT zero-weight verts after remap:", still_bare)
if still_bare:
    raise RuntimeError(f"{still_bare} vertices have no weight; skin would tear")

new_mod = mesh.modifiers.new("Armature", 'ARMATURE')
new_mod.object = tgt
mesh.parent = tgt

# The source rig is only needed while the skeleton and weights are being built.
# Leaving its 730-bone armature in the file means a plain File > Export silently
# ships the wrong skeleton (the exporter only stayed correct because every call
# passes use_selection with just tgt selected).
for ob in [o for o in bpy.data.objects if o.type == 'ARMATURE' and o is not tgt]:
    print("dropping source armature", ob.name)
    bpy.data.objects.remove(ob, do_unlink=True)

bpy.ops.object.select_all(action='DESELECT')
tgt.select_set(True)
mesh.select_set(True)
bpy.context.view_layer.objects.active = tgt

bpy.ops.wm.save_as_mainfile(filepath=OUT_BLEND)
print("saved", OUT_BLEND)

# ---------------------------------------------------------------- unit fix
# DMC_EXPORT_CM=1 时把骨骼 rest 与网格顶点同步 ×100 再导出，让 FBX 里
# 「位置就是厘米 + root 骨 scale=1」。UE 端就能用 import_uniform_scale=1 导入，
# 不会再有 100 倍的 root scale 污染 apply_auto_fbik 生成的 IK goal。
#
# 实证要点（2026-11-23）：
#   - 只改 scene.unit_settings.scale_length + global_scale 无效，导出器仍写 root scale=100；
#   - 只用 bpy.ops.transform_apply 缩放，父子关系会让网格被乘两次（实测 19439）；
#   - 只放大骨骼不放大网格，Interchange 直接拒绝（"nothing to import"）。
# 所以这里一律直接改数据（edit_bone.head/tail、v.co），不走 transform_apply。
# blend 已在上面保存，保持米制，供 retarget_char.py 复用。
EXPORT_CM = os.environ.get('DMC_EXPORT_CM', '0') == '1'
if EXPORT_CM:
    CM = 100.0
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.select_all(action='DESELECT')
    tgt.select_set(True)
    bpy.context.view_layer.objects.active = tgt
    bpy.ops.object.mode_set(mode='EDIT')
    for eb in tgt.data.edit_bones:
        eb.head = eb.head * CM
        eb.tail = eb.tail * CM
    bpy.ops.object.mode_set(mode='OBJECT')
    for v in mesh.data.vertices:
        v.co *= CM
    mesh.data.update()
    # 必须同时把场景单位声明成厘米：数据已是厘米，若 unit scale 仍是「1 BU = 1 m」，
    # 导出器会认为这是「米制数值」再补一个 root scale=100，结果放大 100 倍
    # （实测：漏掉这行 → UE 里高度 19439 cm、root scale=100）。
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = 0.01
    print("unit fix: pelvis at", tgt.data.bones["pelvis"].head_local,
          "| mesh verts scaled:", len(mesh.data.vertices),
          "| unit scale_length:", bpy.context.scene.unit_settings.scale_length)
    bpy.ops.object.select_all(action='DESELECT')
    tgt.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = tgt

if REST_DUMP:
    _dump = {}
    for b in tgt.data.bones:
        _dump[b.name] = {
            "parent": b.parent.name if b.parent else None,
            "m": [list(row) for row in b.matrix_local],
        }
    with open(REST_DUMP, "w", encoding="utf-8") as _f:
        json.dump(_dump, _f, indent=0)
    print("rest dump:", REST_DUMP, len(_dump), "bones")

# global_scale 保持 1.0：数值的单位换算在导出前已经烘进数据（见上方 unit fix），
# 任何 global_scale 都会在此基础上再乘一次（实测 global_scale=100 得 19439）。
_fbx_kw = dict(
    filepath=OUT_FBX,
    global_scale=1.0,
    add_leaf_bones=False,
    use_selection=True,
    bake_anim=False,
    bake_anim_use_all_actions=False,
    bake_anim_use_nla_strips=False,
    mesh_smooth_type='OFF',
)
if ORIENT == "uefn":
    # Must mirror the import side, otherwise the round trip rewrites roll.
    _fbx_kw.update(primary_bone_axis='X', secondary_bone_axis='Z')
bpy.ops.export_scene.fbx(**_fbx_kw)
print("exported", OUT_FBX)
print("DONE_REBUILD")
