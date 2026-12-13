---
status: confirmed
created: "2026-10-31"
---

# DMC5 角色重定向管线固化为 workflow skill

## 做什么

把 2026-10-31 实测跑通的 DMC5 → `SK_UEFN_Mannequin` 重定向管线固化成一个 workflow skill
（`dmc-retarget`），包含可直接复用的 Blender 脚本、可机械判定的验证门禁，以及全部已证伪做法。
目标是下次换角色（Vergil `pl0300`，或其他 RE Engine 角色）时按文档走一遍即可产出，不再重新试错。

交付物：

| 项 | 位置 |
|---|---|
| 做法与判据 | `.workbuddy/skills/dmc-retarget/SKILL.md` |
| 流程脚本（Blender） | `.workbuddy/skills/dmc-retarget/scripts/*.py` |
| 产验收门禁 | `.workbuddy/skills/dmc-retarget/checks/check_retarget_verify.py` |

## 为什么要现在做

这条管线已经烧掉 11 轮排查，其中至少 5 轮是重复踩同一个坑（左右命名反转、权重丢失、
Twist 分摊负收益、`animallmerged` 丢头部、Y-up/Z-up 错位）。这些结论只活在本会话的
memory 里，不进 skill 就等于下次重烧。同时它和已有的三个宿主**不重叠**，可以安全落位：

| 已有宿主 | 覆盖什么 | 与本需求的关系 |
|---|---|---|
| `specs/dmc-v-import.md` | 原生 647/829 骨骨架 + 动画导入 UE | 上游素材来源，做法不同（不重定向） |
| `specs/dmc-motion-matching.md` | 原生骨架上的 MM locomotion | 下游消费者，产物不同 |
| `asset-import` skill | FBX/贴图导入 UE 的 Interchange 通道 | 下游步骤，被本 skill 引用而非复制 |

本 skill 的产物是**另一套骨架**（91 核心骨 + 按角色生成的布料骨），与原生资产并存，
不修改、不替换原生 Skeleton/SkeletalMesh/AnimSequence。

## 不做什么（边界）

- 不重建、不覆盖 DMC_V_Assets 里已有的原生骨架与动画（那是 `dmc-v-import` 的地盘）
- 不写 `harness/**`：现有 evaluator 集合够用，不需要新机制
- 不把 Blender 脚本迁进 UE 仓库执行：它们跑在 Blender 进程里，只读写 `DMC5_BUILD_DIR`
- 不引入 spec-owned 脚本（spec 不执行代码）
- 不做 Chaos Cloth / AnimDynamics 的 UE 侧配置（那是布料任务，另一条线）
- 不复制 `asset-import` 的 Interchange 参数表，只在正文指向它

## 涉及工作流

- `governance-authoring`：本阶段写 `.workbuddy/skills/**` 所必需
- `dmc-retarget`：产物本身；建立并通过 `--preview-skills` 预检后由本 spec 引用

## 验收标准（机器可判优先）

- [ ] `scope_guard.py --context` 无 diagnostic，`dmc-retarget` 出现在 discovered 源里
- [ ] `scope_guard.py --preview-skills dmc-retarget` 返回 `status: ready`
- [ ] skill 目录结构符合 governance-authoring：`checks/` 下脚本满足 exit 0/1/2 协议、
      模块级无第三方 import、main() 包 try/except
- [ ] 把 `DMC5_BUILD_DIR` 指到空目录时，`checks/check_retarget_verify.py` 返回 0（不误伤）
- [ ] 把 `DMC5_BUILD_DIR` 指到本次实测产物时，`check_retarget_verify.py` 返回 0（已验证通过）
- [ ] 构造一份 `passed: false` 的验证报告，`check_retarget_verify.py` 返回 1（能命中）
- [ ] 脚本从 skill 目录内可直接运行（`BASE` 由环境变量覆盖，无硬编码绝对路径依赖）
- [ ] `SKILL.md` 记录的每个阈值都能在本文「已实测基线」或验证脚本输出里找到出处

## 爆炸半径

