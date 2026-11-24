"""UE 内重建流水线（分阶段、幂等）。三个角色：Nero / Dante / Vergil。

前置（不在本脚本内）：
  1. rebuild_skeletons.py   重烤三套骨架 FBX（厘米格式，DMC_EXPORT_CM=1）
  2. rebuild_animations.py  重烤全部动画 FBX（--export-cm）
  3. 骨架导入完之后再跑本脚本的 cleanup/import_skel，然后用 import_driver.py 导动画

用法（编辑器内 execute_python）：
    import os
    os.environ['REBUILD_STAGE'] = 'all'
    p = r'E:/Unreal Projects/cba_game/.workbuddy/skills/dmc-retarget/scripts/rebuild_in_editor.py'
    exec(compile(open(p, encoding='utf-8').read(), p, 'exec'))

STAGE 取值：
    cleanup      删旧资产（IK / PHYS / SKM / SK / Animations 目录）
    import_skel  Interchange 导入骨架 -> 清理附带材质 -> Skeleton 改名 SK_<Role>
    materials    按 MI_<Role>_<slot> 重绑材质槽
    physics      create_physics_asset -> 改名 PHYS_<Role>_Mannequin -> 赋给 SKM
    ik           建 IK Rig（临时名+rename）-> set_skeletal_mesh -> pelvis root
                 -> 从 IK_UEFN_Mannequin 复制 30 条链 -> apply_auto_fbik -> 手部 rotation_alpha=0
    verify       汇总验收（骨骼 scale / 纯网格 bounds / IK / 材质 / 物理 / 动画数）
    all          除动画导入外的全部阶段

判据（verify 会打印）：
    - 全部骨骼 scale == 1.0（厘米格式骨架的特征）
    - 纯网格蒙皮后最低点在 ±2 cm 内（旧米制格式是 -13 ~ -20）
    - IK goal 的 Transform.scale == 1（旧格式是 100）
    - 材质槽无 WorldGridMaterial（Nero 的 m_handR 槽历史上本就是空，允许 1 个）
"""
import unreal
import json
import os

BASE = '/DMC_V_Assets/Mannequin'
ROLES = ['Nero', 'Dante', 'Vergil']
FBX_DIR = 'E:/GitHub/ReExtractor/output/dmc5_build'
SAVED = 'E:/Unreal Projects/cba_game/Saved'
UEFN_RIG = '/Game/Characters/UEFN_Mannequin/Rigs/IK_UEFN_Mannequin'
STAGE = os.environ.get('REBUILD_STAGE', 'all')

report = {'stage': STAGE, 'steps': {}}


def _paths(role):
    folder = '%s/%s' % (BASE, role)
    return {
        'folder': folder,
        'skm': '%s/SKM_%s_Mannequin' % (folder, role),
        'skel': '%s/SK_%s_Mannequin' % (folder, role),
        'phys': '%s/PHYS_%s_Mannequin' % (folder, role),
        'rig': '%s/Rigs/IK_%s_Mannequin' % (folder, role),
        'anims': '%s/Animations' % folder,
        'fbx': '%s/%s_Mannequin.fbx' % (FBX_DIR, role),
    }


def _save(obj_path):
    unreal.EditorAssetLibrary.save_asset(obj_path)


# ---------------------------------------------------------------- cleanup
def stage_cleanup():
    out = {'deleted': [], 'failed': [], 'dirs': []}
    for role in ROLES:
        p = _paths(role)
        if unreal.EditorAssetLibrary.does_directory_exist(p['anims']):
            out['dirs'].append({p['anims']: unreal.EditorAssetLibrary.delete_directory(p['anims'])})
        for key in ('rig', 'phys', 'skm', 'skel'):
            if not unreal.EditorAssetLibrary.does_asset_exist(p[key]):
                continue
            ok = unreal.EditorAssetLibrary.delete_asset(p[key])
            (out['deleted'] if ok else out['failed']).append(p[key])
    return out


