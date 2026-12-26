---
status: confirmed
created: "2026-12-27"
active: true
---

# 资产与类命名规范（cba_game）

项目按 Lyra 风格：以 Epic 官方通用资产前缀表为底，叠加 Lyra 的玩法域前缀（`GA_` / `GE_` / `B_` …）与少量项目补充；**AngelScript 脚本/类只加 `_AS` 后缀，不另起前缀**。

## 权威依据

| 来源 | 采用的规则 | 链接 |
|---|---|---|
| Epic《Recommended Asset Naming Conventions》 | 模板 `[AssetTypePrefix]_[AssetName]_[Descriptor]_[OptionalVariantLetterOrNumber]`；通用前缀：`BP_`(Blueprint)、`WBP_`(Widget Blueprint)、`ABP_`(Anim Blueprint)、`BI_`(Blueprint Interface)、`AC_`(Actor Component)、`M_`/`MI_`(Material/Instance)、`T_`(Texture)、`SM_`(Static Mesh)、`SK_`(Skeletal Mesh)、`SKEL_`(Skeleton)、`AS_`(Animation Sequence)、`AM_`(Montage)、`BS_`(Blend Space)、`E_`(Enum)、`F_`(Struct)、`DT_`(Data Table)、`CT_`(Curve Table) … | https://dev.epicgames.com/documentation/en-us/unreal-engine/recommended-asset-naming-conventions-in-unreal-engine-projects |
| Epic《Abilities in Lyra》「蓝图资产命名规范」 | `GA_`(Gameplay 技能)、`GE_`(Gameplay 效果)、`GCN_`(Gameplay 提示通知)、`GCNL_`(潜在提示通知)、`Phase_`(阶段技能)、`AbilitySet_`(技能集)、`IA_`(输入操作)、`InputData_`(输入配置)、`W_`(控件 UI)、`B_`(所有其他蓝图：Pawn、生成器等) | https://dev.epicgames.com/documentation/zh-cn/unreal-engine/abilities-in-lyra-in-unreal-engine |
| Epic《Lyra 物品栏和装备》 | `ID_`(InventoryItemDefinition)、`WID_`(EquipmentDefinition) | https://docs.unrealengine.com/5.1/zh-CN/lyra-inventory-and-equipment-in-unreal-engine |
| Epic C++ Coding Standard | 反射类型前缀 `U`/`A`/`F`/`E`/`I`、布尔 `b` | https://dev.epicgames.com/documentation/en-us/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine |

## 命名模板

- **资产**：`<前缀>_<Name>[_<Descriptor>][_<Variant>]`，大驼峰、下划线分隔；**一个名字只带一个类型前缀**（`BP_GA_CameraZoom` 是双前缀，错；应 `GA_CameraZoom`）。
- **C++**：`U/A/F/E` + 模块前缀 `CBA`（如 `UCBAGameplayAbility`、`ACBACommandPawn`）；文件名去掉引擎前缀（`CBACommandPawn.h`）；bool 成员 `bXxx`。
- **AngelScript 脚本**：文件名/类名 = 对应 UE 资产/类名 + **`_AS` 后缀**（类名带引擎 `U` 前缀，文件名不带）。不另加脚本专用前缀。
  - `GA_CameraZoom_AS.as` ↔ `UGA_CameraZoom_AS`；`AbilityTask_Tick_AS.as` ↔ `UAbilityTask_Tick_AS`
- **蓝图调参子类**：父类是 AS 类时，去掉 `_AS` 后缀、沿用同一资产前缀命名：`GA_CameraZoom_AS`（AS 父类）→ 蓝图 `GA_CameraZoom`（生成类 `GA_CameraZoom_C`）；`GA_CameraEdgeScroll_AS` → `GA_CameraEdgeScroll`。
- **AS 目录**：域优先 `Script/Gameplay/<域>/`（`Control`、`Camera`、`AbilityTask` …）；GF 专属 `<GF>/Script/<PlayName>/`；文件名/类名同样带 `_AS`；不同根下相对路径的模块名不得重名；新增插件的 `Script` 根要重启编辑器才被扫描。

## 前缀清单（本项目在用）

| 前缀 | 资产 / 类型 | 来源 |
|---|---|---|
| `L_` | 关卡（World） | Lyra（`L_Expanse`） |
| `B_` | 其他蓝图（Pawn、Experience、生成器…非能力蓝图） | Lyra |
| `GA_` | GameplayAbility 蓝图（含蓝图调参子类） | Lyra |
| `GE_` | GameplayEffect 蓝图 | Lyra |
| `GCN_` / `GCNL_` | GameplayCueNotify 蓝图 / 潜在通知 | Lyra |
| `Phase_` | 游戏阶段技能 | Lyra |
| `AbilitySet_` | 技能集（AbilitySet DataAsset） | Lyra |
| `IA_` | InputAction | Lyra |
| `IMC_` | InputMappingContext | 项目补充（Lyra 同类输入资产） |
| `DA_` | DataAsset（如 `DA_InputConfig_Survival`） | 项目补充 |
| `PDA_` | Pawn Data Asset（如 `PDA_Survival`） | 项目补充 |
| `CA_` / `CR_` / `CST_` / `VC_` | 相机：CameraAsset / CameraRig / 相机 StateTree / CameraVariableCollection | 项目补充（GameplayCameras） |
| `WBP_` | Widget Blueprint（控件蓝图） | 官方通用（Lyra 用 `W_`，本项目统一用官方 `WBP_`） |
| `ABP_` | 动画蓝图 | 官方通用 |
| `AS_` | Animation Sequence（**仅动画序列**，如 `AS_Nero_BR_Reload`） | 官方通用 |
| `BS_` / `AM_` / `PSD_` / `IK_` / `RTG_` | 混合空间 / 蒙太奇 / PoseSearchDatabase / IK Rig / Retargeter | 官方通用 / 项目补充 |
| `M_` / `MI_` / `T_` / `SM_` / `SK_` / `SKEL_` | 材质 / 材质实例 / 贴图 / 静态网格 / 骨骼网格 / 骨架 | 官方通用 |
| `E_` / `F_` / `DT_` / `CT_` | 枚举 / 结构 / 数据表 / 曲线表 | 官方通用 |

> 同一类型只保留一个前缀；官方通用表与 Lyra 冲突处（如 `WBP_` vs `W_`）以本表为准。

## 现状偏差（记录，待整改）

| 资产 | 问题 | 建议 |
|---|---|---|
| `AS_Control` / `AS_Nero`（`UCBAAbilitySet`） | 是技能集，却用了 `AS_`；官方 `AS_` 是 Animation Sequence，且本项目 DMC 动画 `AS_Nero_*` 也占用 `AS_Nero` 词头，两类资产同名域 | 按 Lyra 应为 `AbilitySet_Control` / `AbilitySet_Nero`；改名需编辑器内 Move 并同步引用方（`B_CommandPawn` 等） |

## 本次已修正

- `BP_GA_CameraZoom` → `GA_CameraZoom`、`BP_GA_CameraEdgeScroll` → `GA_CameraEdgeScroll`（双前缀 → Lyra 单前缀；父类仍为 AS 类 `GA_*_AS`，`AS_Control` 已指向新蓝图类）。
