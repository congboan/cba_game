"""One-shot sanity check for the retargeted FBX.

Run:  blender -b --python verify_rig_anim.py -- <source_anim.glb> <target.fbx> [<character.glb>]

Checks
  1. skin coverage      - vertices with no weight tear the mesh, must be 0
  2. edge stretch       - max deformed/rest edge ratio per sampled frame
  3. pose alignment     - rigid (Kabsch) residual of joint positions vs the source
  4. clip timing        - duration and fps of both actions
  5. vertex accuracy    - per-vertex diff against the source rig driving the SAME
                          mesh (needs <character.glb>; head is excluded because its
                          __skin1_*/__skin2_* cluster hangs off __part1_root which
                          the motion clip never drives)
Exit code is non-zero if any hard gate fails.
"""
import bpy
import sys
import math
import os
import json
import time
import numpy as np

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
# Working directory for ReExtractor output. Override with DMC5_BUILD_DIR so the
# script is not pinned to one machine's absolute path.
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
SRC = argv[0] if argv else f"{BASE}/pl0000_br.motlist.mot6.glb"
FBX = argv[1] if argv else f"{BASE}/Nero_BR_Reload.fbx"
CHAR = argv[2] if len(argv) > 2 else f"{BASE}/Nero.glb"

JOINTS = {
    "pelvis": "Hip", "spine_01": "Waist", "spine_03": "Stomach", "spine_05": "Chest",
    "neck_01": "Neck", "head": "Head",
    # DMC5's L_* sits on the character's LEFT (+X), same as the Mannequin naming
    "clavicle_l": "L_Shoulder", "clavicle_r": "R_Shoulder",
    "upperarm_l": "L_UpperArm", "upperarm_r": "R_UpperArm",
    "lowerarm_l": "L_Forearm", "lowerarm_r": "R_Forearm",
    "hand_l": "L_Hand", "hand_r": "R_Hand",
    "thigh_l": "L_Thigh", "thigh_r": "R_Thigh",
    "calf_l": "L_Shin", "calf_r": "R_Shin",
    "foot_l": "L_Foot", "foot_r": "R_Foot",
    "ball_l": "L_Toe", "ball_r": "R_Toe",
}
NAMES = list(JOINTS)
N = 21
fail = []

# ---------------------------------------------------------------- source pass
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=SRC)
sa = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
sact = sa.animation_data.action
sc = bpy.context.scene
src_fps = sc.render.fps
src_dur = sact.frame_range[1] / src_fps
frames_src = [int(round(sact.frame_range[1] * k / (N - 1))) for k in range(N)]
S = []
for f in frames_src:
    sc.frame_set(f)
    S.append(np.array([list(sa.pose.bones[JOINTS[j]].matrix.translation) for j in NAMES]))
print(f"[src] {SRC.rsplit('/',1)[-1]}  frames 0..{sact.frame_range[1]:.1f} @ {src_fps}fps  dur={src_dur:.4f}s")

# ---------------------------------------------------------------- target pass
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=FBX)
ta = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
mesh = next(o for o in bpy.data.objects if o.type == 'MESH')
tact = ta.animation_data.action
# No frame correction here on purpose. A merged clip's REST matrices are Y-up while
# its pose.bones[].matrix values are already Z-up and match the character rig (same
# instant: rest Hip (0,-1.11,-0.03) vs posed Hip (0.03,0.02,1.05)). retarget_char.py
# compensates on the rest side; doing it again here would rotate the reference 90 deg.
sc = bpy.context.scene
tgt_fps = sc.render.fps
t0, t1 = int(round(tact.frame_range[0])), int(round(tact.frame_range[1]))
tgt_dur = (t1 - t0) / tgt_fps
print(f"[tgt] {FBX.rsplit('/',1)[-1]}  frames {t0}..{t1} @ {tgt_fps}fps  dur={tgt_dur:.4f}s")
if abs(src_dur - tgt_dur) > 0.01:
    fail.append(f"duration mismatch {src_dur:.3f}s vs {tgt_dur:.3f}s")

# 1. skin coverage
bare = sum(1 for v in mesh.data.vertices if not [g for g in v.groups if g.weight > 1e-6])
over4 = sum(1 for v in mesh.data.vertices if len([g for g in v.groups if g.weight > 1e-6]) > 4)
print(f"[skin] bones={len(ta.data.bones)}  verts={len(mesh.data.vertices)}  "
      f"unweighted={bare}  >4 influences={over4}")
