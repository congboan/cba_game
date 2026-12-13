---
status: confirmed
created: "2026-12-12"
---

# 《驱煞》课程资产导入并收敛到纯内容插件 QuSha

把 `E:\BaiduNetdiskDownload\MOTZ` 的课程资产导进工程，最终全部落在纯内容插件
`Plugins/QuSha/`，工程 `Content/` 不长期保留副本。

## 现状与证据（2026-12-12 全量扫描）

源目录 24 个压缩包（23 zip + 1 7z），落盘 20.0 GB，解压 20.49 GB；剔除 Win10 ISO、
VMware、引擎/VS 安装器、Steam 素材后，纯资产（`.uasset`/`.umap`）**14.25 GB**。
含 7z 在内的唯一资产路径 **5680** 条。

**全部资产烘焙自 UE 5.3**：每个包内 uasset 的 `FPackageFileSummary.SavedByEngineVersion`
均为 `++UE5+Release-5.3`，`FileVersionUE5 = 1009`。本工程引擎 5.9
（`EUnrealEngineObjectCurrentVersion::AUTOMATIC_VERSION = 1018`），跨 6 个大版本。

包内只有 `.uasset`、无 `.uexp`/`.ubulk`。这与工程自身 `Content`（2516 个 uasset）形态一致 ——
`.uexp` 是 cook 产物，故这批是**编辑器保存格式，可正常打开编辑**，不是 cooked 包。

### `/Content/Motzify` 一级模块（去重后路径数）

| 模块 | 数量 | 说明 |
|---|---|---|
| `Effects` | 1969 | Niagara + 特效材质/贴图库（含 `EffectsOld` 44、`yinyongwenjian` 引用库 91） |
| `Scene` | 1776 | Megascans 场景 + 材质 + 3 个关卡 |
| `Soul` | 249 | 第十一周灵魂系统 |
| `Enemies` | 202 | 敌人网格/骨骼/动画 |
| `QuSha_Hero` / `Qusha_Heroine` | 201 / 148 | 男道士（MetaHuman 改造）/ 女道士 |
| `Quality` / `VFX` / `Niagara` / `WeaponMesh` | 40 / 27 / 22 / 22 | 零散特效与武器 |

关卡仅 3 个：`Scene/Maps/BattleMap.umap`（Week7）、`Desert.umap`（9-7）、`Select.umap`（9-2）。

资产类型：`NS_` 91、`NE_` 26、`SK_` 28、`SKM_` 19、**`BP_` 仅 4**，其余 4644 为材质/贴图/网格。
**没有任何 `WBP_` / `DT_` / `ABP_` / `GA_`** —— 玩法层不在包内，需跟课自建。

### 原始素材（不属于上述 uasset 的源文件）

包外散件与 uasset **互不引用**（扫全部 6346 个 uasset 的 Name/Import 表区域，25 个代表性
散件名全部未命中；`Gold`/`LevelUp` 的命中经上下文核对是目录名与资产名巧合）。
它们是跟课做 UI/音效/配表时手工导入的原料：

| 类型 | 数量 | 通道 |
|---|---|---|
| `.png` | 320 | TextureToolset 导入 |
| `.wav` | 83 | SoundWaveToolset 导入 |
| `.fbx` | 7 | 网格/动画导入（走 asset-import 的 Interchange 通道） |
| `.otf` | 5 | 字体导入（按需） |
| `.csv` / `.xlsx` | 32 / 17 | DataTable 导入（需先有 RowStruct） |
| `.psd` / `.mp4` / `.iso` / `.msi` / `.exe` | 30+ | 不导入 |

### 包间关系：增量覆盖，不能乱序

1251 条路径跨包重复（22.8%）：715 条完全相同、425 条同体积仅 GUID 差异、
**111 条是真版本差异**（体积不同）。典型覆盖：`9-6` 有 92.4% 路径已被 `9-3` 提供；
`12-7` 对 `课件素材` 是 94.3%；`Week2`/`Week4` 的特效材质被 `12-7`/`课件素材` 用 5~7 倍
体积的完整版取代。唯一 7z（`9-4`）与 zip 集合重叠 83.7%，补 200 个独有文件。

**结论：必须按周序合并，同路径以最晚提供的版本为准。**

## 目标形态：纯内容插件 QuSha

挂载点由引擎按 `.uplugin` 文件名生成（`FPlugin::GetMountedAssetPath()` =
`"/" + Name + "/"`，`PluginManager.cpp`），故：

```
Plugins/QuSha/QuSha.uplugin              → 挂载 /QuSha/
Plugins/QuSha/Content/Motzify/...        → /QuSha/Motzify/...
```

保留 `Motzify` 一层，使跟课路径换算只有一条规则：`/Game/Motzify/X` → `/QuSha/Motzify/X`。
插件描述符照 `Plugins/DMC_V_Assets/DMC_V_Assets.uplugin` 的纯内容插件形态
（`CanContainContent: true`、无 Modules、`EnabledByDefault: true`）。

### 为什么不能把文件直接拷进插件目录

uasset 内部的引用是 `/Game/Motzify/...` 硬路径。直接放进 `Plugins/QuSha/Content/Motzify`
后，包自身路径变成 `/QuSha/Motzify/...`，但它引用的其它资产仍指向 `/Game/Motzify/...`，
全部断链（476 个材质、91 个 Niagara、3 个关卡）。也不能二进制改写路径：`/Game/` 6 字符、
`/QuSha/` 7 字符，名字表是带长度的序列化结构，改长度即破坏偏移。

