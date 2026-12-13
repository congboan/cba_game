import bpy
import sys
import math
import os
import numpy as np
from mathutils import Vector, Matrix, Quaternion

# Working directory for ReExtractor output. Override with DMC5_BUILD_DIR so the
# script is not pinned to one machine's absolute path.
BASE = os.environ.get("DMC5_BUILD_DIR") or r"E:/GitHub/ReExtractor/output/dmc5_build"
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SRC_GLBS = argv[0].split(";")
OUT_FBX = argv[1]
ANIM_NAME = argv[2]
BLEND = argv[3] if len(argv) > 3 else f"{BASE}/Nero_Mannequin.blend"
# TWIST=1 drives lowerarm_twist_01/02 at 1/3 and 2/3 of the wrist twist.
# Default off: the A/B in rebuild_char.py's twist-split comment shows it balloons
# the forearm once real bend is present. Off = identity = identical to folding the
# twist bones into lowerarm.
TWIST_ON = os.environ.get("TWIST", "0") == "1"

# ---------------------------------------------------------------- target skeleton
bpy.ops.wm.open_mainfile(filepath=BLEND)
tgt = bpy.data.objects["Armature"]
scene = bpy.context.scene
scene.render.fps = 60

tgt_rest = {b.name: b.matrix_local.copy() for b in tgt.data.bones}

# ---------------------------------------------------------------- source skeletons
def import_src(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before and o.type == 'ARMATURE']
    return new[0] if new else None

sources = []
for g in SRC_GLBS:
    a = import_src(g)
    if a:
        sources.append(a)
        print("source", g.split("/")[-1], "bones", len(a.data.bones))

# CORE mapping (same table as rebuild; DMC5 L_* = character's right side)
GAME_BONES = [
    ("root", "root"),
    ("Hip", "pelvis"), ("Waist", "spine_01"), ("Stomach", "spine_03"), ("Chest", "spine_05"),
    ("Neck", "neck_01"), ("Neck_Middle", "neck_02"), ("Head", "head"),
    ("L_Shoulder", "clavicle_r"), ("L_UpperArm", "upperarm_r"), ("L_Forearm", "lowerarm_r"), ("L_Hand", "hand_r"),
    ("L_IndexF1", "index_01_r"), ("L_IndexF2", "index_02_r"), ("L_IndexF3", "index_03_r"),
    ("L_MiddleF1", "middle_01_r"), ("L_MiddleF2", "middle_02_r"), ("L_MiddleF3", "middle_03_r"),
    ("L_RingF1", "ring_01_r"), ("L_RingF2", "ring_02_r"), ("L_RingF3", "ring_03_r"),
    ("L_PinkyF1", "pinky_01_r"), ("L_PinkyF2", "pinky_02_r"), ("L_PinkyF3", "pinky_03_r"),
    ("L_Thumb1", "thumb_01_r"), ("L_Thumb2", "thumb_02_r"), ("L_Thumb3", "thumb_03_r"),
    ("L_Thigh", "thigh_r"), ("L_Shin", "calf_r"), ("L_Foot", "foot_r"), ("L_Toe", "ball_r"),
    ("R_Shoulder", "clavicle_l"), ("R_UpperArm", "upperarm_l"), ("R_Forearm", "lowerarm_l"), ("R_Hand", "hand_l"),
    ("R_IndexF1", "index_01_l"), ("R_IndexF2", "index_02_l"), ("R_IndexF3", "index_03_l"),
    ("R_MiddleF1", "middle_01_l"), ("R_MiddleF2", "middle_02_l"), ("R_MiddleF3", "middle_03_l"),
    ("R_RingF1", "ring_01_l"), ("R_RingF2", "ring_02_l"), ("R_RingF3", "ring_03_l"),
    ("R_PinkyF1", "pinky_01_l"), ("R_PinkyF2", "pinky_02_l"), ("R_PinkyF3", "pinky_03_l"),
    ("R_Thumb1", "thumb_01_l"), ("R_Thumb2", "thumb_02_l"), ("R_Thumb3", "thumb_03_l"),
    ("R_Thigh", "thigh_l"), ("R_Shin", "calf_l"), ("R_Foot", "foot_l"), ("R_Toe", "ball_l"),
]

