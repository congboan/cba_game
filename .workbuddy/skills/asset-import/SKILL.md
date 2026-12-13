---
name: asset-import
description: 外部资产（FBX/贴图等）批量导入 UE 项目或 GameFeature 插件的做法与实证陷阱。用于选择导入通道、构造 Interchange 参数、确定命名与骨架依赖、断点续跑与产物体积核算；包含已证伪的失败做法，避免重复踩坑。
---

# Asset Import

批量资产导入的工作流。

## 覆盖缺口（先认清边界，别虚构门禁）

`.uasset` 由**编辑器进程内**的 `InterchangeManager` / `AssetTools` 产生，`pre_write`
类门禁观测不到这条路径。因此：

- **能做成硬门禁**的只有事后指标，例如本 skill 的 `pre_commit` 门禁
  （`checks/import_log_ok.py`，读 `Saved/dmc_import.log` 末条 `finished:` 的 `fail`）。
- **做不成门禁**的：骨架是否存在、产物是否为空、轨道数是否达标——都发生在引擎内，
  只能靠导入器自检（见「第五步 验收」）。
- 不要因为写了 YAML 就把认知约束说成机械强制。

## 执行入口

**正规入口是 MCP**。资产改动必须经 `ue-editor`（capability `ue.asset.edit`）；
MCP 不可用时**停下请用户恢复**，不得自行降级（见根 skill「MCP 不可用时不得降级到 ticker」）。

| 目的 | 入口 |
|---|---|
| 只读分析（扫目录、解析 FBX、统计体积） | `python <venv>/python.exe harness/scripts/run_readonly.py <script.py>` |
| 实际导入 / 资产改删 | **MCP `ue-editor`**（`mcp__ue-editor__*`） |
| 降级通道（**仅用户当轮明确授权时**） | `Saved/dmc_job.json` + `Content/Python/init_unreal.py` 的 ticker；或 `harness/scripts/run_editor_job.py --watch <marker> --timeout N` |

降级通道和 MCP 一样是"在编辑器进程里跑 Python"，能力等价，但它们绕过了
`project.asset.uasset-editor-capability` 想守的入口——`pre_write` 看不到编辑器进程内的写入，
所以门禁拦不住，**能跑通不等于被允许**。用降级通道时必须在回复里写明。

不要 `python <script>.py`：normalizer 判 `python_script_effects_unresolved` 拒绝。
`run_readonly.py` 用 `sys.addaudithook` 在运行时拦写，装钩子后无法摘除。

分析用的临时工具在 `Saved/dmc_scan.py`（不属于治理面，可随时重写），常用 mode：
`probe` 抽样结构、`anims` 全量栈/骨/键统计、`fps` 真实帧率与步长、
`diff` 源骨 vs 动画骨集合、`comparepose` 绑定姿势逐骨比对、`tree` FBX 节点树、
`plan` 离线演练 planner。统一通过 `run_readonly.py` 调用。

目录/文件**改名**没有可用 adapter：`mv` 判 `static_transfer_content_unresolved`、
`git mv` 判 `git_worktree_effects_unresolved:mv`。可行分解是
**Write 新路径文件 → 单文件 `rm` → `rmdir` 空目录**（单文件 `rm`、`rmdir` 可通过）。

ticker 在 **Slate tick 内同步执行**：长批次会冻住用户正在用的编辑器。
超过几分钟的批量必须走 `run_editor_job.py` 独立进程。

## 第一步：选导入通道（2026-10-25 更正，最容易走错的一步）

UE 5.9 有三条 FBX 通道，能力完全不同：

| 通道 | 无网格 FBX 能否出 AnimSequence | 结论 |
|---|---|---|
| **Interchange + pipeline 资产** | **能** | **唯一正确通道** |
| `AssetImportTask` + `FbxImportUI` | 不能 | 够不到 pipeline 层的纯动画开关 |
| `FbxFactory`（关 Interchange） | 不能 | 要先进 SkeletalMesh 分支，无网格直接 `Failed to find any bone hierarchy` |

**判据**：图形界面「Import Content」对话框里的 `Import Only Animations` +
`Skeleton` 就足以导入无网格动画。该复选框属于
`UInterchangeGenericCommonSkeletalMeshesAndAnimationsProperties`，
**`UAssetImportTask` 没有 pipeline 栈字段，带不到这一层**。所以脚本必须自己构造
`ImportAssetParameters`。

### 可直接照抄的调用骨架