**唯一可靠路径是两跳**：先落到 `/Game/Motzify`（让引用自洽），再用编辑器的
`AssetToolset.Move` / `UEditorAssetSubsystem::RenameDirectory` 迁到 `/QuSha/Motzify`
——它经 `FAssetToolsModule::RenameAssets` 创建 Redirector 并重写引用。

## 执行通道（全部经 ue-editor MCP）

`project.asset.shell-write` 禁止用 shell 操作 `.uasset`/`.umap`；
`project.asset.uasset-editor-capability` 要求 `.uasset` 写入必须来自带 `ue.asset.edit`
能力的 provider。因此：

| 动作 | 通道 |
|---|---|
| 建插件 + 启用 | `PluginToolset.CreatePlugin` / `SetPluginEnabled` |
| 解压包内资产落 `/Game/Motzify` | `editor_toolset.toolsets.python_scripting.PythonScriptingTools`（编辑器进程内，按模块分批，避免冻结） |
| 迁移到 `/QuSha/Motzify` | `EditorToolset.AssetToolset.Move`（按子目录分批） |
| 清理 Redirector | `EditorToolset.AssetToolset.FixUpRedirectors` |
| png / wav / fbx / csv | `TextureToolset` / `SoundWaveToolset` / `StaticMeshToolset` / `SkeletalMeshToolset` / `DataTableToolset` |
| 验收 | `AssetToolset.Exists` / `FindAssets` / `GetDependencies` / `ValidateAssets` |

`Move` 会把目录下每个资产逐个载入内存（`EditorAssetSubsystem.cpp` 对
`RenameDirectory` 的注释原文：“Load all assets the directory contains”），
**单次批处理不得超过约 1500 个文件**，否则内存峰值不可控。

## 爆炸半径

可写：

- `Plugins/QuSha/**`（新建插件与资产）
- `Content/Motzify/**`（**临时落点**，迁移完成后必须清空）
- `cba_game.uproject`（启用 QuSha 插件）
- `Saved/MotzifyImport/**`（解压/导入脚本与日志，不进 git）
- `.gitattributes`（仅在决定启用 Git LFS 时）

只读（本 spec 不改）：

- `Source/**`、`harness/**`、`.workbuddy/**`、`config/**`
- `Plugins/` 下除 `QuSha` 以外的一切
- `Content/` 下除 `Motzify` 以外的一切

## 分期与验收

| 期 | 内容 | 量 | 出口条件 |
|---|---|---|---|
| P0 | 建 QuSha 插件；`Week1/08.基础角色操作系统/Motzify`(69) + `Week2/01、02` 导入文件 | ~100 文件 | `/QuSha/Motzify` 可见；抽查 10 个材质的 `GetDependencies` 全部解析到 `/QuSha/` 下；`/Game/Motzify` 无残留 |
| P1 | `Effects` → `Scene` → 角色敌人 → 零散，逐子目录迁移 | ~4200 文件 | 3 个关卡可 `LoadAsset`；`ValidateAssets` 无 error |
| P2 | png 320 / wav 83 / fbx 7 / otf 5 | ~230 MB | 贴图组、SoundWave 组、网格组分别落在对应子目录且可打开 |
| P3 | csv 32 → DataTable；`Soul`(249) + `12-7` 的 Effects 覆盖版 | ~300 文件 | 111 条同名冲突全部以最晚版本为准，无重复资产 |

硬验收：

1. `AssetToolset.FindAssets` 在 `/QuSha/Motzify` 下返回的资产数 ≥ 4981（去重后）。
2. `/Game/Motzify` 经 `FixUpRedirectors` 后 `Exists` 为假。
3. 三个关卡 `LoadAsset` 成功且无 “missing dependency” 警告。
4. 抽查 ≥20 个材质/Niagara 的 `GetDependencies`，全部指向 `/QuSha/` 或引擎内容。
5. `ValidateAssets` 对 `/QuSha/Motzify` 不返回 error（warning 可接受并记录）。

## 已知风险与决策

1. **5.3 → 5.9 升级**：`Move` 触发重存时资产会被就地升级。原始压缩包保留不删，作为回滚基线。
2. **内存**：`Move` 全载目录资产，必须分批（≤1500 文件/批）。
3. **版本控制**：工程无 `.gitattributes`、无 Git LFS，14.25 GB 二进制不能裸进 git。
   启用 LFS 或排除插件 Content 二者择一，未决定前不提交。
4. **跟课代价**：教程里全写 `/Game/Motzify/...`，本工程实际是 `/QuSha/Motzify/...`。
   已确认接受这个换算成本。
5. **玩法层缺失**：包内无 WBP/DT/ABP/GA，导入完成不等于可运行游戏。
6. **依赖缺口**：`GameplayMessageRouter`（Week3 给的是 5.3 编译产物，5.9 引擎无此插件，需重编）、
   SteamCore（Week8 只有 SDK 压缩包）、MetaHuman 插件（11-2 的 ControlRig 资产需要，
   ControlRig 5.9 默认启用、MetaHuman 默认不启用）。这些不在本 spec 落地范围。

## 不做

- 不导入安装器、ISO、VMware、Steam 商店素材、psd、mp4、xlsx 源表。
- 不新建 UI/数据表/能力等玩法资产（课程内容，非本次导入范围）。
- 不修改任何 C++ 源码。
