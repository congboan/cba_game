---
status: draft
created: "2026-12-26"
updated: "2026-12-27"
active: true
---

# CommandPawn 与玩家控制（俯视）

## 结论（2026-12-26 敲定；2026-12-27 命令框架 / 相机 / 脚本落点更新）

| 项 | 决定 |
|---|---|
| 视角 / 操控 | 俯视 **WC3 风格**：镜头朝向固定（pitch -55.5° / yaw 0，不随 ControlRotation）；滚轮六档缩放（1650→1100 cm）；鼠标贴视口边缘推屏（移动 CommandPawn）；**左键选中单位；右键 = 上下文命令**（不是固定 MoveTo） |
| 受控对象模型 | `ACBACommandPawn` 是通用**不可见指挥壳**（玩家选中单位 → 下指令的载体），不是局内单位；具体能力由对象自己的 AbilitySet / 组件决定（建筑工能建造，是因为这个对象带了建造能力集，不是 CommandPawn 知道建造） |
| 命令怎么下发 | **不另设命令对象 / 队列 / 派发器；命令 = GAS TargetData（`FCBACommandTargetData`）→ 单位 StateTree 事件（`Command.Context`）+ 单位侧执行**：① 左键 `GA_Select_AS`（CommandPawn ASC，**LocalOnly**）只做选中：按下记点 → GAS `UAbilityTask_WaitInputRelease` 等松手 → 位移 < `DragThreshold`（6 px）点选（`PickCursorTarget`）否则框选（`PickUnitsInScreenRect`）→ `UCBASelectionComponent`；② 右键 `GA_ContextCommand_AS`（CommandPawn ASC，**LocalPredicted**，继承 `UCBAGameplayAbility_Command`）读本机 `UCBASelectionComponent` + 光标落点，组 `FCBACommandTargetData{Location, TargetActor, Units}` → `IssueCommand`：远程客户端走 **GAS TargetData RPC**（`CallServerSetReplicatedTargetData`，同 Lyra RangedWeapon），房主/单机权威端即时分发；③ 服务器端实例 `ActivateAbility` 里 `BeginWaitCommandTargetData` 等 `AbilityTargetDataSetDelegate` 回调 → `DispatchCommandTargetData` 逐单位 `FindComponentByClass<UStateTreeComponent>()` → `SendStateTreeEvent(Command.Context, FCBACommandTargetData)`；**行为语义（移动 / 攻击 / 采集 / 忽略）由单位自己的 StateTree 按目标类型 + 自身能力决定，Command 层不解析**（没有单位接收 GA）。客户端不再有 `Command.Context` 内部事件（`SendContextCommand` / `ReadCommandEvent` 已删） |
| 选中状态 | 存在 `ACBACommandPawn` 的 `UCBASelectionComponent`（**宿主 CommandPawn；纯客户端本地状态、不复制**；`OnSelectionChanged` 委托供 UI 订阅）；无选中时命令在本地被忽略。可命令判定 = 有 ASC 且非玩家控制的 Pawn（`CBACommand::IsCommandableUnit`） |
| 右键多行为 | 由**单位自己的 StateTree** 决定（Command 层只传目标载荷，不分类）。点地 = 移动；攻击 / 采集等在同一 `Command.Context` 通道上由单位状态树扩展 |
| ASC 归属 | **PlayerState 持有（Lyra 模型）**：`ACBACommandPawn` 不自持 ASC，继承 `ACBAPawnBase` 路径（PawnExtension 用 PlayerState ASC 初始化，Owner=PlayerState / Avatar=Pawn）；局内单位（建筑工 / 塔 / 怪等）各自持有自己的 ASC。（12-27 早先曾改为自持 ASC，当天下午按用户纠正改回） |
| 输入按钮队列 | `ACBAPlayerController::PostProcessInput` 驱动 PlayerState ASC 的 `ProcessAbilityInput`（Lyra 原生）：InputTag 按下只把 spec 句柄入队，由它按 `ActivationPolicy` 真正调用 `InternalTryActivateAbility`。12-27 曾为自持 ASC 补驱动 Pawn ASC，已随 ASC 归属改回而回滚 |
| 相机 | 项目走 GameplayCameras：`UGameplayCameraComponent` 挂在 `ACBACommandPawn` 上；**不写相机 C++**，GA 只读写相机变量 `CV_BoomOffset`（`UVector3dCameraVariable`）。rig `CR_SurvivalFollow` = `SetRotationCameraNode(-55.5,0,0)` + `OffsetCameraNode(CameraPose)`，跟随取相机组件世界变换（=CommandPawn） |
| 相机已知债务 | ① Offset 节点平移在 StateTreeCameraDirector 下被应用 2×（变量存半值补偿；根因未定位，修后改回全值）；② `GA_CameraZoom_AS` 里变量对象路径 `LoadObject` 硬编码，计划收进项目配置 |
| 能力授予 | `PDA_Survival->AbilitySets` = 共享控制集 `AS_Control`（`GA_Select_AS` + `GA_ContextCommand_AS` + `GA_CameraZoom` + `GA_CameraEdgeScroll`），由 `CBAPlayerState::SetPawnData` 授予 PlayerState ASC；`ACBACommandPawn` 不再有 `AbilitySets`。`UCBAGameplayAbility::OnGiveAbility` 补 `OnSpawn` 自动激活。`Command.Context` 不再作 GA 触发器（`bTriggerOnCommandContext` 已删），只作单位 StateTree 事件 tag |
| 移动（单位侧） | **CommandPawn 不带移动组件**；会走的单位自带 `UCharacterMoverComponent` + `UCBAMoverInputComponent`（Mover 自动绑 RootComponent 并 gather 输入生产者）。**命令移动由单位 StateTree 的任务直接调 `SetMoveTarget`，不再有单位 GA_MoveTo**；`SetMoveTarget` 契约不变（本地目标 → ProduceInput 每模拟步解算方向进 InputCmd 复制） |
| 推屏复制 | `B_CommandPawn` CDO `bReplicateMovement = false`：位置纯客户端本地（推屏用），不被服务器拉回出生点 |