# DMC5's L_* bones sit on the character's LEFT (+X, it faces -Y), and the Mannequin rig
# names by anatomy too, so L_ must feed *_l. Keep this identical to rebuild_char.py or
# the animation lands on mirrored bones.
def _flip_side(name):
    if name.endswith("_r"):
        return name[:-2] + "_l"
    if name.endswith("_l"):
        return name[:-2] + "_r"
    return name


GAME_BONES = [(s, _flip_side(t)) for s, t in GAME_BONES]

bone_src = {}
for a in sources:
    for s, t in GAME_BONES:
        if s in a.data.bones and t in tgt.data.bones and t not in bone_src:
            bone_src[t] = (a, a.data.bones[s].matrix_local.copy())
pairs = [(s, t) for s, t in GAME_BONES if s in {b.name for a in sources for b in a.data.bones} and t in tgt.data.bones]
# rebuild pair list against the owning armature
pairs = []
for t, (a, rest) in bone_src.items():
    src_name = None
    for s, tt in GAME_BONES:
        if tt == t and s in a.data.bones:
            src_name = s
            break
    if src_name:
        pairs.append((src_name, t, a, rest))

print("mapped pairs", len(pairs))
# A clip exported through `animallmerged` ships Y-up while the character glb is
# Z-up, so every rest orientation differs by a constant 90 deg about X (Hip sits at
# (0,-1.11,-0.03) in the clip and (0,-0.03,1.11) in the character). dq below is a
# WORLD-space delta, so it has to be re-expressed in the target's world frame before
# it is stamped onto tgt_rest - otherwise every single bone inherits that 90 deg and
# the whole character lands rotated (measured: 93.3 deg drift, 2.5 m vertex error).
# The offset is recovered from the rest JOINT POSITIONS with Kabsch so bone roll
# differences cannot pollute it, and it comes out as identity for single-part clips
# like Nero's, leaving that build untouched.
R_FIX = None
if len(pairs) >= 3:
    P = np.array([list(rest.translation) for _, _, _, rest in pairs], dtype=np.float64)
    Q = np.array([list(tgt_rest[t].translation) for _, t, _, _ in pairs], dtype=np.float64)
    Pc, Qc = P - P.mean(0), Q - Q.mean(0)
    U, _s, Vt = np.linalg.svd(Pc.T @ Qc)
    _d = np.sign(np.linalg.det(Vt.T @ U.T))
    _R = Vt.T @ np.diag([1.0, 1.0, _d]) @ U.T
    _q = Matrix(_R.tolist()).to_quaternion()
    _ang = math.degrees(_q.angle)
    print(f"world frame fix: {_ang:.2f} deg  axis={[round(v, 3) for v in _q.axis]}")
    if _ang > 1.0:
        R_FIX = _q
    else:
        print("  rest poses already share a world frame; no correction applied")
if R_FIX is not None:
    # The offset belongs on the REST matrices, not on dq. animallmerged writes bind
    # poses in Y-up while its animation curves stay Z-up: the clip's Hip reads
    # (0,-1.11,-0.03) through matrix_local but (0.03, 0.02, 1.05) through
    # pose.bones[].matrix at the same instant. Conjugating dq instead leaves the
    # rotation correct but injects the whole rest vector as a root offset, which
    # drops the character 1.1 m below the floor. Re-expressing rest in the target
    # frame fixes both: dq becomes a genuine delta and shift becomes a real offset.
    print("  -> rest matrices re-expressed in the target frame")
    _FM = R_FIX.to_matrix().to_4x4()
    bone_src = {t: (a, _FM @ rest) for t, (a, rest) in bone_src.items()}
    pairs = [(s, t, a, _FM @ rest) for s, t, a, rest in pairs]
