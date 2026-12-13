---
status: confirmed
created: "2026-11-28"
---

# 移动双轨：Mover 与 CMC 并行

## 做什么

1. 删除 `IMovementIntentReceiver` 抽象，把「输入转发」改成**单一基类 + 蓝图业务**：
   - `UCBAGameplayAbility_EventRoutedInput`（Abstract，原名 `_InputForward`，2026-12-06 改名）：
     C++ 只承载机制——从
     `FGameplayEventData::InstancedEventData` 取 `FInputActionValue`、调 `ApplyRoutedInput`
     钩子、立即 `EndAbility`
   - **触发由 AbilitySet 在授予时声明**：`UExperienceAbilitySet::GiveToAbilitySystem` 拆成
     `GiveAttributeSets` / `GiveGameplayAbilities` / `GiveGameplayEffects` 三个 protected virtual；
     父类 `GiveGameplayAbilities` **保持 dynamic tag 语义**（写 `DynamicSpecSourceTags`），
     项目子类 `UCBAAbilitySet` 只重写它，改成写 `DynamicAbilityTriggers`（GameplayEvent 路由）。
     「用哪个 Set 类」=「选哪条输入路由」，不需要额外字段
   - 业务由蓝图子类实现 `ApplyRoutedInput`：Mover 子类调 `SetMoveIntent`，
     CMC 子类调 `AddInputVector`。**C++ 不认识任何移动组件类型**，新增方案不必改 C++、不必重编译
2. 新增 CMC 轨的最小可运行骨架：
   - `UCBACharacterMovementComponent`（CMC 子类，承载 saved move / PhysCustom / 校正三层的登记点）
   - `ACBACharacterCMC`（`: AModularCharacter`，独立血缘，不继承 `ACBAPawnBase`）
3. 两条轨完全独立：不共用基类、不共用工具函数、不抽公共组件。同一功能在两边各实现一遍。
4. 两轨的动画侧各自接线（**这是双轨的真实差异点**）：
   - Mover 轨：`UCBAAnimInstance_MotionMatching` 用 `UMoverTrajectoryPredictor` 自己推轨迹，
     `PoseSearchHistoryCollector.bGenerateTrajectory` 必须为 false
   - CMC 轨：可以直接开 `bGenerateTrajectory=true`，由引擎按 CMC 的 MaxSpeed/Braking/Friction 外推
5. PoseSearch 资产策略（**方案 B：新建 Nero 专用库，不并入 GASP 参考库**）：
   - **复用**现有 Schema（`PSS_Default_Mover` / `PSS_Relaxed_Loops` 等，全部建在 `SK_UEFN_Mannequin` 上），
     不新建 schema
   - **新增** `PSD_Nero_*`，落在 `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Hero/Nero/Animations/`
   - Chooser 加 Nero 分支；GASP 的 180 个库保持原样作回退基线
   - DMC 动画进库前必须先烘 `Phase` 曲线（`BakePhaseCurveForAssets`），
     骨名用 UEFN 的 `foot_l` / `foot_r`，**不是** DMC 的 `L_Foot` / `R_Foot`
6. `UCBAPawnComponent_Hero::InitializePlayerInput` 改为**数据驱动**，不再硬编码具体 InputTag：
   - 绑定清单来自 `InputConfig->AbilityInputActions`（InputTag → IA 映射表）
   - 绑定方式由 `InputAction->ValueType` 决定：
     `Boolean` → InputTag 路由；`Axis1D/2D/3D` → GameplayEvent 路由
   - GameplayEvent 路由：`Triggered` → `SendGameplayEvent`，**原始 `FInputActionValue`** 经
     `InstancedEventData` 转发；`Completed` 补一帧 Axis2D 零值
   - InputTag 路由：`Triggered`/`Completed` → `AbilityInputTagPressed/Released`（Lyra 原路径）
   - **HeroComponent 不做任何语义解算**（不乘控制旋转、不拆强度、不拆强度）；
     旋转只在 `UCBAMoverInputComponent::ProduceInput` 做一次

## 已证实的前提（勿重复推导）