## 类与输入清单

| 类 / 文件 | 职责 |
|---|---|
| `Source/cba_game/Public/Pawn/CBACommandPawn.h` / `.cpp` | `ACBACommandPawn : ACBAPawnBase`：ASC 与 init state **全部继承基类**（PlayerState ASC 路径，不覆写）；挂 `UCBAPawnComponent_Hero` + `UCBASelectionComponent` + `UGameplayCameraComponent`，无移动组件；**不含命令逻辑**（`IssueCommand`/`ServerIssueCommand` 已移除，改走能力侧） |
| `Source/cba_game/Public/Pawn/CBASelectionComponent.h` / `.cpp` | `UCBASelectionComponent`：选中名单（`GetSelectedUnits` / `SetSelectedUnits` / `ClearSelection` / `PruneInvalidUnits`）+ `OnSelectionChanged` 委托；本地状态不复制 |
| `Source/cba_game/Public/Player/CBAPlayerController.h` / `.cpp` | `PostProcessInput` 驱动 PlayerState ASC 的 `ProcessAbilityInput`（Lyra 原生；本轮未改动，曾加的 Pawn ASC 补驱动已回滚） |
| `Source/cba_game/Private/Player/CBAPlayerState.cpp` | `PostInitializeComponents` 补 `AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn())`（照 Lyra `LyraPlayerState.cpp:167-172`）：ASC 的 `InitializeComponent` 默认 `InitAbilityActorInfo(Owner, Owner)` 把 avatar 指成 PlayerState 自己，会让首次绑 Pawn 时 `PawnExtension::InitializeAbilitySystem` 撞 `ensure(!ExistingAvatar->HasAuthority())` |
| `Source/cba_game/Public/AbilitySystem/CBAGameplayAbility.h` / `.cpp` | 通用 GA 基类：`OnGiveAbility` 补 `OnSpawn` 自动激活、`bHasBlueprintActivateFromEvent` 等脚本 K2_* 事件补判、激活组、`IsLocalControlledInstance`（把非 UFUNCTION 的 `IsLocallyControlled` 暴露给 AS）。**不含命令逻辑**（18:17 抽走） |
| `Source/cba_game/Public/AbilitySystem/CBAGameplayAbility_Command.h` / `.cpp` | **命令 GA 基类（`UCBAGameplayAbility_Command : UCBAGameplayAbility`，Abstract）**，当前只有 `GA_ContextCommand_AS` 继承：命令 RPC 胶水 `IssueCommand`（权威端即时 `DispatchCommandTargetData`；远程客户端 `CallServerSetReplicatedTargetData`）/ `BeginWaitCommandTargetData`（服务器绑 `AbilityTargetDataSetDelegate`）/ `OnCommandTargetDataReady`（回调分发 + `EndAbility`；`EndAbility` 里解绑） |
| `Source/cba_game/Public/Gameplay/CBAGameplayTags.h` / `.cpp` | **tag 更新**：删 `InputTag.MoveTo`；新增 `InputTag.Select` / `InputTag.ContextAction` / `Command`（根）/ `Command.Context`；保留 `InputTag.WithValue.CameraZoom` 等 |
| `Source/cba_game/Public/Gameplay/CBACommandTypes.h` / `Private/Gameplay/CBACommandTypes.cpp` | `FCBACommandTargetData : FGameplayAbilityTargetData`：`Location` + `TargetActor` + `Units`（命令载荷，`FGameplayEventData.TargetData`、GAS TargetData RPC、StateTree 事件 payload 共用）；`NetSerialize`（`Map->SerializeObject` 序列化 Actor；Units 上限 255）+ `TStructOpsTypeTraits<...>::WithNetSerializer = true` |
| `Source/cba_game/Public/Gameplay/CBACommandStatics.h` / `Private/Gameplay/CBACommandStatics.cpp` | 命令静态工具（AS 调用名 `CBACommand::`，AngelScript 剥离 `U` 前缀与 `Statics` 后缀）：`IsCommandableUnit` / `PickCursorTarget`（鼠标射线 + 水平面退化 + 40m 夹取）/ `PickUnitsInScreenRect`（屏幕矩形框选：白盒期 `TActorIterator` + `IsCommandableUnit` 过滤 → `ProjectWorldLocationToScreen` 在矩形内）/ `MakeCommandTargetData`（C++ 内部）/ `DispatchCommandTargetData`（校验 + 去重 + 逐单位 `UStateTreeComponent::SendStateTreeEvent`）；`SendContextCommand` / `ReadCommandEvent` / `ForwardCommandToStateTree` / 单位接收 GA 已删 |
| `Source/cba_game/Public/Movement/CBAMoverInputComponent.h` / `.cpp` | `SetMoveTarget / ClearMoveTarget / HasMoveTarget / GetMoveTarget`；`ProduceInput` 解算点地目标（到达半径停步清目标）；轴意图转世界空间仅 Yaw；非零轴意图取消点地目标 |
| `Script/Gameplay/Control/GA_Select_AS.as` | **LocalOnly 选中 GA（点选 + 框选）**：`InputTag.Select` 按下激活 → 记 `PressPos` → `AngelscriptAbilityTask::WaitInputRelease`（`OnRelease` → `OnSelectReleased`）；松手位移 `< DragThreshold`（6 px）→ 点选（`PickCursorTarget` → `IsCommandableUnit` → `SetSelectedUnits` / `ClearSelection`）；否则 → 框选（屏幕矩形 → `CBACommand::PickUnitsInScreenRect` → `SetSelectedUnits`，0 个则 `ClearSelection`）；不碰命令；无视觉选框 |
| `Script/Gameplay/Control/GA_ContextCommand_AS.as` | **LocalPredicted 右键命令 GA**（继承 `UCBAGameplayAbility_Command`）：`InputTag.ContextAction` → `ActivateAbility`：服务器端 `BeginWaitCommandTargetData()` 等 RPC；本地端拾取光标 + `PruneInvalidUnits` + 读选区 → 空则忽略 → `IssueCommand` → EndAbility |
| ~~`Script/Gameplay/Command/GA_UnitCommand_AS.as`~~ | **已删除**（单位接收 GA；服务器改为 `DispatchCommandTargetData` 直接发 StateTree 事件，`Script/Gameplay/Command/` 目录一并移除） |
| `Script/Gameplay/Camera/GA_CameraZoom_AS.as` | 带值 1D 轴 → 六档（1650/1540/1430/1320/1210/1100）→ 读写 `CV_BoomOffset`（半值补偿 2×）；两参数由蓝图子类调 |
| `Script/Gameplay/Camera/GA_CameraEdgeScroll_AS.as` | 鼠标贴视口边缘 → 每帧平移 CommandPawn（OnSpawn 常驻 LocalOnly）；`OnEdgeScrollTick` |
| `Script/Gameplay/AbilityTask/AbilityTask_Tick_AS.as` | 通用 tick 转发任务 `UAbilityTask_Tick_AS` |
| ~~`Script/Gameplay/Control/GA_MoveTo_AS.as`~~ | **已删除**（旧右键占位；命令层改由上述 GA，移动归单位 StateTree） |