# A clip GLB only ships the bones its motion touches, so a target bone with no
# source counterpart would silently keep the rest pose for the whole bake. Name
# them instead of letting a short bone list look like a success.
_unmapped = [t for _, t in GAME_BONES if t in tgt.data.bones and t not in bone_src]
if _unmapped:
    print(f"UNMAPPED target bones ({len(_unmapped)}): {_unmapped}")

src_action = None
for a in sources:
    if a.animation_data and a.animation_data.action:
        src_action = a.animation_data.action
        scene = bpy.context.scene
        break

f0, f1 = 0, 34
for a in sources:
    if a.animation_data and a.animation_data.action:
        r = a.animation_data.action.frame_range
        f0, f1 = int(r[0]), int(r[1])
        break
print("frame range", f0, f1)
# bake_anim samples the SCENE range, not the action range; without this the FBX
# gets 250 frames of padding and UE rejects the file
scene.frame_start = f0
scene.frame_end = f1

action = bpy.data.actions.new(ANIM_NAME)
tgt.animation_data_create()
tgt.animation_data.action = action

ROOT_LIKE = {"root"}
HIP_SRC = bone_src.get("pelvis")

# ---------------------------------------------------------------- Y-up 动画通道修正
# 有些 clip 的**动画通道是 Y-up 而 bind 是 Z-up**，且发生在同一个 armature 内（对象变换是
# 单位矩阵，所以不是 obj.matrix_world 造成的）。上面用 rest 点集做的 Kabsch 完全看不到：
# rest 两边一致 → 判 0.00 度 → 不修正。后果分两层：
#   1) shift = pose - rest 把整个骨盆静止向量当成根位移 → 角色整体沉到地下 ~107/111 cm；
#   2) 每个骨的 dq = pose_q @ rest_q⁻¹ 带着 90° 帧误差 → 整具骨架的旋转塌缩到 root 附近。
# 判据：骨盆 rest 的主轴在 Z，而动画通道（首帧）的主轴在 Y。命中就把每个 pose 矩阵左乘
# (x,y,z)->(x,z,-y)，统一换到 rest 帧再算 dq / shift / foot-plant。
POSE_FIX = None
ROT_FIX = None
if HIP_SRC is not None:
    _harm0, _hrest0 = HIP_SRC
    _rz = _hrest0.translation.z
    scene.frame_set(f0)
    bpy.context.view_layer.update()
    _p0 = _harm0.pose.bones["Hip"].matrix.translation
    # 判据必须**只看竖直分量是否被换到 -Y 上**，不能只看「Y 分量比 Z 大」：
    # 有大量位移的动作（Vergil basic_012 的 Hip 跑到 y=3.94 m）会误命中，
    # 那样等于给正常 clip 平白加 90°，实测把它从 -32 cm 弄成 -539 cm。
    _sig = (abs(_rz) > 0.5
            and abs(_p0.y + _rz) < 0.35 * _rz
            and abs(_p0.z) < 0.35 * _rz)
    if _sig:
        _M = Matrix(((1.0, 0.0, 0.0, 0.0),
                     (0.0, 0.0, 1.0, 0.0),
                     (0.0, -1.0, 0.0, 0.0),
                     (0.0, 0.0, 0.0, 1.0)))
        POSE_FIX = _M
        # 平移通道是 Y-up 不代表旋转通道也是：有些 clip 只有 root/hip 的位移换了帧，
        # 骨骼旋转本来就在 rest 帧里。此时把 _M 也乘到旋转上会让每根骨多转 90°。
        # 两种假设各算一遍「所有映射骨的旋转偏离角之和」，取小的那个。
        _sum_raw = 0.0
        _sum_fix = 0.0
        for _s, _t, _a, _rest in pairs:
            _m = _a.pose.bones[_s].matrix
            _rq = _rest.to_quaternion().inverted()
            _sum_raw += (_m.to_quaternion() @ _rq).angle
            _sum_fix += ((_M @ _m).to_quaternion() @ _rq).angle
        ROT_FIX = _M if _sum_fix < _sum_raw else None
        print("Y-up animation channels detected (hip rest z=%.4f, pose y=%.4f, z=%.4f); "
              "translation fix=ON rotation fix=%s (angle sum raw=%.1f fix=%.1f rad)"
              % (_rz, _p0.y, _p0.z, "ON" if ROT_FIX is not None else "OFF", _sum_raw, _sum_fix))