# ---------------------------------------------------------------- import_skel
def stage_import_skel():
    """用 AssetImportTask（options=None -> Interchange 管线）导入骨架。

    实测与 SkeletalMeshToolset.ImportFile 结果一致：root scale=1、pelvis 111.0、高 194.39。
    options=None 无法关掉材质，会附带生成一堆 m_* 材质，导入后清掉即可。
    """
    out = {}
    at = unreal.AssetToolsHelpers.get_asset_tools()
    ar = unreal.AssetRegistryHelpers.get_asset_registry()

    for role in ROLES:
        p = _paths(role)
        rec = {}
        unreal.EditorAssetLibrary.make_directory(p['folder'])

        task = unreal.AssetImportTask()
        task.filename = p['fbx']
        task.destination_path = p['folder']
        task.destination_name = 'SKM_%s_Mannequin' % role
        task.automated = True
        task.replace_existing = True
        task.save = True
        task.options = None
        at.import_asset_tasks([task])
        rec['imported'] = len(task.get_editor_property('imported_object_paths'))

        # 清掉随网格带进来的材质/贴图（材质统一用 /DMC_V_Assets/Materials 下的 MI_*）
        junk = []
        for d in ar.get_assets_by_path(p['folder'], recursive=False):
            if str(d.asset_class_path.asset_name) in ('Material', 'MaterialInstanceConstant', 'Texture2D'):
                path = str(d.package_name)
                if unreal.EditorAssetLibrary.delete_asset(path):
                    junk.append(path.split('/')[-1])
        rec['junk_removed'] = len(junk)

        # Skeleton 改名：自动名是 <SKM>_Skeleton
        auto = p['skm'] + '_Skeleton'
        if unreal.EditorAssetLibrary.does_asset_exist(auto) and not unreal.EditorAssetLibrary.does_asset_exist(p['skel']):
            rec['renamed'] = unreal.EditorAssetLibrary.rename_asset(auto, p['skel'])
        else:
            rec['renamed'] = 'skip'

        skm = unreal.load_asset(p['skm'])
        skel = unreal.load_asset(p['skel'])
        rec['skeleton'] = skel.get_name() if skel else None
        if skel:
            pose = skel.get_reference_pose()
            t = pose.get_bone_pose('root', unreal.AnimPoseSpaces.WORLD)
            if isinstance(t, tuple):
                t = t[0]
            rec['root_scale'] = round(t.scale3d.x, 3)
        if skm:
            rec['height_cm'] = round(skm.get_bounds().box_extent.z * 2, 2)
        out[role] = rec
    return out


# ---------------------------------------------------------------- materials
def stage_materials():
    out = {}
    for role in ROLES:
        p = _paths(role)
        skm = unreal.load_asset(p['skm'])
        if skm is None:
            out[role] = 'skm missing'
            continue
        rebuilt, missing = [], []
        for slot in skm.get_editor_property('materials'):
            slot_name = str(slot.get_editor_property('material_slot_name'))
            mi = unreal.load_asset('/DMC_V_Assets/Materials/MI_%s_%s' % (role, slot_name))
            if mi is None:
                missing.append(slot_name)
                mi = slot.get_editor_property('material_interface')
            entry = unreal.SkeletalMaterial()
            entry.set_editor_property('material_interface', mi)
            entry.set_editor_property('material_slot_name', slot_name)
            rebuilt.append(entry)
        # SkeletalMesh 没有 set_material()，只能整体重写数组；slot_name 必须保留
        skm.set_editor_property('materials', rebuilt)
        _save(p['skm'])
        names = [m.get_editor_property('material_interface').get_name()
                 if m.get_editor_property('material_interface') else None
                 for m in skm.get_editor_property('materials')]
        out[role] = {'slots': len(rebuilt), 'missing': missing,
                     'grid_left': sum(1 for n in names if n == 'WorldGridMaterial')}
    return out


# ---------------------------------------------------------------- physics
def stage_physics():
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    out = {}
    for role in ROLES:
        p = _paths(role)
        skm = unreal.load_asset(p['skm'])
        if skm is None:
            out[role] = 'skm missing'
            continue
        rec = {}
        if not unreal.EditorAssetLibrary.does_asset_exist(p['phys']):
            pa = sub.create_physics_asset(skm)
            src = pa.get_path_name().split('.')[0] if pa else None
            if src and src != p['phys']:
                unreal.EditorAssetLibrary.rename_asset(src, p['phys'])
            rec['created'] = src
        else:
            rec['created'] = 'already'
        pa = unreal.load_asset(p['phys'])
        if pa:
            sub.assign_physics_asset(skm, pa)
            skm.set_editor_property('physics_asset', pa)
            _save(p['skm'])
            rec['ref'] = skm.get_editor_property('physics_asset').get_name()
        out[role] = rec
    return out