> AS 脚本目录约定：项目层按机制域分（`Script/Gameplay/<域>/`，如 `Control`、`Camera`、`AbilityTask`）；GF 专属放 `<GF>/Script/<玩法名>/`；文件名/类名统一加 `_AS` 后缀。

## 已落地资产（`GF_StrongholdSurvival` 内容，编辑器）

| 资产 | 说明 |
|---|---|
| `Camera/VC_SurvivalCamera` | `UCameraVariableCollection`：`CV_BoomOffset`（`Vector3dCameraVariable_0`，默认 `(-825,0,0)` 半值） |
| `Camera/CR_SurvivalFollow` | CameraRig：`SetRotationCameraNode(-55.5,0,0, World)` + `OffsetCameraNode(TranslationOffset=CV_BoomOffset, CameraPose)`；Build 已验证 |
| `Camera/CST_SurvivalCamera` / `CA_SurvivalCamera` | StateTree（激活 `CR_SurvivalFollow`）/ CameraAsset；`B_CommandPawn` CDO 的 `GameplayCameraComponent.CameraReference.CameraAsset = CA_SurvivalCamera` |
| `Input/IMC_Survival` / `DA_InputConfig_Survival` / `Actions/IA_Select`、`IA_ContextAction`、`IA_CameraZoom` | 左键 → `InputTag.Select`（`GA_Select_AS`）；右键 → `InputTag.ContextAction`（`GA_ContextCommand_AS`）；滚轮 → `InputTag.WithValue.CameraZoom`。`IA_MoveTo` 已删（原映射/DA 条目已替换） |
| `Abilities/AS_Control` | `UCBAAbilitySet`：`GA_Select_AS`（InputTag.Select）+ `GA_ContextCommand_AS`（InputTag.ContextAction）+ `GA_CameraZoom`（InputTag.WithValue.CameraZoom）+ `GA_CameraEdgeScroll`（InputTag 留空，OnSpawn 自动激活）。旧 `GA_MoveTo_AS` 条目已移除 |
| `Abilities/GA_CameraZoom` / `GA_CameraEdgeScroll` | 相机 GA 蓝图子类（调参用） |
| `Pawns/B_CommandPawn` | `ACBACommandPawn` 蓝图子类；`bReplicateMovement = false`；能力集不在 Pawn 上（见 PDA） |
| `Data/PDA_Survival` / `Experiences/B_Experience_StrongholdSurvival` / `Maps/L_Stronghold_Whitebox` | PawnClass 指 `B_CommandPawn`，InputConfig 指 `DA_InputConfig_Survival`，`AbilitySets` = [`AS_Control`]（PlayerState ASC 授予）；PlayerStart pitch 归零 |
| 项目配置 | `cba_game.uproject` 补 `StateTree` 插件（`GameplayStateTree` 已有）；`Source/cba_game/cba_game.Build.cs` 私有依赖加 `GameplayStateTreeModule` + `StateTreeModule`（`CBACommandStatics.cpp` 用 `UStateTreeComponent::SendStateTreeEvent`） |

