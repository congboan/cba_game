"""Import DMC baked animation FBX into UE: animation-only, exact asset name, correct units.

Three constraints must hold at once, and only this combination satisfies all of them:

  1. one asset per file -- `FBXIT_ANIMATION` + `import_mesh=False` produces just an
     AnimSequence, named exactly `destination_name` (no `_Anim` suffix, no SkeletalMesh,
     no materials, no PhysicsAsset). The Interchange animation-only path
     (`bImportOnlyAnimations=True`, i.e. CBADevToolset.ImportAnimationOnly) also yields one
     asset but silently drops the unit conversion.
  2. correct units -- the baked FBX stores bone translations in metres while declaring
     `UnitScaleFactor=1.0` (centimetres), so the importer must apply x100. `import_uniform_scale`
     on the anim/skeletal import data does exactly that. Verified against a manual Interchange
     import of the same FBX: head world Z 169.33 both ways.
  3. existing skeleton -- `ui.skeleton` binds to SK_Nero_Mannequin; auto-select is never used.

Measured matrix (pl0000_move_000.fbx, 0.5 s, head world Z):
    169.33  manual Interchange import / this path with scale=100
    169.33  SkeletalMeshToolset.ImportFile (also 1 extra SkeletalMesh per file)
    1.69    this path with scale=1 / Interchange animation-only / ImportAnimationOnly

Run it through the editor's Python channel (MCP `execute_python`), not standalone:
`exec(compile(open(<this file>).read(), <this file>, 'exec'))`.

Paths are machine-specific and deliberately NOT hardcoded. Ask the user for them before the
first run of a session (they differ per machine), then set:
    DMC5_BAKED_DIR   required  folder holding retarget_char.py output (*.fbx)
    DMC_SKEL         optional  default /DMC_V_Assets/Mannequin/Nero/SK_Nero_Mannequin
    DMC_ANIM_ROOT    optional  default /DMC_V_Assets/Mannequin/Nero/Animations
Runtime state (progress / report) goes to the project's Saved/ dir, which is gitignored.
"""

import json
import os
import re
import time

import unreal


def _env(name, default=None):
    return os.environ.get(name) or default


def _project_saved_dir():
    """UE 返回的是相对引擎 Binaries 的路径（如 ../../../../<Project>/Saved/），必须转成绝对路径。"""
    try:
        raw = unreal.Paths.project_saved_dir()
        full = unreal.Paths.convert_relative_path_to_full(raw)
        return full.rstrip('/\\')
    except Exception:
        return os.getcwd()


SKILL_DIR = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else \
    os.path.join(_project_saved_dir(), '..', '.workbuddy', 'skills', 'dmc-retarget', 'scripts')

# 机器相关路径一律不写死：换机器时由用户提供，缺失即报错（见 scan()）。
FBX_DIR = _env('DMC5_BAKED_DIR')
# 角色相关：Nero / Dante / Vergil 各一套，全部可由环境变量覆盖。
# 换角色时**必须**同时改 SOURCE_PREFIX 与 ASSET_PREFIX，否则动作名表查不到、
# 资产会以序号命名；SKEL/ANIM_ROOT/STATE_TAG 不改则会把进度写进别的角色的账本。
SKEL_PATH = _env('DMC_SKEL', '/DMC_V_Assets/Mannequin/Nero/SK_Nero_Mannequin')
ANIM_ROOT = _env('DMC_ANIM_ROOT', '/DMC_V_Assets/Mannequin/Nero/Animations')
SOURCE_PREFIX = _env('DMC_SOURCE_PREFIX', 'pl0000_')
ASSET_PREFIX = _env('DMC_ASSET_PREFIX', 'AS_Nero_')
SKELETON_NAME = SKEL_PATH.rsplit('/', 1)[-1]
STATE_TAG = _env('DMC_STATE_TAG', '')
ROLE_NAME = _env('DMC_ROLE', 'nero')

# 动作名表：优先用 skill 内随版本走的快照，其次是运行期现生成的
MOTION_NAMES_CANDIDATES = [
    _env('DMC_MOTION_NAMES') or os.path.join(SKILL_DIR, 'motion_names_%s.json' % ROLE_NAME),
    os.path.join(_project_saved_dir(), 'motion_names_%s.json' % ROLE_NAME),
    os.path.join(_project_saved_dir(), 'motion_names.json'),
]

STATE_DIR = _project_saved_dir()
_SUFFIX = ('_' + STATE_TAG) if STATE_TAG else ''
PROGRESS_FILE = os.path.join(STATE_DIR, 'imported_v3%s.txt' % _SUFFIX)
REPORT_FILE = os.path.join(STATE_DIR, 'imported_v3_report%s.json' % _SUFFIX)