# ---------------------------------------------------------------- ik
def _uefn_chains():
    """从 IK_UEFN_Mannequin 读 30 条链的真实骨骼名。

    不要用 str(BoneReference) 存盘——那会得到 <Struct 'BoneReference' (0x...)>，
    按它加链会全部失败且不报错。必须取 bone_name。
    """
    rig = unreal.load_asset(UEFN_RIG)
    ctrl = unreal.IKRigController.get_controller(rig)

    def bref(v):
        try:
            return str(v.get_editor_property('bone_name'))
        except Exception:
            return str(v)

    chains = []
    for bc in ctrl.get_retarget_chains():
        chains.append({
            'name': str(bc.get_editor_property('chain_name')),
            'start': bref(bc.get_editor_property('start_bone')),
            'end': bref(bc.get_editor_property('end_bone')),
            'goal': str(bc.get_editor_property('ik_goal_name')),
            'root': str(ctrl.get_retarget_root()),
        })
    return chains


def stage_ik():
    template = _uefn_chains()
    at = unreal.AssetToolsHelpers.get_asset_tools()
    out = {'template_chains': len(template), 'roles': {}}

    for role in ROLES:
        p = _paths(role)
        rec = {}
        unreal.EditorAssetLibrary.make_directory('%s/Rigs' % p['folder'])

        rig = unreal.load_asset(p['rig'])
        if rig is None:
            # 用刚删除的资产名直接 create_asset 会返回 None（AssetRegistry 有残留占用），
            # 必须先建临时名再 rename
            folder = '%s/Rigs' % p['folder']
            tmp_name = 'IK_Tmp_%s' % role
            tmp_path = '%s/%s' % (folder, tmp_name)
            rig = at.create_asset(tmp_name, folder, unreal.IKRigDefinition.static_class(),
                                  unreal.IKRigDefinitionFactory())
            if rig:
                unreal.EditorAssetLibrary.save_asset(tmp_path)
                unreal.EditorAssetLibrary.rename_asset(tmp_path, p['rig'])
                rig = unreal.load_asset(p['rig'])
        rec['created'] = rig.get_name() if rig else None
        if rig is None:
            out['roles'][role] = 'create failed'
            continue

        skm = unreal.load_asset(p['skm'])
        ctrl = unreal.IKRigController.get_controller(rig)
        if skm:
            # 只设 ivar preview_skeletal_mesh 不够，必须走 controller，
            # 否则 set_retarget_root 会报 Bone does not exist: pelvis
            ctrl.set_skeletal_mesh(skm)
        if str(ctrl.get_retarget_root()) != 'pelvis':
            ctrl.set_retarget_root('pelvis')

        for bc in list(ctrl.get_retarget_chains()):
            ctrl.remove_retarget_chain(str(bc.get_editor_property('chain_name')))

        errors = []
        for c in template:
            goal = c['goal'] if c['goal'] and c['goal'] != 'None' else ''
            try:
                ctrl.add_retarget_chain(c['name'], c['start'], c['end'], goal)
            except Exception as exc:
                errors.append('%s: %s' % (c['name'], str(exc)[:60]))

        # add_new_goal / add_solver 的 Python 绑定会静默失败，只有 apply_auto_fbik 生效
        if ctrl.get_num_solvers() == 0:
            rec['fbik'] = bool(ctrl.apply_auto_fbik())
        else:
            rec['fbik'] = 'already'
        for g in ctrl.get_all_goals():
            if 'Hand' in str(g.get_editor_property('goal_name')):
                g.set_editor_property('rotation_alpha', 0.0)

        _save(p['rig'])

        rig2 = unreal.load_asset(p['rig'])
        ctrl2 = unreal.IKRigController.get_controller(rig2)
        rec['chains'] = len(ctrl2.get_retarget_chains())
        rec['errors'] = errors[:5]
        rec['goals'] = {str(g.get_editor_property('goal_name')):
                        round(ctrl2.get_goal_current_transform(
                            str(g.get_editor_property('goal_name'))).scale3d.x, 3)
                        for g in ctrl2.get_all_goals()}
        rec['solvers'] = [str(ctrl2.get_solver_name(i)) for i in range(ctrl2.get_num_solvers())]
        out['roles'][role] = rec
    return out