- 允许改动：
  - `.workbuddy/skills/dmc-retarget/**`（新建）
  - `specs/dmc-retarget-pipeline.md`（本文件）
  - `harness/state/harness_state.json`（仅 `active_spec` / `active_skills`，逐次人工确认）
  - `Source/cba_gameEditor/**`（见下）
  - `Plugins/GameFeatures/DMC_V_Assets/Content/Mannequin/**`（重构版资产的唯一落点）
  - `Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/**`（原生资产隔离区）
- 禁止改动：
  - `harness/scripts/**`、`.codebuddy/**`（控制面）
  - `.workbuddy/skills/{cba_game,asset-import,agent-parallel-work,governance-authoring}/**`
  - `Plugins/GameFeatures/DMC_V_Assets/Content/{Materials,Pipelines}/**`（被 legacy 引用，移动会断链）
  - `Plugins/GameFeatures/DMC_V_Assets/Content/Characters/{Nero,Dante,Vergil,Common}/**`
    —— 除了一次性的 `move` 到 `_Legacy/`，之后为只读
  - `Content/**`（不碰 `UEFN_Mannequin`）
  - `E:/GitHub/ReExtractor/**`（源脚本与产物留在原地，skill 内是副本）

### 资产落点与隔离约定（2026-11-01 用户裁定）

原生 647/829 骨资产**保留不删**，物理隔离到 `Characters/_Legacy/`：它保留了面部
（`FACIAL_*`）与 147 根 `_SR`/`_ST`/`_SS` 补偿骨，将来手工重建形变补偿时还要参照。

重构版一律落 `Content/Mannequin/<Role>/`，命名 `SK_/SKM_/PHYS_/AS_/MI_ + <Role>_Mannequin`。
两套不得混用：`_Legacy` 的骨架是米制且与 Mannequin 不兼容，误当导入源会让动画整体缩到 1/100
（2026-10-31 实际踩到）。

导入节奏按用户裁定：**串行，烘一段导一段**，不预先批量烘焙。

### 磁盘布局（2026-11-12 清理 1890 转发桩后实测）

| 目录（包路径 → 磁盘） | 内容 | 可写性 |
|---|---|---|
| `Content/Characters/_Legacy/<Role>/` | 旧原生网格 + 647/829 骨骨架 + 1777 段原生动画 + 贴图 + IK/Retargeter | **只读归档**，永不作为重构源导入 UE（米制/轴向不兼容） |
| `Content/Mannequin/<Role>/` | 重构产物 `SK_/SKM_/PHYS_/AS_/CA_ _<Role>_Mannequin` | **唯一可写落点** |
| `Content/Materials/` | 49 个 `MI_<Role>_*`（引用 `_Legacy` 贴图） | 贴图无关骨骼，重构产物只引用不搬 |
| `Content/Characters/<Role>/` | 已腾空（原 1890 个 ObjectRedirector 已全删） | 不再写入 |

关键区分：`_Legacy` 不是"正式目录"，是**为重构版腾出正式路径后留下的归档区**。
新增原生资产（扩角色）仍按 `dmc-v-import.md` 落 `_Legacy`；重构产物一律落 `Mannequin/`。

### 为什么改 `Source/cba_gameEditor`

**旧依据已失效（2026-11-12 复核）**：本节原先写「引擎自带入口在 `skeletal_mesh.py:64` 硬编码
`factory=unreal.FbxFactory()`，MCP 侧既没有 Interchange 入口，也无法传 `factory=None`」。
那个 `.py` 已随 5.9 从引擎删除，只剩 `__pycache__`；官方实现换成 C++ 的
`EditorToolset/SkeletalMeshToolset.cpp`，内部 `EditorToolsetHelpers.cpp:355-402` 已强制
`RequireInterchangeSupports(..., Meshes)`、拷贝项目 pipeline 后再改、并显式 `Factory=nullptr`。
**因此「MCP 没有 Interchange 入口」不再成立，`ImportFile` 就是手动 Import 那条路。**

仍然成立的理由只剩一条——**官方入口不暴露 `bImportOnlyAnimations`**：

