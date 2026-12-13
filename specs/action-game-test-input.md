---
status: confirmed
created: "2026-12-06"
---

# GF_ActionGameTest 输入映射修正

修正 `IMC_ActionGameTest` 的键位语义，使 W/S/A/D 与鼠标视角在 Enhanced Input 下产生正确的二维轴值。本轮只改 IMC 资产本身；Experience 接线、AS_Nero 能力授予、手柄映射不在范围内。

## 现状与证据

资产原有 7 条 mapping（`W` `S` `D` `A` `MouseX` `MouseY` `SpaceBar`）。**`Modifiers` 数组里有元素，但元素全是 null 引用**（editor 内实测：W=1、S=2、A=1、D=0、MouseY=1），数量分布与 2026-12-05 记录的原始设计完全一致 —— 结构画对了，对象没建出来。静态解析 uasset 时看不到 `InputModifier*` 类名，原因就在这里，不是「没配」。

后果：

- 无有效 modifier 时，键盘键是 Boolean 值、原始值只落在 X：`InputActionValue.h:43`、`:125-140`
- Axis2D 合并走 `TakeHighestAbsoluteValue` 逐分量取最大：`EnhancedPlayerInput.cpp:489-511`
  → W/S/A/D 全部输出 `(1,0)`，S 不是后退、A 不是左移
- `MouseX` / `MouseY` 都是 1D 轴，`UPlayerInput` 一律写入 `.X`：`PlayerInput.cpp:332`
  → IA_Look 的 Y 恒为 0
- 无 trigger 时 Boolean action 按非零即 Triggered：`EnhancedPlayerInput.cpp:478`
  → 按住 Space 每帧都触发

## 轴约定（由消费端决定）

`GA_Move_Mover` 的图里做了 X/Y 交换：`BreakInputActionValue.X → MakeVector.Y`、
`BreakInputActionValue.Y → MakeVector.X`（蓝图 toolset 实测引脚连接）。

因此 IMC 的输出约定是 **X=右 / Y=前**，经 BP 交换后变成 `MakeVector(X=前, Y=右)` 交给
`SetMoveIntent`，与 `CBAMoverInputComponent.h:33` 声明的控制空间一致。

## 爆炸半径

可写：

- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Input/IMC_ActionGameTest.uasset`
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Experiences/B_Experience_ActionGameTest.uasset`（接 Add Input Mapping）
- `Source/cba_game/Private/Pawn/CBAPawnComponent_Hero.cpp`（InputComponent 状态门 + init state 监听）
- `Source/cba_game/Private/Pawn/CBAPawnBase.cpp`（init state 监听 + 精确状态匹配放宽）
- `Saved/InputMappingGen/**`（声明文件与生成器；不进包，也不进 git）
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Abilities/GA_Look.uasset`（新建）
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Abilities/GA_Jump.uasset`（新建）
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Abilities/AbilitySets/AS_Nero.uasset`（加两条授予）
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Abilities/GA_Move_Mover.uasset`（基类改名后重建事件节点）
- `Source/cba_game/Public/AbilitySystem/CBAGameplayAbility_EventRoutedInput.h`（新建）
- `Source/cba_game/Private/AbilitySystem/CBAGameplayAbility_EventRoutedInput.cpp`（新建）
- `Source/cba_game/Public/AbilitySystem/CBAGameplayAbility_InputForward.h`（删除）
- `Source/cba_game/Private/AbilitySystem/CBAGameplayAbility_InputForward.cpp`（删除）
- `Source/cba_game/Public/Movement/CBACharacterMovementComponent.h`（注释同步类名）
- `Config/DefaultEngine.ini`（CoreRedirects 段）

只读（本轮不改）：

- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Input/Actions/IA_*.uasset`
- `Plugins/GameFeatures/GF_ActionGameTest/Content/Gameplay/Input/DA_InputConfig_ActionGameTest.uasset`
- `Plugins/ExperienceFramework/**`、`Source/**`（除上面列出的文件）、`harness/**`、`.workbuddy/**`

## 实际配置（已落盘）

IA_Move：

| Key | Modifiers | ActionValue | BP 交换后 |
|---|---|---|---|
| W | SwizzleAxis（YXZ） | (0, 1) | (1, 0) 前 |
| S | SwizzleAxis（YXZ）→ Negate（仅 Y） | (0, -1) | (-1, 0) 后 |
| A | Negate（仅 X） | (-1, 0) | (0, -1) 左 |
| D | 无 | (1, 0) | (0, 1) 右 |

IA_Look：

- `MouseX` 保持无 modifier（占 X 轴）
- `MouseY` = `SwizzleAxis(YXZ)` → `Negate`（仅 Y）。**顺序不可颠倒**：
  Swizzle 先把 1D 值从 X 挪到 Y，Negate 此时才取反得到效；
  顺序反了 Negate 会作用在已经空掉的 X 上，等于没加。
- 取反 = **反转 Y 轴**（鼠标下移抬头）。这是用户习惯，不是引擎默认。
  引擎默认（不反）是鼠标下移低头：`MouseY` delta 为正 → `AddPitchInput(+)`
  → `RotationInput.Pitch += Val × InputPitchScale(-2.5)` → pitch 减少。

IA_Jump：

- `SpaceBar` 挂 `InputTriggerPressed`。无 trigger 时 `EnhancedPlayerInput` 按「非零即 Triggered」
  （`EnhancedPlayerInput.cpp:478`），按住空格每帧都会 `Triggered` → 每帧
  `AbilityInputTagPressed` → 落地后只要还按着就再次满足 `CanActorJump` → **连跳**。
  加 trigger 后 `Triggered` 只在值从 0 变非 0 的那一帧发出，按住不会连跳。
- 手柄 `Gamepad_FaceButton_Bottom` 尚未启用（见「不做」），草稿留在 `imc_mappings.json` 的
  `_pending` 里，同样带 `InputTriggerPressed`。

## 生成器（Saved/InputMappingGen/）

手工改一次可以，但补手柄、加 trigger 时会反复改同一个数组，所以把规则数据化：

| 文件 | 作用 |
|---|---|
| `imc_mappings.json` | 声明 action / key / modifiers / triggers |
| `apply_imc_mappings.py` | 读 JSON → 比对现状 → 只重建不一致项 → 事务内保存 |

用法（编辑器 Python）：

```
exec(open(r"<Project>/Saved/InputMappingGen/apply_imc_mappings.py", encoding="utf-8").read())
run(r"<Project>/Saved/InputMappingGen/imc_mappings.json", dry_run=True)   # 只看 diff
run(r"<Project>/Saved/InputMappingGen/imc_mappings.json", dry_run=False)  # 落盘
verify(r"<Project>/Saved/InputMappingGen/imc_mappings.json")              # 回读一致性
```

已验证：幂等（重复跑 pending_changes=0）、写路径（往返删改恢复）、`create` 新建
（Gamepad_Left2D 加到 8 条后清理回 7）、FKey 保存后有效。

FKey 的坑：`unreal.Key("W")` 会报 `call() takes at most 0 arguments`（StructBase 只有默认构造），
必须 `unreal.Key()` 后 `set_editor_property("key_name", ...)`；这样造出来的键
`key_is_valid` / `key_is_axis2d` 均正常。

## init state 链修复（`InitializePlayerInput` 不被调用）

三个独立缺陷叠在一起，全都挡住了输入绑定。

### 1. `Spawned → DataAvailable` 缺 InputComponent 门

`UCBAPawnComponent_Hero::CanChangeInitState` 只查 `IsLocallyControlled()` + `Controller`，
而 `Pawn->InputComponent` 由 `PawnClientRestart` 创建，晚于 `PossessedBy`。

`HandleChangeInitState` 里的 `if (Pawn && Pawn->InputComponent)` 静默跳过，且 init state
不回退 —— 一旦错过就永久不再触发。

修法：对齐 `LyraHeroComponent.cpp:116-125`，本地受控时 `Pawn->InputComponent == nullptr`
就 `return false`，让 Hero 停在 `Spawned` 等 `PawnClientRestart`。

### 2. `OnActorInitStateChanged` 监听错了对象和状态

| | 项目（修复前） | Lyra |
|---|---|---|
| `BindOnActorInitStateChanged` | `(NAME_None, ...)` | Hero: `(PawnExtension::NAME, ...)` |
| 回调过滤 | `FeatureName != self && State == DataAvailable` | Hero: `FeatureName == PawnExtension && State == DataInitialized` |

`PawnExtension` 要等**所有** feature（`NAME_None` + `DataAvailable`）；而 Pawn 和 Hero 要等
**某个特定** feature 到 `DataInitialized`。项目把前者的写法套到了后两者上，导致
`PawnExtension → DataInitialized` 那次事件被 `if` 挡掉。

### 3. `HasFeatureReachedInitState` 是精确状态匹配

实测日志（`Pawn CanChangeInitState DataAvail->DataInit ExtReady=0` 紧跟
`OnActorInitStateChanged Feature=PawnExtension State=DataInitialized`）证明：即使刚收到
`DataInitialized` 通知，查询仍返回 0 —— `PawnExtension` 在同一次 `ContinueInitStateChain`
里一路冲到 `GameplayReady`，`DataInitialized` 已经过去。

Lyra 只有 2 个 feature，链短撞不上；项目多一个 `ACBAPawnBase` feature 就暴露了。

修法：判据改成 `DataInitialized || GameplayReady`，回调也同时认这两个状态。

### 验证（PIE 实测日志）

```
Pawn CanChangeInitState DataAvail->DataInit   HasPS=1 ExtReady=1
Pawn HandleChangeInitState DataAvailable -> DataInitialized
Pawn HandleChangeInitState DataInitialized -> GameplayReady
Hero HandleChangeInitState DataAvailable -> DataInitialized
Hero InitializePlayerInput entered bReadyToBindInputs=0 IC=PawnInputComponent0
```

`ExtReady: 0 → 1`，`InitializePlayerInput` 进入，用户 PIE 实测角色可移动。
诊断日志（`[CBA-DIAG]`）已全部删除，最终编译 `UBT Exit Code: 0`。

## 验收

1. 资产 name table 出现 `InputModifierSwizzleAxis` / `InputModifierNegate` / `bX` / `bY` / `bZ`，不再有 null 元素。
2. 7 条 mapping 与键位保持原样，只有 modifiers 变化。
3. 文件大小 4629 → 5569 B，`save_asset` 落盘、mtime 更新（2026-12-06 14:36）。

## 接线（已完成）

`B_Experience_ActionGameTest` 的 CDO `Actions` 加了一条 `Add Input Mapping`：

| 字段 | 值 |
|---|---|
| InputMapping | `/GF_ActionGameTest/Gameplay/Input/IMC_ActionGameTest` |
| Priority | 0 |
| bRegisterWithSettings | true |

落盘 4809 → 6617 B，`DefaultPawnData` / `GameFeaturesToEnable` 复核未被破坏。

**为什么不用 Python 直接写**：`FExperienceInputMappingContextAndPriority` 是裸 `USTRUCT()`
（`ExperienceGameFeatureAction_AddInputContextMapping.h:15`），没有 `BlueprintType`，
`unreal` 模块里根本没有这个类型，`act.get_editor_property("InputMappings")` 能读到 Array
但 append 任何元素都失败。

正解是 `EditorToolset.ObjectToolset.SetProperties` —— 它走 C++ 反射而不是 Python 类型转换：

```json
{"Actions": [{
  "refPath": "/Script/ExperienceFrameworkRuntime.ExperienceGameFeatureAction_AddInputContextMapping",
  "InputMappings": [{
    "InputMapping": "<包名>.<对象名>",
    "Priority": 0,
    "bRegisterWithSettings": true
  }]
}]}
```

两个坑：
1. `TSoftObjectPtr` 必须给 `/GF/.../IMC_ActionGameTest.IMC_ActionGameTest`（包.对象），
   只给包路径会报 `is not a valid object path`。
2. 这个 action 类本身也没 `BlueprintType`，`getattr(unreal, ...)` 拿不到，
   要 `unreal.load_object(None, "/Script/ExperienceFrameworkRuntime.ExperienceGameFeatureAction_AddInputContextMapping")`。
   拿到的实例 Python 类型退化成 `GameFeatureAction`，属性只能用原始名 `InputMappings`，没有 snake_case 别名。

## 不做

- 不补手柄映射（Gamepad_Left2D / Right2D / FaceButton_Bottom）

## Look / Jump 能力（本轮新增）

现状：`AS_Nero` 只授予 `GA_Move_Mover`；`GA_Look` / `GA_Jump` 资产**不存在**。
`DA_InputConfig_ActionGameTest` 的三条映射（IA_Move/IA_Look/IA_Jump）本身是对的。

授予侧零改动：`CBAAbilitySet.cpp:38-50` 已按 `InputTag_WithValue` 根标签分流 ——
带值走 `DynamicAbilityTriggers`（GameplayEvent），不带值走 `DynamicSpecSourceTags`（按钮队列）。

**Look**（`InputTag.WithValue.Look` → GameplayEvent）：

- `GA_Look` 父类用 `UCBAGameplayAbility_EventRoutedInput`（原名 `_InputForward`，见末节改名记录）。
  蓝图拿不到 `TriggerEventData` 的 `FInputActionValue`（`K2_ActivateAbility` 无 payload 参数），
  所以必须借它的 C++ 解包：`InstancedEventData` → 调 `ApplyRoutedInput` 钩子。
- 钩子内：`Break Input Action Value` → `AddYawInput(X)` / `AddPitchInput(Y)` → `EndAbility`
- 基类名是 Move 语义，功能是「带值输入转发」；命名整理记为技术债。

**Jump**（`InputTag.Jump` → `AbilityInputTagPressed` → `DynamicSpecSourceTags` 精确匹配）：

- `GA_Jump` 父类 `UCBAGameplayAbility`
- 钩子内：`Get Component by Class(UCharacterMoverComponent)` → `CanActorJump()` →
  `Jump()` → `EndAbility`
- `UCharacterMoverComponent::Jump()` 是 `BlueprintCallable`，内部
  `QueueInstantMovementEffect(FJumpImpulseEffect)`（`CharacterMoverComponent.cpp`），
  跳跃高度取 `UCommonLegacyMovementSettings::JumpUpwardsSpeed`。**不需要改
  `CBAMoverInputComponent` 去写 `bIsJumpPressed`**。

**一处文档失真**（已在改名时同步修正）：旧头文件写「触发靠 GA 蓝图 CDO 的
`AbilityTriggers` 声明」，但实测 `GA_Move_Mover` 的 CDO `AbilityTriggers` 是空数组 ——
实际由 `CBAAbilitySet.cpp` 的 `GiveGameplayAbilities` 在 `GiveAbility` 前注入
`DynamicAbilityTriggers`。新头文件已按事实重写，并标注「CDO 必须保持为空」。

### 实际落盘

| 资产 | 内容 |
|---|---|
| `GA_Look` | 39732 B，父类 `CBAGameplayAbility_EventRoutedInput`，`BS_UP_TO_DATE` |
| `GA_Jump` | 36003 B，父类 `CBAGameplayAbility`，`BS_UP_TO_DATE` |
| `AS_Nero` | 2915 B，3 条授予 |

`GA_Look` 图：

```
ApplyRoutedInput.then → AddYawInput.execute → AddPitchInput.execute → EndAbility.execute
ApplyRoutedInput.InputValue → BreakInputActionValue.InActionValue
  X → AddYawInput.Val
  Y → AddPitchInput.Val
GetPlayerController.ReturnValue → AddYawInput.self / AddPitchInput.self
```

`GA_Jump` 图：

```
K2_ActivateAbility.then → CastToCharacterMoverComponent.execute
  Cast.CastFailed → EndAbility.execute
  Cast.then → Branch.execute
    Branch.then → Jump.execute → EndAbility.execute
    Branch.else → EndAbility.execute
GetAvatarActorFromActorInfo.ReturnValue → GetComponentByClass.self
GetComponentByClass(ComponentClass=/Script/Mover.CharacterMoverComponent).ReturnValue → Cast.Object
Cast.AsCharacterMoverComponent → CanActorJump.self / Jump.self
CanActorJump.ReturnValue → Branch.Condition
```

`AS_Nero` 三条：

| Ability | InputTag | Level | 注册路径 |
|---|---|---|---|
| `GA_Move_Mover` | `InputTag.WithValue.Move` | 1 | dynamicAbilityTriggers (GameplayEvent) |
| `GA_Look` | `InputTag.WithValue.Look` | 1 | dynamicAbilityTriggers (GameplayEvent) |
| `GA_Jump` | `InputTag.Jump` | 1 | dynamicSpecSourceTags (按钮队列) |

### 踩到的坑

1. **`FExperienceAbilitySet_GameplayAbility::Ability` 不能在实例上改** ——
   `set_editor_property` 报 `cannot be edited on instances`。必须走
   `EditorToolset.ObjectToolset.SetProperties`（C++ 反射），JSON 字段是 camelCase
   （`ability` / `abilityLevel` / `inputTag.tagName`），类用
   `/GF/.../GA_Look.GA_Look_C`。
2. **`unreal.Class` 没有 `get_super_class()` / `get_parent_class()`** —— 读父类只能靠
   Blueprint toolset 的 `GetParent`，或读 CDO 的 `get_class().get_name()`。
3. **`ConnectPins` 的返回值不可靠** —— 返回 `false`/`None` 但连线其实成功了。
   验证必须回读 `GetConnectedSubgraph` 的 `connectedPins`，不能信返回值。
4. **`GetComponentByClass` 的 `ComponentClass` 用 `SetPinValue` 设**，
   值写 `/Script/Mover.CharacterMoverComponent`（返回 None 但不影响）。

### PIE 验证（2026-12-06 17:0x）

```
rot_before      [pitch 0.0,  yaw 180.0]
ApplyInput(IA_Look, x=1) 0.4s → yaw 182.5    (+2.5 = AddYawInput(1) × InputYawScale)
ApplyInput(IA_Look, y=1) 0.4s → pitch 357.5  (-2.5，鼠标下拉=低头，方向正确)
ApplyInput(IA_Jump, x=1) 0.1s → z 100.0 → 峰值 223.3 → 落回 98.2
```

跳跃高度约 123 单位，来源 `UCommonLegacyMovementSettings::JumpUpwardsSpeed`。
`z` 落点 98.2 比起身 100.0 低 1.8，是 Mover 落地吸附，正常。

**方向说明**：`MouseY` 的原始值是屏幕 Y 增量（向下为正），所以鼠标上推得到负值，
经 `AddPitchInput` 后 pitch 增加（抬头）。链路方向正确，不需要额外 Negate。

## 基类改名：`InputForward` → `EventRoutedInput`

### 为什么改

`UCBAGameplayAbility_InputForward` 这个名字有三层问题：

1. **词性歧义**：UE 里 `Forward` 几乎总指方向（`GetActorForwardVector`、`MoveForward`）。
   `InputForward` 会被读成「输入的**前方**」，即「前进输入」，与实际功能相反。
   英文表达「转发」应是 `InputForwarding` / `InputRelay` / `InputForwarder`。
2. **丢掉核心定语**：本类与「无值按钮」路径的唯一差别是带 `FInputActionValue` payload，
   名字里一个字都没提。
3. **与本项目既有词汇脱节**（最要命）：`UCBAPawnComponent_Hero` 早已把「带值转发」
   命名为 `Input_EventRouted` / `Input_EventRoutedCompleted`，「无值」命名为
   `Input_AbilityPressed` / `Released`。组件侧叫 EventRouted，基类却另起 InputForward，
   同一概念两个词。

### 改了什么

| 项 | 旧 | 新 |
|---|---|---|
| 类名 | `UCBAGameplayAbility_InputForward` | `UCBAGameplayAbility_EventRoutedInput` |
| 文件 | `CBAGameplayAbility_InputForward.h/.cpp` | `CBAGameplayAbility_EventRoutedInput.h/.cpp`（旧文件删除） |
| 蓝图钩子 | `ApplyMoveInput` | `ApplyRoutedInput` |
| 钩子 DisplayName | `Apply Move Input` | `Apply Routed Input` |

新头文件注释按事实重写，明确「服务于 `InputTag.WithValue.*` 全部输入，不限于移动」，
并修正「触发靠 CDO AbilityTriggers」这句反事实描述。

### CoreRedirects 只保住了一半

`Config/DefaultEngine.ini` 新增：

```ini
[CoreRedirects]
+ClassRedirects=(OldName="/Script/cba_game.CBAGameplayAbility_InputForward",NewName="/Script/cba_game.CBAGameplayAbility_EventRoutedInput")
+FunctionRedirects=(OldName="/Script/cba_game.CBAGameplayAbility_InputForward:ApplyMoveInput",NewName="/Script/cba_game.CBAGameplayAbility_EventRoutedInput:ApplyRoutedInput")
```

实测结果（编译 + 重启后）：

| 项 | ClassRedirects 效果 |
|---|---|
| 蓝图父类 | ✅ 自动变成 `CBAGameplayAbility_EventRoutedInput` |
| 图内连线 | ✅ 全部保留（Move 9 条 / Look 8 条，与改名前一致） |
| `ListEvents` 名称 | ✅ 显示 `ApplyRoutedInput`，旧名零残留 |
| **`K2Node_Event` 实际绑定** | ❌ **仍是旧函数**，节点 typeId 还是 `AddEvent\|CBA\|Input\|EventApplyMoveInput` |

后果：**编译不报错、蓝图状态 `BS_UP_TO_DATE`，但 PIE 里 Move 和 Look 完全无响应、Jump 正常**
（Jump 走 `DynamicSpecSourceTags` 按钮队列，不经过这个基类，所以不受影响）。
`BlueprintImplementableEvent` 在蓝图里没有实现时就是空函数，C++ 调用静默返回。

### 修法：删掉旧事件节点重建

```python
await call_tool("BlueprintToolsets.BlueprintToolset.DeleteNode", node=old_event_node)
r = await call_tool("BlueprintToolsets.BlueprintToolset.AddEvent",
                    blueprint=bp, eventName="ApplyRoutedInput", position={"x": 0, "y": 0})
# 然后按 dump 出的原始连线重连
```

一个坑：`AddEvent` 只认名为 `EventGraph` 的图。`GA_Move_Mover` 的图叫
`Gameplay Ability Graph`（不是 GA 默认图名），`AddEvent` 直接报
`Blueprint GA_Move_Mover has no event graph.`。改用 `CreateNode` +
typeId `AddEvent|CBA|Input|EventApplyRoutedInput`。

### 另一个坑：PIE 运行中保存静默失败

`EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)` 在 PIE 运行时返回
**`False` 且不报错**，磁盘 mtime 不变。必须先 `editor_request_end_play()` 再保存。
本次因此多绕了一轮：重建完节点以为存了，查 mtime 才发现还是上一轮的 17:14。

### 改名后 PIE 验证

```
Move  (-200.0, 0.0, 100.0) -> (-668.9, 0.0, 98.1)   delta X = -468.9（朝 -X 因 yaw=180）
Look  [pitch 0.0, yaw 180.0] -> [pitch 300.0, yaw 240.0]
Jump  z 98.1 -> 峰值 221.7 -> 98.2
```

三项全部恢复，与改名前一致。

## GA 命名去角色前缀 + Look 的 Controller 来源修正

### 1. 能力名不该绑定角色

`GA_Nero_Look` / `GA_Nero_Jump` / `GA_Nero_Move_Mover` 三个能力的逻辑与 Nero 这个角色
**毫无关系**——它们只依赖 `FInputActionValue`、`UCharacterMoverComponent`、`APlayerController`，
换任何角色都能用。带 `Nero` 前缀会误导成"换角色就要复制一份"。

统一改为：

| 旧 | 新 |
|---|---|
| `GA_Nero_Move_Mover` | `GA_Move_Mover` |
| `GA_Nero_Look` | `GA_Look` |
| `GA_Nero_Jump` | `GA_Jump` |

命名规则：`GA_<功能>` + 可选方案后缀（`_Mover` / `_CMC` 用来区分移动轨，见
`movement-dual-track.md`）。角色差异应该落在 **PawnData / AbilitySet** 上，不在能力名上。

`EditorAssetLibrary.rename_asset` 改名后，`AS_Nero` 里的 `TSubclassOf` 硬引用**自动更新**，
不需要手工改（实测三条全部变成 `GA_Move_Mover_C` / `GA_Look_C` / `GA_Jump_C`）。
目录无 redirector 残留。

### 2. `GetPlayerController` 是全局查找，必须换成 GA 上下文

原图里 `GA_Look` 用的是 `Game|GetPlayerController`（即
`UGameplayStatics::GetPlayerController(WorldContext, PlayerIndex=0)`）——**按索引 0 找本地玩家**，
与当前能力属于谁没有任何关系。三个失效场景：

- 本地多玩家（分屏）：永远拿到 0 号玩家
- 非本地控制的 Pawn / AI：拿到的是别人的 Controller
- 专用服务器：返回 null

正解是 `FGameplayAbilityActorInfo::PlayerController`（`GameplayAbilityTypes.h:140`），
它是"与该能力所属 Actor 关联的 Controller"：

```
Ability|GetActorInfo  →  Utilities|Struct|BreakGameplayAbilityActorInfo
                            └ PlayerController（第 2 个输出引脚）
                                 ├→ AddYawInput.self
                                 └→ AddPitchInput.self
```

`FGameplayAbilityActorInfo` 是 `USTRUCT(BlueprintType)`（`GameplayAbilityTypes.h:123`），
蓝图可以直接 Break，不需要改 C++。

注意引擎原注释：*"PlayerController associated with the owning actor. This will often be null!"*
—— 对非玩家控制的 Actor 为 null 是正常的，调用方要么提前判空，要么接受这次输入被丢弃。

### 验证

```
move  (-200.0, 0.0, 100.0) -> (-617.7, 0.0, 98.1)   delta X = -417.7（朝 -X 因 yaw=180）
look  [pitch 0.0, yaw 180.0] -> [pitch 315.0, yaw 225.0]
jump  z 98.1 -> 221.4 -> 98.2
```

ASC 上的授予清单实测为 `GA_Move_Mover_C` / `GA_Look_C` / `GA_Jump_C`，三条 `dynamicAbilityTriggers`
或 `dynamicSpecSourceTags` 均正确注册。

## 重要局限：`ApplyInput` 验证不了 IMC 的 modifier

这一轮踩到一个会影响**所有后续输入验证**的坑：

`InputToolset.InputToolset.ApplyInput` 走的是
`IEnhancedInputSubsystemInterface::InjectInputForAction` →
`UEnhancedPlayerInput::InjectInputForAction`（`EnhancedPlayerInput.cpp:521-529`），
它把 `RawValue` 塞进 `InputsInjectedThisTick`，**按 action 直接投递**，
不经过 IMC 的 key → mapping 匹配，因此**挂在 key 上的 modifiers 完全不参与**。

它接受的 `Modifiers` 参数是调用方额外传的，不是 IMC 里那些。

### 硬证据

给 `MouseY` 加上 `[Swizzle(YXZ), Negate(Y)]` 之后，用 `ApplyInput(IA_Look, y=1)` 测：

```
r0 = [pitch 0.0,  yaw 180.0]
r1 = [pitch 300.0, yaw 180.0]      ← pitch 动、yaw 没动
```

如果 modifier 生效：`(0,1)` 经 `Swizzle(YXZ)` 会变成 `(1,0)`，结果应当是 **yaw 动、pitch 不动**
（`(0,-1)` 才是 pitch 反向）。

实测是「pitch 动、yaw 不动」，正好等于**原样直传 (0,1)** —— 证明 modifier 被完全跳过。

### 含义

| 内容 | 能否自动化验证 |
|---|---|
| GA 链路（GameplayEvent → 蓝图钩子 → 引擎调用） | ✅ 可以，`ApplyInput` 按 IMC 的**输出语义**传值即可 |
| AbilitySet 授予与 trigger 注册 | ✅ 可以，读 `ActivatableAbilities` |
| **IMC 的 modifiers（Swizzle / Negate / trigger）** | ❌ **不行，必须人工实操鼠标键盘** |

之前几轮 Move 的验证（`ApplyInput(IA_Move, y=1)` 走 469 单位）验的是「GA 按 (0,1) 处理是否正确」，
**不是**「按 W 键 IMC 是否输出 (0,1)」。两者不能互相替代。

### 人工验证结果

2026-12-06 17:48 用户实测确认：**鼠标下移抬头**，反转生效，配置正确。

若日后失灵，排查顺序：`MouseY` 的 modifier 顺序（Negate 必须在 Swizzle 之后）
→ `MouseX`/`MouseY` 两条 mapping 是否都还挂在 `IA_Look` 上 → `GA_Look` 是否仍是
`AddPitchInput(Value.Y)` 而非 `-Value.Y`（双重取反会抵消）。