## 验收

- [x] `cba_gameEditor` 编译通过（2026-12-27 晚，含 `CBAGameplayAbility`、`CBACommandTypes`/`.cpp`、`CBACommandStatics`、`CBASelectionComponent`、`CBACommandPawn`、`CBAAbilitySet` 改动；`CBAPlayerController` 已回滚到改动前；Rider session 473）
- [x] AngelScript 编译 0 error（`GA_Select_AS`（重写）/ `GA_ContextCommand_AS` / 相机 / AbilityTask；仅既有 `StaticClass` deprecation warning）
- [x] PIE：`CBAPlayerState_0.AbilitySystemComponent`（PlayerState ASC）授予 `GA_Select_AS`、`GA_ContextCommand_AS`、`GA_CameraZoom_C`、`GA_CameraEdgeScroll_C`、`GA_AssemblyEventRouter`；`GetAbilitySystemComponent(B_CommandPawn_C_0)` 与 PlayerState ASC 为同一对象，Pawn 组件含 `CBASelectionComponent` 不含 ASC
- [x] PIE 冒烟（2026-12-27 18:0x，改 LocalPredicted + 组件 + TargetData RPC 后）：`InputToolset` 右键注入 → `GA_ContextCommand_AS` 激活（日志「光标未落在可拾取位置」——自动 PIE 视口 0×0）；`CBACommand::SendContextCommand` 空选区 → `GA_Select_AS` 日志「未选中任何单位，命令被忽略」；选区 `[CommandPawn]` 再发 → `DispatchCommandTargetData: Command.Context → 0/1 单位`（跳过 Instigator，符合预期）；PIE 启动 0 ensure / 0 error
- [x] 抽基类后回归（2026-12-27 18:26，Rider session 491，DLL 18:21:55；AS 0 error）：`GA_Select_AS` 继承 `UCBAGameplayAbility_Command`；PIE 授予列表仍含 `GA_Select_AS`（`Command.Context` 动态触发写入成功）；`SendContextCommand` 空选区 →「未选中任何单位」；选区 `[CommandPawn]` → Verbose「DispatchCommandTargetData: Command.Context → 0/1 单位」；PIE 0 ensure / 0 error
- [x] 组件化拆分回归（2026-12-27 18:46，Rider session 509，DLL 18:42:22；AS 0 error）：`GA_Select_AS` 改 LocalOnly 只做选中、`GA_ContextCommand_AS` 改 LocalPredicted 继承 `UCBAGameplayAbility_Command`；PIE 授予含两 GA；右键注入 → `GA_ContextCommand_AS` 日志「光标未落在可拾取位置」（房主分支 `BeginWaitCommandTargetData` 返回 false → 走拾取）；预置选区 `[CommandPawn]` + 左键注入 → `GA_Select_AS` 日志「点到非可命令对象，清空选中」，选区变 0；PIE 0 ensure / 0 error
- [x] 框选实现回归（2026-12-27 19:03，Rider session 527，DLL 18:58:48；AS 0 error）：`GA_Select_AS` 加 `UAbilityTask_WaitInputRelease` + `DragThreshold`；左键注入 → `GA_Select_AS` 激活并输出「取不到光标位置（无视口），选中被忽略」（自动 PIE 视口 0×0，`GetMousePosition` false → 早退；松手回调与框选命中路径待真实 PIE 手动验证）；Python 调 `CBACommandStatics.pick_units_in_screen_rect` 正常返回空数组（场景无单位）；PIE 0 ensure / 0 error
- [x] PIE：镜头 `(-934.57, -800, 1509.8)` pitch -55.5；滚轮 +1 → 距离 1650→1600（前次已验证，未回归）
- [ ] PIE 手动验证（需真实光标视图）：左键点单位选中 / 拖拽框选（含 `WaitInputRelease` 松手回调）→ 右键点地 / 点目标；鼠标贴边推屏
- [ ] 单位侧接入：单位 Actor（自持 ASC + Mover + StateTree）StateTree 事件转移处理 `Command.Context`；移动任务直接调 `SetMoveTarget`（无需单位 GA / AbilitySet）
- [ ] Listen Server（主机 + 1 非房主客户端）：验证客户端 `CallServerSetReplicatedTargetData` → 服务器 `OnCommandTargetDataReady` → 分发/行为一致（单机 PIE 只覆盖了房主权威分支）