# 烘焙产物有两种格式，导入缩放必须配套，否则差 100 倍：
#   - 旧格式（DMC_EXPORT_CM 未设）：FBX 里是米制数值 + 厘米声明 → 这里补 100；
#     副作用是 UE 端 root 骨 scale=100，apply_auto_fbik 会把它复制给 IK goal。
#   - 新格式（DMC_EXPORT_CM=1 烘焙）：FBX 里已经是厘米数值 → 这里用 1；
#     root 骨 scale=1，IK goal 不再被污染。
IMPORT_UNIFORM_SCALE = float(_env('DMC_IMPORT_SCALE', '100'))
# 每次 execute_python 调用处理多少个文件。编辑器在调用期间是冻结的，所以这个值
# 决定单次卡顿时长（约 2 秒/个）；全量导入靠反复调用推进，不是一次跑完。
BATCH_LIMIT = int(_env('DMC_BATCH_LIMIT', '20'))
ONLY_FILES = []
# 单位自检阈值：head↔pelvis 距离（cm）。正常 60~70，×100 丢掉时是 0.6~0.7。
MIN_TORSO_CM = 20.0
# 单独留一份 head 世界 Z 作诊断记录，**不参与判定**。见 pose_metrics 的注释。
MIN_HEAD_Z = 50.0
# 源帧数不超过这个值的片段不值得导入：FBX 里只剩一两个关键帧，Interchange 会拒绝。
MIN_SOURCE_FRAMES = 3
# 只导入「已经落盘一段时间」的 FBX。烘焙与导入并行时，Blender 正在写的那个文件
# 在目录里已经可见，直接读会拿到半成品。默认 0 = 不过滤（烘焙全部结束后再导入时用）。
MIN_AGE_S = float(_env('DMC_MIN_AGE_S', '0'))


def split_stem(stem):
    body = stem[len(SOURCE_PREFIX):] if stem.startswith(SOURCE_PREFIX) else stem
    head, _, tail = body.rpartition('_')
    if not head:
        return body, '', body
    return head, tail, body


def display_motlist(key):
    parts = []
    for segment in key.split('_'):
        if segment.isdigit():
            parts.append(segment)
        elif len(segment) <= 2:
            parts.append(segment.upper())
        else:
            parts.append(segment.capitalize())
    return ''.join(parts)


def load_motion_names():
    """motlist stem -> { "<motion index>": {name, frames, fps} }. Cached per process."""
    cached = globals().get('_MOTION_NAMES')
    if cached is not None:
        return cached
    table = {}
    for path in MOTION_NAMES_CANDIDATES:
        if os.path.exists(path):
            with open(path, 'r', encoding='utf-8') as handle:
                table = json.load(handle)
            break
    globals()['_MOTION_NAMES'] = table
    return table


def sanitize(name):
    cleaned = re.sub(r'[^A-Za-z0-9_\-]', '_', name)
    cleaned = re.sub(r'_+', '_', cleaned).strip('_')
    return cleaned or 'Motion'


def plan(fbx_path):
    """Resolve destination folder + asset name from the baked file name.

    Folder keeps the 22-way motlist split; the asset name uses the motion's real name, matching
    the one asset that was already accepted: `pl0000_BR_Reload` -> `AS_Nero_BR_Reload`.
    Falls back to `AS_Nero_<Group>_<index>` only when the motlist lookup has no entry.
    """
    stem = os.path.splitext(os.path.basename(fbx_path))[0]
    key, motion, _ = split_stem(stem)
    group = display_motlist(key)
    folder = '%s/%s' % (ANIM_ROOT, group)

    table = load_motion_names()
    entry = None
    motlist_key = None
    if motion.isdigit():
        for candidate in (SOURCE_PREFIX + key, key):
            if candidate in table:
                motlist_key = candidate
                entry = (table.get(candidate) or {}).get(str(int(motion)))
                if entry:
                    break
    if not entry or not entry.get('name') or entry['name'] == '?':
        return folder, '%s%s_%s' % (ASSET_PREFIX, group, motion)

    real = re.sub(r'^(pl|em)\d{3,4}_', '', entry['name'])
    # DMC5 的 motlist 内部本来就有重名动作：同名是不同变体（角度/左右/入切），
    # 直接用动作名会让后导入的覆盖先导入的。实测全量里有 5 组：
    # Damage_Away_Fly / Walk_Start_180 / Run_Start_0R / Dash_loop / RQ_EX_Batto_to_Twist_Idle。
    # 仅当同 motlist 内确实重名时才追加序号，避免把所有资产都拖上后缀。
    if motlist_key is not None:
        twins = [i for i, e in (table.get(motlist_key) or {}).items()
                 if e.get('name') and e['name'] != '?'
                 and re.sub(r'^(pl|em)\d{3,4}_', '', e['name']) == real]
        if len(twins) > 1:
            return folder, '%s%s_%s' % (ASSET_PREFIX, sanitize(real), motion)
    return folder, ASSET_PREFIX + sanitize(real)