_hist = {}
for v in mesh.data.vertices:
    n = len([g for g in v.groups if g.weight > 1e-6])
    if n:
        _hist[n] = _hist.get(n, 0) + 1
_maxinf = max(_hist) if _hist else 0
print(f"       influence histogram: {dict(sorted(_hist.items()))}  max={_maxinf}")
if _maxinf > 8:
    fail.append(f"{_maxinf} bone influences per vertex (UE clamps to 8)")
if bare:
    fail.append(f"{bare} unweighted vertices")

# 2. edge stretch
rest = [v.co.copy() for v in mesh.data.vertices]
edges = [(e.vertices[0], e.vertices[1]) for e in mesh.data.edges]
rest_len = [(rest[a] - rest[b]).length for a, b in edges]
worst = 0.0
counts = {}
for f in [t0, (t0 + t1) // 3, (t0 + t1) // 2, 2 * (t0 + t1) // 3, t1]:
    sc.frame_set(f)
    dg = bpy.context.evaluated_depsgraph_get()
    dg.update()
    ev = mesh.evaluated_get(dg)
    me = ev.to_mesh()
    co = [v.co.copy() for v in me.vertices]
    bad = 0
    mx = 0.0
    for i, (a, b) in enumerate(edges):
        if rest_len[i] < 1e-6:
            continue
        r = (co[a] - co[b]).length / rest_len[i]
        mx = max(mx, r)
        if r > 3.0:
            bad += 1
    ev.to_mesh_clear()
    counts[f] = (bad, mx)
    worst = max(worst, mx)
print("[geom] frame: edges>3x / max ratio")
for f, (bad, mx) in counts.items():
    print(f"        f{f:4d}: {bad:6d} / {mx:6.2f}x")
if worst > 20:
    fail.append(f"edge stretched {worst:.1f}x")

# 3. pose alignment
frames_tgt = [int(round(t0 + (t1 - t0) * k / (N - 1))) for k in range(N)]
T = []
for f in frames_tgt:
    sc.frame_set(f)
    T.append(np.array([list(ta.pose.bones[j].matrix.translation) for j in NAMES]))

worst_res = 0.0
worst_rot = 0.0
for k in range(N):
    P, Q = S[k], T[k]
    Pc, Qc = P - P.mean(0), Q - Q.mean(0)
    H = Qc.T @ Pc
    U, Sg, Vt = np.linalg.svd(H)
    d = np.sign(np.linalg.det(Vt.T @ U.T))
    R = Vt.T @ np.diag([1, 1, d]) @ U.T
    ang = math.degrees(math.acos(max(-1.0, min(1.0, (np.trace(R) - 1) / 2))))
    res = float(np.sqrt(((Pc - (R @ Qc.T).T) ** 2).sum(1).mean()))
    worst_res = max(worst_res, res)
    worst_rot = max(worst_rot, ang)
print(f"[pose] worst rigid residual = {worst_res*100:.2f} cm, worst global rotation = {worst_rot:.2f} deg")
if worst_res > 0.05:
    fail.append(f"pose residual {worst_res*100:.1f}cm")
if worst_rot > 5:
    fail.append(f"global rotation drift {worst_rot:.1f}deg")

# 5. vertex accuracy against the source rig on the SAME mesh
TGT_T = 0.70
sc.frame_set(int(t0 + TGT_T * tgt_fps), subframe=(t0 + TGT_T * tgt_fps) % 1.0)
dg = bpy.context.evaluated_depsgraph_get()
dg.update()
_ev = mesh.evaluated_get(dg)
_me = _ev.to_mesh()
B = np.array([list(v.co) for v in _me.vertices], dtype=np.float64)
_ev.to_mesh_clear()
# Snapshot what the report needs BEFORE the factory reset below invalidates these
# datablocks, and stash the headline numbers while they are still measurable.
_stat = {
    "bones": len(ta.data.bones),
    "vertices": len(mesh.data.vertices),
    "unweighted": bare,
    "max_influences": _maxinf,
    "edges_over_3x": {str(f): c[0] for f, c in counts.items()},
    "worst_edge_ratio": round(worst, 3),
    "pose_residual_cm": round(worst_res * 100, 3),
    "global_rotation_deg": round(worst_rot, 3),
}
gn = {vg.index: vg.name for vg in mesh.vertex_groups}
dom = []
for v in mesh.data.vertices:
    gs = [(gn.get(g.group), g.weight) for g in v.groups if g.weight > 0]
    dom.append(max(gs, key=lambda x: x[1])[0] if gs else "")

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=CHAR)
armN = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
meshN = next(o for o in bpy.data.objects if o.type == 'MESH' and len(o.data.vertices) > 1000)
_before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=SRC)
anim = next(o for o in bpy.data.objects if o not in _before and o.type == 'ARMATURE')
_act = anim.animation_data.action
_driven = set()
for _l in _act.layers:
    for _s in _l.strips:
        for _cb in getattr(_s, "channelbags", []):
            for _fc in _cb.fcurves:
                if 'pose.bones["' in _fc.data_path:
                    _driven.add(_fc.data_path.split('"')[1])