def _pose_matrix(arm, bone, rotation=False):
    m = arm.pose.bones[bone].matrix
    fix = ROT_FIX if rotation else POSE_FIX
    return (fix @ m) if fix is not None else m


def _pose_translation(arm, bone):
    return _pose_matrix(arm, bone).translation



TWIST_CHAINS = [
    ("l", "lowerarm_l", "hand_l", "lowerarm_twist_01_l", "lowerarm_twist_02_l"),
    ("r", "lowerarm_r", "hand_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r"),
]
TWIST_BONES = [b for c in TWIST_CHAINS for b in c[3:]] if TWIST_ON else []

for f in range(f0, f1 + 1):
    scene.frame_set(f)
    for s, t, a, rest in pairs:
        # pure rotation: to_quaternion normalises away any scale in the glTF matrices
        dq = _pose_matrix(a, s, rotation=True).to_quaternion() @ rest.to_quaternion().inverted()
        target_q = dq @ tgt_rest[t].to_quaternion()
        pb = tgt.pose.bones[t]
        cur = pb.matrix
        pb.matrix = Matrix.Translation(cur.translation) @ target_q.to_matrix().to_4x4()
        bpy.context.view_layer.update()

    # root carries the crouch translation (plain positional difference, NOT matrix delta)
    if HIP_SRC is not None:
        harm, hrest = HIP_SRC
        shift = _pose_translation(harm, "Hip") - hrest.translation
        rb = tgt.pose.bones["root"]
        rb.matrix = Matrix.Translation(tgt_rest["root"].translation + shift) @ rb.matrix.to_3x3().to_4x4()
        bpy.context.view_layer.update()
        if f == f0:
            print(f"DEBUG hip rest={[round(v, 4) for v in hrest.translation]} "
                  f"pose={[round(v, 4) for v in _pose_translation(harm, 'Hip')]} "
                  f"shift={[round(v, 4) for v in shift]}")
            print(f"DEBUG pelvis now={[round(v, 4) for v in tgt.pose.bones['pelvis'].matrix.translation]}")

    # foot plant: drop root by the gap between source and target ankle height
    try:
        _fa = bone_src["foot_r"][0]
        sl = min(_pose_translation(_fa, "L_Foot").z, _pose_translation(_fa, "R_Foot").z)
        tl = min(tgt.pose.bones["foot_l"].matrix.translation.z,
                 tgt.pose.bones["foot_r"].matrix.translation.z)
        drop = tl - sl
        if drop > 1e-4:
            rb = tgt.pose.bones["root"]
            rb.matrix = Matrix.Translation((0, 0, -drop)) @ rb.matrix
            bpy.context.view_layer.update()
    except KeyError:
        pass

    # ---- drive the two Mannequin twist bones with the wrist's twist component
    # The source never animates Hand_twistX1/2/3 - it only uses them as static helpers
    # that spread the forearm's rotation along the limb. Mannequin has its own pair
    # (lowerarm_twist_01/02) doing that job, so give them 1/3 and 2/3 of the hand's
    # rotation about the forearm's LONG axis. Rotating about the bone's own local Y is
    # wrong here: the source hand bone points at +Z, not along the arm.
    for side, lower, hand, tw1, tw2 in (TWIST_CHAINS if TWIST_ON else []):
        fore = tgt.pose.bones[lower]
        hnd = tgt.pose.bones[hand]
        raise_axis = hnd.matrix.translation - fore.matrix.translation
        if raise_axis.length < 1e-6:
            continue
        raise_axis.normalize()
        q = (fore.matrix.to_quaternion().inverted() @ hnd.matrix.to_quaternion()).normalized()
        if q.w < 0.0:
            q = Quaternion((-q.w, -q.x, -q.y, -q.z))
        v = Vector((q.x, q.y, q.z))
        proj = raise_axis * v.dot(raise_axis)
        tw = Quaternion((q.w, proj.x, proj.y, proj.z))
        ang = 0.0
        if tw.magnitude > 1e-9:
            tw.normalize()
            if tw.w < 0.0:
                tw = Quaternion((-tw.w, -tw.x, -tw.y, -tw.z))
            ang = 2.0 * math.atan2(Vector((tw.x, tw.y, tw.z)).dot(raise_axis), tw.w)
        for bone, frac in ((tw1, 1.0 / 3.0), (tw2, 2.0 / 3.0)):
            pb = tgt.pose.bones[bone]
            m = pb.matrix.copy()
            head = m.translation.copy()
            m2 = Matrix.Rotation(ang * frac, 4, raise_axis) @ m
            m2.translation = head
            pb.matrix = m2
        bpy.context.view_layer.update()

    for _, t, _, _ in pairs:
        pb = tgt.pose.bones[t]
        pb.rotation_mode = 'QUATERNION'
        pb.keyframe_insert("rotation_quaternion", frame=f)
        if t in ROOT_LIKE:
            pb.keyframe_insert("location", frame=f)
    for t in TWIST_BONES:
        pb = tgt.pose.bones[t]
        pb.rotation_mode = 'QUATERNION'
        pb.keyframe_insert("rotation_quaternion", frame=f)