def load_progress():
    if not os.path.exists(PROGRESS_FILE):
        return set()
    with open(PROGRESS_FILE, 'r', encoding='utf-8') as handle:
        return {line.strip() for line in handle if line.strip()}


def mark_done(fbx_name):
    os.makedirs(STATE_DIR, exist_ok=True)
    with open(PROGRESS_FILE, 'a', encoding='utf-8') as handle:
        handle.write(fbx_name + '\n')


def scan():
    if not FBX_DIR:
        raise RuntimeError(
            'DMC5_BAKED_DIR 未设置。这是机器相关的输入，必须先向用户确认：'
            'retarget_char.py 的产物目录（含 *.fbx）在哪，然后 os.environ["DMC5_BAKED_DIR"]=<该路径>')
    if not os.path.isdir(FBX_DIR):
        raise RuntimeError('DMC5_BAKED_DIR 不是目录: %s' % FBX_DIR)
    files = [os.path.join(FBX_DIR, e) for e in sorted(os.listdir(FBX_DIR))
             if e.lower().endswith('.fbx')]
    if MIN_AGE_S > 0:
        cutoff = time.time() - MIN_AGE_S
        files = [f for f in files if os.path.getmtime(f) <= cutoff]
    # 超短片段（源里 0~3 帧）必须在**进 Interchange 之前**排除，不能等它产不出资产再判失败。
    # 实测 `pl0000_GT_Wire_Hellbound_Fly_loop`（RangeEnd=1/60，RawTrack 三组 Keys 全 Empty）
    # 会让 InterchangeAnimSequenceFactory.cpp:632 触发断言（Exception 0x80000003），
    # 把整个编辑器停住——批量导入会看起来像卡死。Nero 全集里这类有 16 个。
    too_short = []
    kept = []
    for fbx in files:
        frames = source_frames(fbx)
        if frames is not None and frames <= MIN_SOURCE_FRAMES:
            too_short.append(os.path.basename(fbx))
        else:
            kept.append(fbx)
    globals()['TOO_SHORT_FILES'] = too_short
    files = kept
    if ONLY_FILES:
        wanted = set(ONLY_FILES)
        files = [f for f in files if os.path.basename(f) in wanted]
    return files


def build_options(skeleton):
    ui = unreal.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.import_mesh = False
    ui.import_as_skeletal = True
    ui.import_animations = True
    ui.import_materials = False
    ui.import_textures = False
    ui.create_physics_asset = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    ui.original_import_type = unreal.FBXImportType.FBXIT_ANIMATION
    ui.skeleton = skeleton
    # Python 属性名没有 b_ 前缀（C++ UPROPERTY 带 b_，Python 反射去掉）
    for holder in ('anim_sequence_import_data', 'skeletal_mesh_import_data'):
        data = ui.get_editor_property(holder)
        data.set_editor_property('convert_scene_unit', True)
        data.set_editor_property('import_uniform_scale', IMPORT_UNIFORM_SCALE)
    return ui


def pose_metrics(anim):
    """返回 (torso_cm, head_world_z)。

    单位判据必须是 head↔pelvis 的距离，不能用 head 的世界 Z：
      - 采样点要随动画长度收缩。取固定 0.5 s 时，短于 0.5 s 的片段会越界，pose 全 0，
        实测把 5 帧的 `Jump_Wall_*` 全判成「单位丢失」。
      - head 的世界 Z 本身受动作影响。滑翔/翻滚/落地类片段里角色在空中或贴地，
        实测 `Glide_Fly` 的 head Z 走到 -19.88、`Landing_U-body` 全程 -150 以下。
    而躯干长度只由骨架尺度决定：实测正确导入时 61.9~66.6 cm，姿势无关；
    若 ×100 丢了会是 0.6~0.7，差两个数量级，不存在灰区。
    """
    try:
        length = anim.get_play_length()
        sample_t = min(0.5, max(0.0, length) * 0.5)
        opts = unreal.AnimPoseEvaluationOptions()
        pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, sample_t, opts)
        head = unreal.AnimPoseExtensions.get_bone_pose(
            pose, 'head', unreal.AnimPoseSpaces.WORLD).translation
        pelvis = unreal.AnimPoseExtensions.get_bone_pose(
            pose, 'pelvis', unreal.AnimPoseSpaces.WORLD).translation
        torso = ((head.x - pelvis.x) ** 2 + (head.y - pelvis.y) ** 2
                 + (head.z - pelvis.z) ** 2) ** 0.5
        return round(torso, 2), round(head.z, 2)
    except Exception:
        return None, None