# ---------------------------------------------------------------- verify
def stage_verify():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    out = {}
    spawned = []
    for role in ROLES:
        p = _paths(role)
        rec = {}
        skm = unreal.load_asset(p['skm'])
        skel = unreal.load_asset(p['skel'])
        rig = unreal.load_asset(p['rig'])

        if skel:
            pose = skel.get_reference_pose()
            rec['bones'] = {}
            for bn in ('root', 'pelvis', 'foot_l', 'head'):
                t = pose.get_bone_pose(bn, unreal.AnimPoseSpaces.WORLD)
                if isinstance(t, tuple):
                    t = t[0]
                rec['bones'][bn] = {'z': round(t.translation.z, 2), 'scale': round(t.scale3d.x, 3)}

        if skm:
            ab = skm.get_bounds()
            rec['height_cm'] = round(ab.box_extent.z * 2, 2)
            # 纯网格 bounds：临时摘掉 physics_asset，否则胶囊体会把最低点拉到 -5 cm 左右
            pa = skm.get_editor_property('physics_asset')
            if pa:
                skm.set_editor_property('physics_asset', None)
            actor = sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
            spawned.append(actor)
            actor.skeletal_mesh_component.set_skeletal_mesh(skm)
            origin, extent = actor.get_actor_bounds(False)
            rec['mesh_min_z'] = round(origin.z - extent.z, 2)
            if pa:
                skm.set_editor_property('physics_asset', pa)
            rec['physics'] = pa.get_name() if pa else None

            names = [m.get_editor_property('material_interface').get_name()
                     if m.get_editor_property('material_interface') else None
                     for m in skm.get_editor_property('materials')]
            rec['material_slots'] = len(names)
            rec['grid_left'] = sum(1 for n in names if n == 'WorldGridMaterial')

        if rig:
            ctrl = unreal.IKRigController.get_controller(rig)
            rec['ik'] = {
                'root': str(ctrl.get_retarget_root()),
                'chains': len(ctrl.get_retarget_chains()),
                'goals': {str(g.get_editor_property('goal_name')):
                          round(ctrl.get_goal_current_transform(
                              str(g.get_editor_property('goal_name'))).scale3d.x, 3)
                          for g in ctrl.get_all_goals()},
                'solvers': [str(ctrl.get_solver_name(i)) for i in range(ctrl.get_num_solvers())],
                'goal_size': round(float(rig.get_editor_property('goal_size')), 3),
            }

        rec['anim_count'] = len([d for d in ar.get_assets_by_path(p['anims'], recursive=True)
                                 if str(d.asset_class_path.asset_name) == 'AnimSequence'])
        out[role] = rec

    for a in spawned:
        a.destroy_actor()
    return out


# ---------------------------------------------------------------- run
STAGES = ['cleanup', 'import_skel', 'materials', 'physics', 'ik', 'verify']
plan = STAGES if STAGE == 'all' else [STAGE]
for name in plan:
    fn = globals().get('stage_' + name)
    if fn is None:
        report['steps'][name] = 'unknown stage'
        continue
    try:
        report['steps'][name] = fn()
    except Exception as exc:
        report['steps'][name] = 'ERR %s: %s' % (type(exc).__name__, str(exc)[:300])
        break

os.makedirs(SAVED, exist_ok=True)
with open(os.path.join(SAVED, 'rebuild_in_editor_%s.json' % STAGE), 'w', encoding='utf-8') as fh:
    json.dump(report, fh, ensure_ascii=False, indent=1)
print('REBUILD_IN_EDITOR_DONE stage=%s' % STAGE)