# ---------------------------------------------------------------- unit fix
# 目标：让导出的 FBX 里「骨骼位置就是厘米、root 骨 scale=1」，从而 UE 导入时不需要
# import_uniform_scale=100，也就不会有 100 倍的 root scale 污染 apply_auto_fbik 生成的 IK goal。
#
# 关键实证（2026-11-23）：
#   - 只改 scene.unit_settings.scale_length + global_scale 无效，导出器仍写 root scale=100；
#   - 只放大骨骼、不放大网格，Interchange 会直接拒绝（"nothing to import"）——
#     这就是本文件历史上那段 "x100 bone-position bake … produced no assets" 的真因；
#   - 骨骼 rest、目标网格顶点**同步** ×100 才成立，UE 端得到 root scale=1 且高度不变。
# 开关：DMC_EXPORT_CM=1 启用新格式；不设则保持旧的米制导出（回滚点）。
EXPORT_CM = os.environ.get('DMC_EXPORT_CM', '0') == '1'
CM = 100.0
if EXPORT_CM:
    bpy.ops.object.select_all(action='DESELECT')
    tgt.select_set(True)
    bpy.context.view_layer.objects.active = tgt

    # 1) 骨架 rest 乘 100（edit_bone.head/tail 是 armature 空间坐标，直接乘最可控；
    #    bpy.ops.transform.resize 会引入 armature 对象旋转，实测坐标会算错）
    bpy.ops.object.mode_set(mode='EDIT')
    for eb in tgt.data.edit_bones:
        eb.head = eb.head * CM
        eb.tail = eb.tail * CM
    bpy.ops.object.mode_set(mode='OBJECT')

    # 2) action 里的 location 曲线同步乘 100，否则烘焙采样出来仍是米制位移
    #    Blender 4.4+ 是 slotted action：action.fcurves 已不存在，曲线挂在
    #    action.layers[].strips[].channelbags[].fcurves 上（5.3 实测）。
    if tgt.animation_data and tgt.animation_data.action:
        act = tgt.animation_data.action
        if hasattr(act, 'fcurves'):
            curves = list(act.fcurves)
        else:
            curves = []
            for layer in act.layers:
                for strip in layer.strips:
                    for cb in strip.channelbags:
                        curves.extend(cb.fcurves)
        n_loc = 0
        for fc in curves:
            if fc.data_path.endswith('.location'):
                for kp in fc.keyframe_points:
                    kp.co[1] *= CM
                    kp.handle_left[1] *= CM
                    kp.handle_right[1] *= CM
                fc.update()
                n_loc += 1
        print("unit fix: scaled %d location fcurves (of %d total)" % (n_loc, len(curves)))

    # 3) 目标网格顶点乘 100（漏了这步 Interchange 会因为骨架与网格差 100 倍而拒绝）
    n_vert = 0
    for ob in bpy.data.objects:
        if ob.type == 'MESH' and ob.parent == tgt:
            for v in ob.data.vertices:
                v.co *= CM
            ob.data.update()
            n_vert += len(ob.data.vertices)
    # 4) 场景单位声明成厘米：数据已是厘米，若 unit scale 仍按「1 BU = 1 m」解释，
    #    导出器会再补 root scale=100（rebuild_char.py 漏这行时实测放大 100 倍）。
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = 0.01
    print("unit fix: scaled %d vertices; pelvis at %s; unit scale_length=%s" % (
        n_vert, tgt.data.bones["pelvis"].head_local,
        bpy.context.scene.unit_settings.scale_length))
