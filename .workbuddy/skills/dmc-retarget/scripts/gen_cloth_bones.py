"""Generate the cloth-bone section for mannequin_bones.json from the source rig.

Run: blender -b --python gen_cloth_bones.py -- <Role> [<glb path>]

Reads <Role>.glb, selects every cloth chain bone, cleans the __partN_/__skinN_M_
prefixes off the names, and resolves each one's target parent against the core
Mannequin table. Writes the result into mannequin_bones.json as
cloth_by_role[<Role>] = {bones, parents, heads} so rebuild_char.py can append them
for that role only.

The per-role split matters: Dante has 250 cloth-ish bones against Nero's 181 and
only 65 are shared (Dante adds CoatCoverCloth/CollarCloth/ShirtCollarCloth and a
set of __part2_<x>_HairCloth chains, and spells it StomatchCloth). Reusing Nero's
list would leave almost all of Dante's coat unpinned.
"""
import bpy
import json
import os
import re
import sys

# Working directory for ReExtractor output. Override with DMC5_BUILD_DIR so the
# script is not pinned to one machine's absolute path.
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
JSON_PATH = f"{BASE}/mannequin_bones.json"

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROLE = argv[0] if argv else "Nero"
GLB = argv[1] if len(argv) > 1 else f"{BASE}/{ROLE}.glb"

# Covers Nero (SleeveCloth/HoodCloth/NeckCloth/StomachCloth/HairCloth) and Dante
# (CoatCoverCloth/CollarCloth/ShirtCollarCloth/StomatchCloth/<letter>_HairCloth).
# St[oa]ma[ct]ch handles both spellings; the optional single-letter prefix catches
# Dante's __part2_B_HairCloth00_start once the __partN_ prefix is stripped.
CLOTH_RE = re.compile(
    r"^((L_|R_)?SleeveCloth|CoatCloth_|CoatCollorCloth|CoatCoverCloth|CollarCloth|"
    r"ShirtCollarCloth|HoodCloth|NeckGameCloth|NeckCloth|St[oa]ma[ct]chCloth|WaistCloth|"
    r"([A-Z]_)?HairCloth)"
)

data = json.load(open(JSON_PATH, encoding="utf-8"))
GAME_BONES = [
    ("root", "root"), ("Hip", "pelvis"), ("Waist", "spine_01"), ("Stomach", "spine_03"),
    ("Chest", "spine_05"), ("Neck", "neck_01"), ("Neck_Middle", "neck_02"), ("Head", "head"),
    ("L_Shoulder", "clavicle_r"), ("L_UpperArm", "upperarm_r"), ("L_Forearm", "lowerarm_r"), ("L_Hand", "hand_r"),
    ("R_Shoulder", "clavicle_l"), ("R_UpperArm", "upperarm_l"), ("R_Forearm", "lowerarm_l"), ("R_Hand", "hand_l"),
    ("L_Thigh", "thigh_r"), ("L_Shin", "calf_r"), ("L_Foot", "foot_r"), ("L_Toe", "ball_r"),
    ("R_Thigh", "thigh_l"), ("R_Shin", "calf_l"), ("R_Foot", "foot_l"), ("R_Toe", "ball_l"),
]
for sd, ts in (("L", "r"), ("R", "l")):
    for f, n in (("Index", "index"), ("Middle", "middle"), ("Ring", "ring"), ("Pinky", "pinky")):
        for i in (1, 2, 3):
            GAME_BONES.append((f"{sd}_{f}F{i}", f"{n}_0{i}_{ts}"))
    for i in (1, 2, 3):
        GAME_BONES.append((f"{sd}_Thumb{i}", f"thumb_0{i}_{ts}"))

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=GLB)
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
bones = {b.name: b for b in arm.data.bones}
print(f"role={ROLE}  glb={GLB}  bones={len(bones)}")


def clean(n):
    n = re.sub(r"^__skin\d+_\d+_", "", n)
    n = re.sub(r"^__part\d+_", "", n)
    return n


# DMC5's L_* bones sit on the character's LEFT (+X), same as the Mannequin naming, so
# L_ must feed *_l. Keep this identical to rebuild_char.py / retarget_char.py, otherwise
# the cloth chains get parented to the mirrored bone.
def _flip_side(name):
    if name.endswith("_r"):
        return name[:-2] + "_l"
    if name.endswith("_l"):
        return name[:-2] + "_r"
    return name


GAME_BONES = [(s, _flip_side(t)) for s, t in GAME_BONES]

CORE_BY_CLEAN = {clean(s): t for s, t in GAME_BONES}

# ---- collect cloth bones (skip __skin duplicates: they mirror the real chains)
cloth = {}
for b in arm.data.bones:
    if b.name.startswith("__skin"):
        continue
    c = clean(b.name)
    if CLOTH_RE.match(c):
        cloth[c] = b
print("cloth bones found:", len(cloth))

# ---- resolve parents against cloth first, then core
unresolved = []
parents = {}
for c, b in cloth.items():
    p = b.parent
    got = None
    while p is not None:
        pc = clean(p.name)
        if pc in cloth:
            got = pc
            break
        if pc in CORE_BY_CLEAN:
            got = CORE_BY_CLEAN[pc]
            break
        p = p.parent
    if got is None:
        unresolved.append(c)
        got = "root"
    parents[c] = got
print("unresolved parents:", unresolved)

# ---- order parent-first so rebuild_char can create them in sequence
ordered = []
seen = set()


def visit(n):
    if n in seen:
        return
    seen.add(n)
    p = parents[n]
    if p in cloth and p not in seen:
        visit(p)
    ordered.append(n)


for c in sorted(cloth):
    visit(c)
print("ordered:", len(ordered))

heads = {c: [round(v, 6) for v in bones[cloth[c].name].head_local] for c in ordered}

# ---- report the roots, so the attachment points are visible
print()
print("=== cloth chain roots (attach to core bones) ===")
roots = {}
for c in ordered:
    if parents[c] not in cloth:
        roots.setdefault(parents[c], []).append(c)
for k, v in sorted(roots.items()):
    print(f"  {k:14s} <- {len(v):2d} chains: {v}")

data.setdefault("cloth_by_role", {})[ROLE] = {
    "note": (
        "Cloth chains kept from the DMC5 rig so a cloth solver (Chaos Cloth / AnimDynamics) "
        "has a bendable kinematic base. Names are the DMC5 names with __partN_/__skinN_M_ "
        "stripped. No motion clip drives these bones; they stay at ref pose."
    ),
    "bones": ordered,
    "parents": {c: parents[c] for c in ordered},
    "heads": heads,
}
# Nero keeps the legacy top-level keys so the already-verified Nero build stays
# byte-for-byte reproducible; every other role lives only under cloth_by_role.
if ROLE == "Nero":
    data["cloth_bones"] = ordered
    data["cloth_parents"] = {c: parents[c] for c in ordered}
    data["cloth_heads"] = heads

with open(JSON_PATH, "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2, ensure_ascii=False)
print()
print("wrote", JSON_PATH, "->", f"cloth_by_role[{ROLE}]")
print("total target bones now:", len(data["bones"]) + len(ordered),
      f"({len(data['bones'])} core + {len(ordered)} cloth)")
print("DONE_GENCLOTH")
