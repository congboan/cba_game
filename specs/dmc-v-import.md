---
status: confirmed
created: "2026-10-24"
---

# DMC_V 资产导入

## 做什么

把 `E:/GitHub/ReExtractor/output/DMC5/export` 下 Dante / Nero / Vergil 三个角色的动画导入
GameFeature 插件 `DMC_V_Assets`（纯内容插件，无模块；资产挂载根 `/DMC_V_Assets`，磁盘目录
`Plugins/GameFeatures/DMC_V_Assets/Content`），落点
`/DMC_V_Assets/Characters/_Legacy/<角色>/Animations/<motlist>/`。
每角色一套自己的骨架，60fps 原样导入，一个源文件对应一个 AnimSequence。

2026-10-25 修订：源由 `Saved/DMCFinal60/` 改为 ReExtractor 新导出（一 motion 一 FBX，
自带完整骨骼层级）。旧源、旧分栈命名与 6 分类目录一并作废。
插件原名 `DMC_V_Reource`（拼写错误且语义不符——`Resource` 在 UE 中指原生数据），已改为
`DMC_V_Assets`。

## 源的事实（实测，勿重复推导）

| 项 | 值 |
|---|---|
| 动画 FBX | 2112 个，本需求取 1777（Dante 830 / Nero 606 / Vergil 341） |
| motlist 目录 | 60 个（27 + 21 + 12） |
| 每文件动画栈 | 恰好 1 个；栈名一律 `Scene`，无命名信息 |
| 帧率 | 全部 60fps，KeyTime 步长 0.016667s |
| 网格 | 动画 FBX 不含网格（`geometry=0 / vertices=0`） |
| 根骨 | 三角色动画与模型根骨同名 `root`，**不需要根骨规范化** |
| 绑定姿势 | 动画与模型逐骨 Lcl 一致；Dante 唯一差异 `R_WeaponHand` 为 360° 欧拉绕回（同朝向） |
| 模型网格 | `models/*.fbx` 各含 1 Geometry + UV + Normal + Skin + BindPose |

## 骨架策略

三个角色统一走「导入 `models/*.fbx` 网格 → 由网格生成骨架 → 动画绑该骨架」，
与用户在 Content Browser 里手动操作的路径一致。不使用 seed FBX，不使用占位网格。

| 角色 | 骨架来源 | 源骨 | UE 实得骨数 |
|---|---|---|---|
| Dante | `models/dante__pl0100_dante.fbx` | 832 | 829 |
| Nero | `models/nero__pl0000_nero.fbx` | 660（动画 662） | 647 |
| Vergil | `models/vergil__pl0300_vergil.fbx` | 774 | 771 |

UE 建骨架会丢掉少量无代表性的骨，丢骨与蒙皮权重无关（用全骨加权 seed 实测同样是
829/649/771）。这是 UE 的固有行为，接受该损耗，不再为此改源 FBX。
Nero 模型比动画少 `L/R_Foot_Offset` 两根（挂在 `root` 下、单位变换），对应轨道会被跳过，
影响可忽略。
骨架落 `/DMC_V_Assets/Characters/_Legacy/<角色>/Mesh/<fbx 名>_Skeleton`。

> 2026-11-12：`_Legacy` 是**原生资产的参照隔离区**，只读，不是重构产物的落点。
> 实测该插件下骨架 / 网格 / 物理资产 / 贴图 / 1777 段动画 / IK Rig / Retargeter
> 全部只存在于 `Characters/_Legacy/<角色>/`，非 `_Legacy` 的 `Characters/<角色>/`
> 一份实体都不剩（原先那些是 1890 个 ObjectRedirector，已全清）。
> 本 spec 产出的是**原生 647/829 骨资产**，所以落点写 `_Legacy` 是对的；
> **按 UE Mannequin 骨骼重构的那套不走本 spec**，落 `Content/Mannequin/<Role>/`，
> 见 `specs/dmc-retarget-pipeline.md`。两套并存，互不作为对方的导入源。

## 不做什么（边界）

- 不导入 `vergil_playable`（pl0800，335 段，364 骨独立 rig）—— 用户明确排除
- 不导入六个无动画变体模型（pl0110 / pl0120 / pl0010 / pl0310 / pl0330 / pl0810）
- 本轮不导 `textures/`（1517 PNG / 5.6GB），材质另立需求
- 不改 C++ 源码（`Source/**` 由 frontmatter 约束显式禁止）
- 不改写、不重命名、不注入源 FBX
- 不为不同 rig 复用同一骨架

## 命名与目录

```
Animations/<motlist 去 plXXXX_ 前缀>/AS_<Role>_<Motlist>_motion<NNN>__id<ID>_Anim.uasset
```

例：`001_pl0100_balrog_kick_motion000_id0.fbx` → `Animations/BalrogKick/AS_Dante_BalrogKick_motion000__id0_Anim`

## 涉及工作流

- `asset-import`：导入流程、参数陷阱、体积核算
- 导入器与规划器 `Content/Python/dmc_importer.py` / `dmc_planner.py`（受 `spec-required-for-code` 覆盖）

## 验收标准（机器可判优先）

- [ ] `Saved/dmc_import.log` 每批 `finished:` 的 `fail=0`
- [ ] 抽查资产类名为 `AnimSequence`，`bone_track_count` 等于该角色骨架骨骼数（832/662/774）
- [ ] `sequence_length` ≈ (帧数-1)/60，未出现 30fps 重采样
- [ ] 命名全部符合 `AS_<Role>_<Motlist>_motion<NNN>__id<ID>_Anim`
- [ ] `Characters/` 下不存在残留的占位 SkeletalMesh
- [ ] 单段体积实测，全量总量与磁盘剩余空间核算通过

## 爆炸半径

- 允许改动: `Plugins/GameFeatures/DMC_V_Assets/Content/**`、`Content/Python/**`、`Saved/**`、`docs/**`
- 禁止改动: `Source/**`（由 `dmc-v-import.no-source-write` 强制）

## 开放问题

- 无。命名、目录粒度、帧率、Nero 补骨四项已于 2026-10-25 由用户拍定。