## 待办 / 已知限制

- **单位系统未建**：单位 Actor / StateTree / 单位归属规则都还没有；`IsCommandableUnit` 目前只按「有 ASC 且非玩家控制 Pawn」判定。SelectionComponent 只在客户端 → 服务器无法验证「选中过谁」，只能对 TargetData 里的 Units 做归属校验（随单位系统补）。
- **服务器端等 TargetData 无超时**（2026-12-27 决定先不做）：远程客户端发出 LocalPredicted 激活但没发 `CallServerSetReplicatedTargetData`（断线/取消）时，服务器端 GA 实例会挂着等回调直到会话结束。
- **SelectionComponent 挂 CommandPawn** → 换 Pawn 时选中清空（可接受）；如需跨 Pawn 保留要移到 PlayerState / PlayerController。
- **自动 PIE 视口 0×0**：`DeprojectMousePositionToWorld` 在自动 PIE 不可用（`PickCursorTarget` 返回 false 并打日志）；真实 PIE 手动验证可行。
- 客户端不再有 `Command.Context` 内部事件（`bTriggerOnCommandContext` / `SendContextCommand` / `ReadCommandEvent` 已删）；`Command.Context` 仅作单位 StateTree 事件 tag（`DispatchCommandTargetData` 使用）。`FExperienceAbilitySet_GameplayAbility` 只有 `InputTag` 一个触发字段，未改 ExperienceFramework 插件。