| 事实 | 证据 |
|---|---|
| DMC 重定向动画与 GASP 动画共用同一个 Skeleton 资产 | `AS_Nero_Walk_loop` 与 `M_Neutral_Walk_Loop_B` 的 `Skeleton` 均为 `/Game/Characters/UEFN_Mannequin/Meshes/SK_UEFN_Mannequin` |
| 项目已自带 GASP 完整 PoseSearch 资产 | 25 PSS + 约 180 PSD（Dense/Relaxed/Sparse/Extreme_Sparse）+ Chooser 表，位于 `Content/Characters/UEFN_Mannequin/Animations/` |
| DMC 动画**缺** Phase 曲线 | `HasCurveOnAssets` 实测：4/4 MISSING（Walk/Jog/Run/Idle），GASP 样本 HAS |
| 建库工具链已具备 | `cba_gameEditor.CBADevToolset`：`PopulatePoseSearchDatabase` / `BakePhaseCurveForAssets` / `HasCurveOnAssets` |
| Mover 的 `FCharacterDefaultInputs::MoveInput` 在无 MovementBase 时就是**世界空间** | `MoverDataModelTypes.cpp:37` 注释 "already in world space"；各 WalkingMode 统一走 `GetMoveInput_WorldSpace()`（`WalkingMode.cpp:83` 等）。因此 `ProduceInput` **不得**再乘一次 `ControlRotation`，否则是双重旋转 |
| `UCBACharacterMovementComponent` 不是 `ACBAPawnBase` 血缘 | 它的 feature name 是 `CBA.CharacterCMCInit`；`UCBAPawnComponent_Hero` 目前硬编码依赖 `ACBAPawnBase::NAME_ActorFeatureName`（`CBAPawnComponent_Hero.cpp:90-93`），CMC 轨接输入前必须解耦这一点 |

## 不做什么（边界）

- 不改 `ACBAPawnMover` 的移动实现（只删掉它的移动输入接口实现，行为不变）
- 不继承 `ACBAPawnBase`，不改它；CMC 轨的 Experience/ASC 初始化自己写一份
- 不产出 Pawn 蓝图、输入映射资产（IMC/IA）、UMap —— 这些归 GameFeature 内容，另行处理
- 不并入 GASP 现有库（方案 A 已否决）：`Content/Characters/UEFN_Mannequin/**` 全程只读
- 不重建 DMC 骨架 / 网格 / Rig；`Retargeted/` 下只允许**追加曲线**（Phase），不改骨骼与权重
- 不做朝向/锁定逻辑（原 `ApplyOrientationIntent` 的需求暂挂，见开放问题）

## 涉及工作流

- 无（`required_skills: []`）。本轮是 C++ + 测试用 GameFeature 内的动画资产接线，
  不涉及治理编写、资产导入、重定向。

## 验收标准（机器可判优先）

- [ ] `build_editor.py` 0 error
- [ ] `IMovementIntentReceiver` 及其三个 `Apply*` 调用点全部消失（全仓 grep 零命中）
- [ ] `ACBAPawnMover` 不实现任何移动输入接口；`IMoverInputProducerInterface` 由
      `UCBAMoverInputComponent` 实现（当前实况，勿回退到 Pawn 上）
- [ ] `UCBAPawnComponent_Hero` 不含任何具体 InputTag 常量（`InputTag_Move` / `InputTag_Jump`
      在该文件零命中）；绑定方式由 `InputAction->ValueType` 决定
- [ ] 带值输入 GA 在 C++ 侧**只有一个 Abstract 基类**（`UCBAGameplayAbility_EventRoutedInput`）；
      C++ 不配 `AbilityTriggers`，由 `UCBAAbilitySet::GiveGameplayAbilities` 在 `GiveAbility`
      前注入 `Spec.DynamicAbilityTriggers`（CDO 上的 `AbilityTriggers` 必须保持为空）
- [ ] `UCBAAbilitySet` **只**重写 `GiveGameplayAbilities`，把 `InputTag` 绑到
      `DynamicAbilityTriggers`；不新增字段或数组，父类的 dynamic tag 语义保持不变