else:
    bpy.ops.object.select_all(action='DESELECT')
    tgt.select_set(True)
    bpy.context.view_layer.objects.active = tgt
    print("bone positions left in metres; pelvis at", tgt.data.bones["pelvis"].head_local)

# drop the source arms, but KEEP the target mesh: a skeleton-only FBX makes
# Interchange report "no valid Skeleton" and produce no assets at all
for a in sources:
    a.select_set(False)
for m in bpy.data.objects:
    if m.type == 'MESH':
        m.select_set(False)
for m in bpy.data.objects:
    if m.type == 'MESH' and m.parent == tgt:
        m.select_set(True)

# 单位 ×100 一律在 UE 侧做（import_anim.py 的 import_uniform_scale=100），
# 不要在这里缩放 location 曲线。这里曾经有过一段 DMC5_ANIM_TRANSLATION_SCALE
# （默认 100），但它与导入端的 ×100 是同一件事的两条路，同时开启会变成 ×10000；
# 而导入端那条已经用 head 世界 Z = 169.33 验收过，所以留导入端、删这条。
# 判定："动画比骨骼小 100 倍" 要修 import_anim.py，不要修本脚本。

_fbx_kw = dict(
    filepath=OUT_FBX,
    # 保持 1.0（回滚过一次实验）：实测想用「导出端烘厘米 + 关单位缩放」把骨骼 scale 做成 1
    # 走不通 —— global_scale=100 / apply_unit_scale=False / apply_scale_options='FBX_SCALE_NONE'
    # / 导出前 transform_apply 放大 100 倍，四种组合都导致 UE 侧再翻 100 倍（194 -> 19439 甚至
    # 1943935）。Blender 的 FBX 导出器与本机 UE 对单位/节点缩放的解释不一致，无法产出
    # 「数值厘米 + 骨骼 scale=1」的文件。现状（位置厘米 + 骨骼 scale=100）在 UE 内部是自洽的：
    # get_ref_pose_transform_of_bone 返回的 pelvis z 就是 111cm，scale 只影响子级相对缩放与
    # 复制给 IK goal 的变换（后者已用 goal scale=100 + GoalSize=0.07 补偿）。
    global_scale=1.0,
    add_leaf_bones=False,
    use_selection=True,
    bake_anim=True,
    bake_anim_step=1.0,
    bake_anim_simplify_factor=0.0,
    bake_anim_use_all_actions=False,
    bake_anim_use_nla_strips=False,
    bake_anim_force_startend_keying=True,
    mesh_smooth_type='OFF',
)
# 骨骼轴向必须与骨架 FBX 的导出参数一致。默认 (Y/X) 配套 rebuild_char.py 的默认
# 导出；骨架若用 primary=X / secondary=Z 导出（ORIENT=uefn 路径），动画也必须用
# 同一组，否则 bind 与 anim 在 UE 里落到两套映射上，蒙皮乘积会偏一个恒定角
# （实测 120°，且逐骨看不出来，只有 M_pose * conj(M_bind) 能显形）。
if os.environ.get("BONE_AXES", "") == "XZ":
    _fbx_kw.update(primary_bone_axis='X', secondary_bone_axis='Z')
bpy.ops.export_scene.fbx(**_fbx_kw)
print("exported", OUT_FBX)
print("DONE_RETARGET")