```python
# 1) pipeline 必须是「资产」：OverridePipelines 只接受 SoftObjectPath，
#    Python 里 new 出来的临时实例封送时会报
#    "Cannot nativize ... as 'SoftObjectPath'"。
pipeline = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    'DmcAnim_%s' % skeleton.get_name(), '/DMC_V_Assets/Pipelines',
    unreal.InterchangeGenericAssetsPipeline, None)
common = pipeline.get_editor_property(
    'common_skeletal_meshes_and_animations_properties')
common.set_editor_property('import_only_animations', True)   # = 对话框那个勾
common.set_editor_property('skeleton', skeleton)             # 骨架必须已存在
common.set_editor_property('try_auto_select_skeleton', False)
common.set_editor_property('use_t0_as_ref_pose', False)      # 网格塌陷时先试 True
unreal.EditorAssetLibrary.save_loaded_asset(pipeline, only_if_is_dirty=False)

# 2) 参数：override_pipelines 只认 [SoftObjectPath(path)]，
#    [实例] / [str] / unreal.Array(...) 全部封送失败。
params = unreal.ImportAssetParameters()
params.set_editor_property('is_automated', True)
params.set_editor_property('replace_existing', True)
params.set_editor_property('destination_name', 'AS_XXX_Anim')  # 原样生效，不自动补 _Anim
params.set_editor_property('override_pipelines',
                           [unreal.SoftObjectPath(pipeline.get_path_name())])

# 3) source data 的构造第一参是 outer（UObject），塞字符串会报
#    "Failed to convert 'outer' (str) to 'Object'"；必须先建对象再 set_filename。
source = unreal.new_object(unreal.InterchangeSourceData)
source.set_filename(src)

# 4) 调用
manager = unreal.InterchangeManager.get_interchange_manager_scripted()
paths = manager.import_asset(dest_folder, source, params)
manager.wait_until_all_tasks_done(False)   # 5.9 要求显式传 cancel
```

三条封送坑（pipeline 必须落资产、`SoftObjectPath` 包一层、`InterchangeSourceData`
用 `new_object`）是这条路唯一的门槛，别再重复试错。

### 已证伪：为无网格 FBX 造"占位网格"

旧流程（`Saved/DMCFinal60`）每个文件里都带一个 `DMC_Placeholder` 网格，
于是很容易误判成"动画 FBX 必须带网格才能导"。**不成立**：那只是当年 Blender
拆分导出的副产物。用三顶点/每骨加权网格去补，能让导入"成功"，但那是绕路——
正确做法是在 pipeline 上打开 `import_only_animations`。

同理，**用占位网格建骨架**也不必要：真实蒙皮网格导入即可建骨架。

## 第二步：清点依赖

硬依赖只有一条：`USkeleton  ──必需──▶  UAnimSequence`。

- `import_only_animations=True` 时 pipeline 会校验 `IsSkeletonValid()`，
  骨架缺失直接失败，所以**先导网格拿骨架，再导动画**。
- 绑定到非法骨架（`ReferenceSkeleton` 为空）不会立刻报错，而是在**动画压缩阶段**
  断言崩溃：`Array index out of bounds: 0` @ `FBoneContainer::FillWithCompactRefPose`。

### 骨架骨数上限（实测，不要再纠结）

同一套 rig，无论用真实蒙皮网格还是"全骨加权 seed 网格"导入，UE 都只保留：

| rig | 源骨 | UE 骨架 |
|---|---|---|
| Dante pl0100 | 832 | 829 |
| Nero pl0000 | 662 | **649**（模型 660 → 647） |
| Vergil pl0300 | 774 | 771 |

丢骨与蒙皮权重无关，是 UE 建骨架的固有行为。丢的那几根在被驱动时轨道会被跳过，
属可接受损耗；**不要**为此去改源 FBX 或造 seed。不同 rig 之间不可共用骨架
（骨骼集合不同，共用会触发 "regenerate Skeleton from this mesh?" → 骨架作废 → 重压 → 崩）。

## 第三步：定顺序

1. 清理上一轮失败留下的坏资产
2. 段数最少的一组先跑通端到端
3. 逐级放大
4. 存量最多的放最后（`skip_existing` 能跳过最多）
5. 组内固定顺序（目录名 + 文件名排序），保证可重入、断点续跑、结果与次序无关

## 第四步：参数

Interchange 直调的参数就是上面那段代码。三条要点：

| 参数 | 值 | 为什么 |
|---|---|---|
| `import_only_animations` | True | 无网格动画的唯一开关 |
| `destination_name` | 目标资产名 | 原样生效；`AssetImportTask` 会自动补 `_Anim`，这条路不会，名字里自己带 |
| `replace_existing` / `skip_existing` | True / True | 可重入；skip 要同时查 `<name>` 与 `<name>_Anim` |