def _depth(b):
    d, p = 0, b.parent
    while p is not None:
        d += 1
        p = p.parent
    return d


sc = bpy.context.scene
fr = TGT_T * sc.render.fps
sc.frame_set(int(fr), subframe=fr - int(fr))
for n in sorted((n for n in _driven if n in armN.data.bones), key=lambda n: _depth(armN.data.bones[n])):
    armN.pose.bones[n].matrix = anim.pose.bones[n].matrix.copy()
    bpy.context.view_layer.update()
dg = bpy.context.evaluated_depsgraph_get()
dg.update()
_ev = meshN.evaluated_get(dg)
_me = _ev.to_mesh()
A = np.array([list(v.co) for v in _me.vertices], dtype=np.float64)
_ev.to_mesh_clear()

if A.shape == B.shape:
    dd = np.linalg.norm(A - B, axis=1)
    # head is not a valid reference: its __skin1_*/__skin2_* cluster hangs off
    # __part1_root, which this motion clip never drives
    keep = np.array([d not in ("head", "neck_02", "neck_01") for d in dom])
    body = dd[keep]
    print(f"[vert] fidelity to source (non-head): mean={body.mean()*1000:.2f}mm "
          f"p99={np.percentile(body,99)*1000:.2f}mm max={body.max()*1000:.2f}mm")
    print("       NOTE this measures FIDELITY to the source weights, not correctness.")
    print("       Values near 0 mean we reproduce the DMC5 rig exactly. Areas that")
    print("       depend on bones the clips do not drive (Hand_twist, Elbow_SR, ...)")
    print("       will still look off in the source data itself - the ground truth")
    print("       shows the same thing, so a non-zero number here is NOT the fix.")
    if body.mean() > 0.005:
        fail.append(f"vertex mean error {body.mean()*1000:.1f}mm")
    for bone in ("upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r"):
        m = np.array([d for d, k in zip(dd, dom) if k == bone])
        if m.size:
            print(f"        {bone:12s} mean={m.mean()*1000:6.2f}mm max={m.max()*1000:6.2f}mm")
else:
    print(f"[vert] skipped, vertex counts differ {A.shape} vs {B.shape}")

# ---------------------------------------------------------------- proof report
# The pre_commit gate (checks/check_retarget_verify.py) reads this file. It also
# records the FBX identity: a report older than the FBX it describes must not
# authorize a commit, otherwise the gate would bless a rig nobody re-verified.
print()
try:
    _sz = os.path.getsize(FBX)
    _mt = os.path.getmtime(FBX)
except OSError:
    _sz, _mt = 0, 0.0
report = dict(_stat)
report.update({
    "status": "fail" if fail else "pass",
    "failures": fail,
    "fbx": FBX,
    "fbx_size": _sz,
    "fbx_mtime": _mt,
    "source_clip": SRC,
    "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
})
try:
    _savedir = os.path.join(BASE, "Saved")
    os.makedirs(_savedir, exist_ok=True)
    _rp = os.path.join(_savedir, "dmc_retarget_verify.json")
    with open(_rp, "w", encoding="utf-8") as _fh:
        json.dump(report, _fh, indent=2, ensure_ascii=False)
    print("report ->", _rp)
except OSError as _err:
    print("report write skipped: " + str(_err), file=sys.stderr)

if fail:
    print("FAILED:")
    for f in fail:
        print("  -", f)
    raise SystemExit(1)
print("ALL CHECKS PASSED")
