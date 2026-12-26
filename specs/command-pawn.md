---
status: draft
created: "2026-12-26"
updated: "2026-12-27"
active: true
---

# CommandPawn 与玩家控制（俯视）

## 结论（2026-12-26 敲定；2026-12-27 相机/脚本落点更新）

| 项 | 决定 |
|---|---|
| 视角 / 操控 | 俯视 **WC3 风格**：镜头朝向固定（pitch -55.5° / yaw 0，不随 ControlRotation）；滚轮六档缩放（1650→1100 cm）；鼠标贴视口边缘推屏（移动 CommandPawn）；右键点地移动（WASD 可选，非零轴输入会取消点地目标） |
| 受控对象模型 | `ACBACommandPawn` 是通用**不可见指挥壳**（玩家选中单位 → 下指令的载体），不是局内单位；具体能力由对象自己的 AbilitySet / 组件决定（建筑工能建造，是因为这个对象带了建造能力集，不是 CommandPawn 知道建造） |
| 命令怎么下发 | **不另设命令对象 / 队列 / 派发器**：输入 → InputTag → ASC → GA 本身就是命令层（换 InputTag 映射的 GA 即换功能） |
| ASC 归属 | **对象自持**：`ACBACommandPawn` 自带 `UCBAAbilitySystemComponent`（Owner / Avatar = 自己），不寄居 PlayerState；其它场景对象（建筑工 / 塔 / 怪等）同样各自持有自己的 ASC |
| 相机 | 项目走 GameplayCameras：`UGameplayCameraComponent` 挂在 `ACBACommandPawn` 上；**不写相机 C++**，GA 只读写相机变量 `CV_BoomOffset`（`UVector3dCameraVariable`）。rig `CR_SurvivalFollow` = `SetRotationCameraNode(-55.5,0,0)` + `OffsetCameraNode(CameraPose)`，跟随取相机组件世界变换（=CommandPawn） |
| 相机已知债务 | ① Offset 节点平移在 StateTreeCameraDirector 下被应用 2×（变量存半值补偿；根因未定位，修后改回全值）；② `GA_CameraZoom_AS` 里变量对象路径 `LoadObject` 硬编码，计划收进项目配置（见 `Script/Gameplay/Camera/GA_CameraZoom_AS.as`） |
| 能力授予 | `ACBACommandPawn::AbilitySets` = 共享控制集（`AS_Control`：GA_MoveTo_AS / GA_CameraZoom / GA_CameraEdgeScroll）+ 对象自有集；服务器在自持 ASC 初始化完成后授予。`PDA->AbilitySets` 留空（PlayerState ASC 不授予）。`UCBAGameplayAbility::OnGiveAbility` 补 `OnSpawn` 自动激活 |
| 移动 | **CommandPawn 不带移动组件**；会走的对象（建筑工等蓝图）自己加 `UCharacterMoverComponent` + `UCBAMoverInputComponent`（Mover 自动绑 RootComponent 并 gather 输入生产者）。点地目标写进 `UCBAMoverInputComponent::SetMoveTarget`，由 `ProduceInput` 每模拟步解算方向（预测一致；目标不入复制，复制的是 InputCmd） |
| 推屏复制 | `B_CommandPawn` CDO `bReplicateMovement = false`：位置纯客户端本地（推屏用），不被服务器拉回出生点 |

## 类与输入清单

| 类 / 文件 | 职责 |
|---|---|
| `Source/cba_game/Public/Pawn/CBACommandPawn.h` / `.cpp` | `ACBACommandPawn : ACBAPawnBase`：自持 ASC + `UCBAPawnComponent_Hero` + `UGameplayCameraComponent`，无移动组件；覆写 init state 的 `DataAvailable → DataInitialized` 用自持 ASC 初始化 PawnExtension（不依赖 PlayerState）；`OnAbilitySystemInitialized` 在服务器授予 `AbilitySets` |
| `Source/cba_game/Public/Movement/CBAMoverInputComponent.h` / `.cpp` | 新增 `SetMoveTarget / ClearMoveTarget / HasMoveTarget / GetMoveTarget`；`ProduceInput` 加点地目标解算（到达半径内停步并清目标）；轴意图转世界空间改为**仅 Yaw**（俯视镜头带 pitch，完整 ControlRotation 旋转会把水平意图旋出向下分量）；非零轴意图取消点地目标 |
| `Source/cba_game/Public/AbilitySystem/CBAGameplayAbility.h` / `.cpp` | 覆写 `OnGiveAbility`：`ActivationPolicy == OnSpawn` 时补齐自动激活（对齐 Lyra `TryActivateAbilityOnSpawn`；CommandPawn 流程是 InitAbilityActorInfo 后才授予，`OnAvatarSet` 不会触发） |
| `Source/cba_game/Public/Gameplay/CBAGameplayTags.h` / `.cpp` | 新增 `InputTag.MoveTo`、`InputTag.WithValue.CameraZoom`（`InputTag.WithValue.CameraRotate` / `WithValue.Move` / `WithValue.Look` / `Jump` 为测试能力遗留 tag） |
| `Script/Gameplay/Control/GA_MoveTo_AS.as` | 右键 → `DeprojectMousePositionToWorld` → 与 Avatar 水平面求交 → `SetMoveTarget`（LocalOnly；落点夹 40 m 内） |
| `Script/Gameplay/Camera/GA_CameraZoom_AS.as` | 带值 1D 轴 → 六档（`MaxDistance` 1650 → `MinDistance` 1100 线性均分：1650/1540/1430/1320/1210/1100）→ 读写 `CV_BoomOffset`（Vector3d，半值补偿 2×）；两参数由蓝图子类调（原 WC3 原表 1650/1600/1500/1400/1275/1100 非等距，最大偏差 80） |
| `Script/Gameplay/Camera/GA_CameraEdgeScroll_AS.as` | 鼠标贴视口边缘 → 每帧平移 CommandPawn（OnSpawn 常驻 LocalOnly，不依赖输入）；边缘判定/速度参数/平移逻辑全在本类 `OnEdgeScrollTick`（`UFUNCTION()` 回调） |
| `Script/Gameplay/AbilityTask/AbilityTask_Tick_AS.as` | 通用 tick 转发任务 `UAbilityTask_Tick_AS`：只做 `SetIsTickingTask(true)` + `TickTask` 广播顶层 `event FOnAbilityTaskTick(DeltaTime)`，无业务逻辑；GA 侧 `OnTick.AddUFunction(this, FName("..."))` 订阅 |

