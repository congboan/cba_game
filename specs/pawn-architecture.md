---
status: confirmed
created: "2026-10-28"
---

# Pawn 基类分层与可插拔移动方案

## 做什么

在 `Source/cba_game` 建立方案无关的 Pawn 基类，并把 **Mover + Motion Matching** 作为第一种
移动方案落地。后续 CMC、Lyra 等方案各自新增子类，不动基类。

## 为什么单独成 spec（归属判断）

| 维度 | Pawn 基类 | dmc-motion-matching |
|---|---|---|
| 宿主 | `Source/cba_game/Public/Pawn/**`（Project Base 层） | `DMC_V_Assets` 资产 + AnimBP |
| 生命周期 | 跨方案长期存在 | 一套 locomotion 管线 |
| 删除条件 | 项目整体架构变更才删 | 换动画方案即可删 |
| 测试归属 | 每个方案自己的子类 | MM 数据库匹配质量 |

两者共享 Experience 初始化契约，但归属不同，不合并。

## 分层

```
APawn
└── ACBAPawnBase            (抽象) Experience 生命周期 + Capsule + Mesh
    ├── ACBAPawnMover       (抽象) UCharacterMoverComponent + IMoverInputProducerInterface
    │   └── <方案实例>        Mover + MotionMatching（AnimInstance 侧接轨迹）
    ├── ACBAPawnCMC         (未来) UCharacterMovementComponent
    └── ACBAPawnLyra        (未来) Lyra 式组件栈
```

`ACBAPawnBase` 不持有任何 MovementComponent —— 移动能力由子类注入，这是"多方案"的边界。

## Experience 契约（实测，勿改）

| 事实 | 依据 |
|---|---|
| GameMode 用 `UExperiencePawnData::PawnClass` 决定 spawn 的类 | `ExperienceGameMode.cpp:155-166` |
| spawn 后必须能 `FindPawnExtensionComponent`，否则报错且不设 PawnData | `ExperienceGameMode.cpp:191-201` |
| init state 由 `UExperiencePawnExtensionComponent` 自己 `RegisterInitStateFeature()` | `ExperiencePawnExtensionComponent.cpp:50` |
| **Pawn 侧必须自行注册 GameFrameworkComponentReceiver**，插件只在 HUD 里做 | 插件内仅 `ExperienceHUD.cpp:15,27` 命中 |
| init state 链：Spawned → DataAvailable → DataInitialized → GameplayReady | `ExperiencePawnExtensionComponent.cpp:205-235` |

因此基类的 `PostInitializeComponents` / `BeginPlay` / `EndPlay` 三个时机必须分别做
Add / SendGameActorReady / Remove。漏任何一个，组件扩展事件不会派发。

## 不做什么

- 不实现 `IAbilitySystemInterface`，不在基类创建 ASC：GAS 归属（AAF 还是独立 ASC）尚未定，
  基类只留覆盖点，避免把未定的架构固化进基类
- 不建相机组件：项目选型是 GameplayCameras 插件（root skill「相机系统选型」），
  且该插件尚未启用
- 不改 `Plugins/ExperienceFramework/**`：它是既有宿主，契约按现状适配
- 不做输入映射资产（IMC/IA）：输入资产属于后续 GameFeature 内容

## 验收

- [ ] `build_editor.py` 0 error
- [ ] `ACBAPawnBase` 为 abstract，`ACBAPawnMover` 为 abstract，均可被蓝图派生
- [ ] `ACBAPawnMover` 实现 `IMoverInputProducerInterface`，输入按 `FCharacterDefaultInputs` 写入
- [ ] `UCBAAnimInstance_MotionMatching` 能在初始化时绑定 `UMoverTrajectoryPredictor`
- [ ] 无引擎绝对路径硬编码

## 开放问题

- ASC 挂载点：等 AAF 的 Give 契约定案（见 `specs/aaf-*`）后再决定基类是否持有 ASC