def head_world_z(anim):
    return pose_metrics(anim)[1]


def source_frames(fbx_path):
    """从动作名表取该 motion 的源帧数；查不到返回 None。"""
    stem = os.path.splitext(os.path.basename(fbx_path))[0]
    key, motion, _ = split_stem(stem)
    if not motion.isdigit():
        return None
    table = load_motion_names()
    for candidate in (SOURCE_PREFIX + key, key):
        entry = (table.get(candidate) or {}).get(str(int(motion)))
        if entry:
            return entry.get('frames')
    return None


def import_one(fbx_path, skeleton, tools=None):
    folder, name = plan(fbx_path)
    if tools is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
    unreal.EditorAssetLibrary.make_directory(folder)

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = build_options(skeleton)
    tools.import_asset_tasks([task])

    target = '%s/%s' % (folder, name)
    if not unreal.EditorAssetLibrary.does_asset_exist(target):
        # 源里 0~3 帧的 loop 片段在 FBX 里只有一两个关键帧，Interchange 直接报
        # `There was nothing to import from the provided source data` 并产不出任何资产
        # （实测 pl0000_Jump_Vertical_Fly_loop 只有 2 帧）。这不是导入失败，是源数据
        # 没有可播放内容 —— 记为 SKIP_SHORT，别让它反复重试也占着 failed 计数。
        frames = source_frames(fbx_path)
        short = frames is not None and frames <= MIN_SOURCE_FRAMES
        return {'fbx': os.path.basename(fbx_path),
                'status': 'SKIP_SHORT' if short else 'FAIL_NO_ASSET',
                'target': target, 'frames': frames}

    asset = unreal.load_asset(target)
    if asset is None or asset.get_class().get_name() != 'AnimSequence':
        return {'fbx': os.path.basename(fbx_path), 'status': 'FAIL_CLASS',
                'target': target, 'class': asset.get_class().get_name() if asset else None}

    skeleton_asset = asset.get_editor_property('skeleton')
    skeleton_name = skeleton_asset.get_name() if skeleton_asset else None
    torso, z = pose_metrics(asset)
    row = {'fbx': os.path.basename(fbx_path), 'status': 'OK', 'asset': target,
           'skeleton': skeleton_name, 'torso_cm': torso, 'head_z': z,
           'length_s': round(asset.get_play_length(), 4)}
    if skeleton_name != SKELETON_NAME:
        row['status'] = 'FAIL_SKELETON'
    elif torso is None or torso < MIN_TORSO_CM:
        row['status'] = 'FAIL_SCALE'
    return row


def main():
    started = time.time()
    # 命名依赖动作名映射；缺失时 plan() 会静默退回序号命名，那样就违背了「用动作名」的约定。
    if not load_motion_names():
        raise RuntimeError('motion names table missing: copy motion_names_nero.json into the '
                           'skill scripts dir, or run scripts/dump_motion_names.sh')
    skeleton = unreal.load_asset(SKEL_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    files = scan()
    done = load_progress()
    pending = [f for f in files if os.path.basename(f) not in done]
    batch = pending[:BATCH_LIMIT]

    report = {'discovered': len(files), 'already': len(files) - len(pending),
              'too_short': list(globals().get('TOO_SHORT_FILES', [])),
              'batch': len(batch), 'ok': [], 'skipped': [], 'failed': []}
    for fbx_path in batch:
        row = import_one(fbx_path, skeleton, tools)
        if row['status'] == 'OK':
            report['ok'].append(row)
        elif str(row['status']).startswith('SKIP'):
            report['skipped'].append(row)
        else:
            report['failed'].append(row)
        # 失败也记进度：同一批重跑时不该反复卡在同一条
        mark_done(row['fbx'])

    report['elapsed_s'] = round(time.time() - started, 1)
    report['remaining'] = len(pending) - len(batch)
    with open(REPORT_FILE, 'w', encoding='utf-8') as handle:
        json.dump(report, handle, ensure_ascii=False, indent=1)
    print('COUNTS %s' % json.dumps({'ok': len(report['ok']), 'failed': len(report['failed']),
                                    'remaining': report['remaining'],
                                    'elapsed_s': report['elapsed_s']}, ensure_ascii=False))
    if report['failed']:
        print('FAILED %s' % json.dumps(report['failed'], ensure_ascii=False))
    return report


# 驱动器（import_driver.py）会把它改成 False 再 exec，以复用 import_one 而不自动跑批。
RUN_NOW = True


if RUN_NOW:
    main()