> AS 脚本目录约定：项目层按机制域分（`Script/Gameplay/<域>/`，如 `Control`、`Camera`、`AbilityTask`（通用能力任务））；GF 专属放 `<GF>/Script/<玩法名>/`（如 `GF_ActionGameTest/Script/ActionGame/`）；文件名/类名统一加 `_AS` 后缀。

## 已落地资产（`GF_StrongholdSurvival` 内容，编辑器）

| 资产 | 说明 |
|---|---|
| `Camera/VC_SurvivalCamera` | `UCameraVariableCollection`：`CV_BoomOffset`（`Vector3dCameraVariable_0`，Guid `1EA41B77…` → VariableID `3165052690`，默认 `(-825,0,0)` 半值） |
| `Camera/CR_SurvivalFollow` | CameraRig：`SetRotationCameraNode(-55.5,0,0, World)` + `OffsetCameraNode(TranslationOffset=CV_BoomOffset, CameraPose)`；Build 已验证 |
| `Camera/CST_SurvivalCamera` / `CA_SurvivalCamera` | StateTree（激活 `CR_SurvivalFollow`）/ CameraAsset；`B_CommandPawn` CDO 的 `GameplayCameraComponent.CameraReference.CameraAsset = CA_SurvivalCamera` |
| `Input/IMC_Survival` / `DA_InputConfig_Survival` / `Actions/IA_MoveTo`、`IA_CameraZoom` | 右键 → `InputTag.MoveTo`；滚轮 → `InputTag.WithValue.CameraZoom`（`IA_CameraRotate` / `IA_CameraRotateHold` 为残留映射，能力已删除） |
| `Abilities/AS_Control` | `UCBAAbilitySet`：`GA_MoveTo_AS`（InputTag.MoveTo）+ `GA_CameraZoom`（InputTag.WithValue.CameraZoom）+ `GA_CameraEdgeScroll`（InputTag 留空，OnSpawn）——两个相机 GA 授予的是 `GA_*_AS` 的蓝图子类（代码在 AS 父类） |
| `Abilities/GA_CameraZoom` / `GA_CameraEdgeScroll` | `GA_CameraZoom_AS` / `GA_CameraEdgeScroll_AS` 的 GameplayAbility 蓝图子类（命名按 `specs/asset-naming.md`），类默认值调参：Zoom=`MaxDistance`、`MinDistance`；EdgeScroll=`EdgeMargin`、`PanSpeed` |
| `Pawns/B_CommandPawn` | `ACBACommandPawn` 蓝图子类（原 `B_CommandPawn_Builder` 已改名）；`bReplicateMovement = false`；`AbilitySets` 授予见 `AS_Control` |
| `Data/PDA_Survival` / `Experiences/B_Experience_StrongholdSurvival` / `Maps/L_Stronghold_Whitebox` | PawnClass 指 `B_CommandPawn`，InputConfig 指 `DA_InputConfig_Survival`；PlayerStart pitch 已归零（不再给 ControlRotation 喂初始俯角） |

## 验收

- [x] `cba_gameEditor` 目标编译通过（含 `CBACommandPawn`、`CBAGameplayAbility::OnGiveAbility`、`CBAMoverInputComponent` 改动）
- [x] AngelScript 编译 0 error（`GA_MoveTo_AS` / `GA_CameraZoom_AS` / `GA_CameraEdgeScroll_AS` / `AbilityTask_Tick_AS`）
- [x] PIE：`B_CommandPawn_C` 授予三个控制 GA；镜头 `(-934.57, -800, 1509.8)` pitch -55.5；滚轮 +1 → 距离 1650→1600
- [ ] PIE 手动验证：右键点地移动、鼠标贴边推屏
- [ ] Listen Server（主机 + 1 非房主客户端）：客户端点地移动，服务端位置一致