- [ ] 授予点遍历 `PawnData->AbilitySets` 调 `GiveToAbilitySystem`，**无向下转型**
- [ ] `UCBAMoverInputComponent::ProduceInput` 是**唯一**做 `ControlRotation` 旋转的地方
      （全仓 grep `RotateVector` 只命中这一处与注释）
- [ ] 蓝图子类实现 `ApplyRoutedInput`：Mover 轨调 `SetMoveIntent`，CMC 轨调 `AddInputVector`
- [ ] `UCBAMoverInputComponent::ProduceInput` 不再对意图做 `ControlRotation` 旋转
      （全仓 grep `RotateVector(CachedMoveInputIntent)` 零命中）
- [ ] `ACBACharacterCMC` 存在**非 Abstract** 的蓝图子类，可在 PIE 中 spawn 并 possess
      （`ACBACharacterCMC` 本身是 Abstract，直接 spawn 不可行）
- [ ] Nero locomotion 动画全部带 `Phase` 曲线（`HasCurveOnAssets` 全 HAS）
- [ ] `PSD_Nero_*` 至少一个库可被 `PSS_Default_Mover` 索引，动画条目数 = 预期
- [ ] Mover 轨 AnimBP 四节点接线完成（Output Pose ← MotionMatching ← PoseSearchHistoryCollector
      ← Ref Pose），PIE 中不报 `Samples=0`
- [ ] CMC 轨与 Mover 轨的轨迹来源差异被实测记录（谁的预测更贴合实际位移）

## 爆炸半径

- 允许改动：`Source/cba_game/**`、`specs/**`、`Plugins/GameFeatures/GF_ActionGameTest/**`、
  `Plugins/GameFeatures/DMC_V_Assets/Content/Retargeted/**`（仅追加 Phase 曲线）、
  **`Plugins/ExperienceFramework/Source/ExperienceFrameworkRuntime/` 下的
  `AbilitySystem/ExperienceAbilitySet.{h,cpp}`：把 `GiveToAbilitySystem` 拆成三段 protected
  virtual（属性集 / 能力 / 效果），并给 `FExperienceAbilitySet_GrantedHandles` 加导出宏** ——
  语义不变，只为让 `UCBAAbilitySet` 只重写「授予能力」那一段
- 禁止改动：`Plugins/AssemblyAbilityFramework/**`、`Plugins/SettingsFramework/**`、
  除上述单文件外的 `Plugins/ExperienceFramework/**`、
  `Plugins/GameFeatures/DMC_V_Assets/Content/Mannequin/**`、
  `Plugins/GameFeatures/DMC_V_Assets/Content/Characters/**`、
  `Plugins/GameFeatures/DMC_V_Assets/Content/Pipelines/**`、
  `Content/Characters/UEFN_Mannequin/**`

## 已知缺口（不算本 spec 的验收项，仅登记）

- `path_glob` 约束只绑 `pre_write`；用 shell 删除（`rm`）或编辑器侧删除时约束不求值。
  2026-11-28 清理旧 PoseSearch 资产时实测确认。补不补门禁是 harness 层面的决定。

## 开放问题

- 朝向意图（原 `ApplyOrientationIntent`）归属：CMC 侧靠 `bUseControllerRotationYaw`，Mover 侧靠
  `CachedOrientationIntent`，写入方应为 HeroComponent（它才知道瞄准/锁定态）或 Pawn 自身。
  本轮不实现，等锁定相机落地时一并定。
- `ACBACharacterCMC` 的 Experience/ASC 初始化：第一轮按最小可运行写（能 spawn + possess + 吃输入），
  完整 ASC 初始化在接入 GAS 时补。
- `PSD_Nero_*` 的切分粒度：第一轮只建 loops（Walk/Jog/Run/Idle）验证 MM 能跑，
  再按 GASP 的 Loops/Starts/Stops/Pivots/TurnInPlace 切分扩展。
- 旧的 8 个 `PSD_Nero_*` + `PSS_Nero`（10-29，旧 Nero 骨架）已于 2026-11-28 删除；
  `ABP_NeroMoverMotionMatching` 保留作接线范例（引用已断，属预期）。