`AssetImportTask` 路径的旧参数表（`fbx_factory` / `mesh_type_to_import` /
`import_mesh`）只在那条路适用，且已被证明导不了无网格动画，不要再照抄。

### 三个实现陷阱

1. **`skip_existing` 要查真实包名**。落盘名可能带 `_Anim`，只查 `<dest>/<name>`
   会永不命中 → 每次重投都全量重导。
2. **清理占位/附带产物时排除 `*_Skeleton`**：骨架会出现在
   `imported_object_paths` 里，误删会让后续全部报 skeleton not found。
3. **`destination_name` 会让 `AssetImportTask` 死等那个确切名字**，工厂实际按
   FBX 内部对象名产出时报 "Failed to create asset"。Interchange 直调不受影响
   （它按 `destination_name` 产出）。

## 第五步：验收（必须做，不能只看 ok 计数）

逐条加载产物并断言，别信导入器返回的 `ok`：

- `class == AnimSequence`
- `sequence_length > 0`、`frame_count >= 1`
- `bone_track_count` 与骨架骨数一致（差异说明轨道被丢）
- `frame_rate` 与源一致（源 60fps 就必须是 `60/1`）
- `skeleton` 指向预期路径

`.uasset` 体积做预算：实测 4.15s / 829 轨 / 60fps 的一段约 **5.28 MB**，
与源 FBX 体积比约 0.66×。

## 第六步：体积与耗时

- 导入耗时与骨骼数、帧数正相关：829 骨 60fps 约 **15 s/段**（Interchange 直调，
  不导网格）；带网格的 `AssetImportTask` 路径约 42.5 s/段。
- 全量前先导几十段量分布，乘总数估总量，与磁盘剩余对比。
- UE 5.9 的 `FbxAnimSequenceImportData` **没有** `b_remove_redundant_keys` /
  `b_do_not_import_curve_with_zero` 字段（赋值抛 AttributeError），导入侧没有键剔除开关。
  单段体积是编辑器工作集成本，cook 时曲线压缩会大幅缩水。

## 动画压缩期的崩溃与限流

批量导入动画最典型的崩溃形态（UE 5.x 多次复现）：

```
Array index out of bounds: 0 into an array of size 0   Array.h:1310
  FBoneContainer::FillWithCompactRefPose               BoneContainer.h:382
  <- FCompressibleAnimData::ResampleAnimationTrackData  AnimCompressionTypes.cpp:699
  <- FAnimationSequenceAsyncCacheTask::BuildData        AnimationCompressionDerivedData.cpp:212
```

这是 **DDC 异步压缩**崩的，不是导入本身崩的。先做两个判定再改参数：
把崩的那段单独导一遍（单独能过 → 并发/内存压力）；比对 FBX 结构
（`AnimationCurve`/`KeyTime`/`LimbNode` 计数一致 → 排除坏数据）。

有效解：**限制在飞的压缩任务数**——`batch_size=1` + 每批 `sleep(3)`。
实测 119 段连续 90 分钟零崩溃。代价是吞吐下降，稳定优先。

已排除的无效手段：`-onethread`、`gc.TimeBetweenPurgingPendingKillObjects 0`、
关 `cleanup_mesh`、换 Interchange/FbxFactory、调大 batch、按文件名排除可疑资产。

## 退化源段的识别

源里存在**只有 2 帧**的 motion（例如 `pl0100_strafe` 前 4 段），导入后表现为
`frame_count=2`、`bone_track_count=7~54`、`sequence_length≈0.033`。
这是源数据本身如此，**不是导入失败**。验收阈值不要写成统一的
`min_bone_track_count=800`，否则会把正常段误判成失败。

## 自检清单

- [ ] 用的是 Interchange 直调（pipeline 资产 + `SoftObjectPath`），不是 `AssetImportTask`
- [ ] 每个骨架一份 pipeline 资产，`import_only_animations=True` 且 `skeleton` 已设
- [ ] 先导网格拿骨架，再导动画
- [ ] `skip_existing` 同时查 `<name>` 与 `<name>_Anim`
- [ ] 清理附带产物时排除 `*_Skeleton`
- [ ] 产物逐个加载断言，不只看导入器的 ok 计数
- [ ] 源帧率与产物 `frame_rate` 一致
- [ ] 退化段（2 帧）不被当成失败
- [ ] 长批次走 `run_editor_job.py`，不在用户正在用的编辑器里跑