| 事实 | 位置 |
|---|---|
| toolset 把 `bImportOnlyAnimations` 写死 `false` | `SkeletalMeshToolset.cpp:39` |
| 只剩自动检测兜底：有动画轨 **且** 数据里无 skinned mesh 才置 true | `InterchangeGenericAnimationPipeline.cpp:223-237` |
| 源文件同时带网格时该条件不成立 → 连带建 Skeleton 与 SkeletalMesh | 2026-11-12 实测：`Nero_BR_Reload.fbx` 一次产出 Skeleton(91 骨) + SkeletalMesh(17 槽) + AnimSequence(1.400s) |

批量导 1777 段动画时，每段都会多建一个 SkeletalMesh，这是必须收敛的。

因此 `UCBADevToolset` 曾保留三个 `meta=(AICallable, AIAccessMode="Write")` 函数。
**2026-11-22 复测后作废其中两个**：

| 函数 | 当前判断 | 依据 |
|---|---|---|
| `ImportAnimationOnly` | **删除** | 内存 pipeline 拿不到 `import_uniform_scale`，实测 0.5s 处 `head` 世界 Z = **1.69**（正确应为 169.33），整段动画只有 1/100。当初那条「已实测」只验了 `produced=1` 与 `1.400s` 时长，**没验骨骼尺度**，于是把错误结论写成了「保留理由充分」 |
| `ImportFbxViaInterchange` | **删除** | 它存在的理由是 5.8 的 Python `skeletal_mesh.py` 硬编码 `FbxFactory`；5.9 的 `EditorToolset.SkeletalMeshToolset.ImportFile` 已走 Interchange（`EditorToolsetHelpers.cpp:361-403`）。残留的 `PipelineOverrides` 能力当前无使用者 |
| `DiagnoseRigScale` | **保留** | 单位诊断入口，官方无对应；本次定性靠它 |

**正确导入路径（不进 C++，纯 Python）**：

```python
FbxImportUI + mesh_type_to_import=FBXIT_ANIMATION + import_mesh=False
+ ui.skeleton=<现有骨架>
+ anim_sequence_import_data.import_uniform_scale = 100
```

只产 1 个 AnimSequence，名字等于 `destination_name`（无 `_Anim` 后缀、无网格、无材质、无物理资产），
单位与手动 Import 逐位一致（169.33），约 2 秒/个。配方、命名规则与四项验收门禁见
`dmc-retarget` 技能「第五步：导入 UE」。

也就是说：`bImportOnlyAnimations` 这条「只出动画」的诉求，用 FbxFactory 的 `FBXIT_ANIMATION`
分支就能干净满足，**根本不需要自定义 C++ 接口**。当初把「官方 `ImportFile` 会多建网格」
读成「官方无等价物」，是因为只看了 Interchange 一族入口，没看 FbxFactory 的动画专用分支。

历史事实保留备查：当初走 `FbxFactory` 时，同一份 FBX 的**骨架**与**网格**被应用了不同的
单位/轴向转换（Skeleton pelvis `(0,-1.07,0)` 米制 Y-up vs Mesh bounds 高 `194.317` 厘米制
Z-up），蒙皮后网格压到 1/100。这条不会再从官方入口复现，但换成任何非 Interchange 路径仍会踩。

先评估过的 Python 侧 `Content/Python/dmc_import_tools.py` 方案因需用户每次在控制台 `import`
才生效，已被 C++ 方案取代并删除。补充：批量导入的合法通道是官方
`editor_toolset.toolsets.python_scripting.PythonScriptingTools.execute_python`（不受沙箱限制、
能 `import unreal`），所以「批量」本身不需要自定义 C++ 接口。

## 已实测基线（作为 skill 阈值出处）

| 角色 | 骨骼 | 顶点 | 逐顶点均值 | 姿态残差 | 边拉伸峰值 | `hand_l`/`hand_r` |
|---|---|---|---|---|---|---|
| Nero `pl0000` | 201 | 116571 | 1.12mm | 1.58cm / 1.22° | 11.83× | 0.32 / 1.03mm |
| Dante `pl0100` | 247 | 126311 | 0.46mm | 0.03cm / 0.03° | 6.35× | 6.19 / 6.91mm |

## 开放问题（澄清阶段遗留，进入 build 前须关闭）

- 无。Vergil（`pl0300`）不在本次范围，留作 skill 的首个复用验证。
