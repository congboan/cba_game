# Source/cba_game

项目自有 Runtime 模块。Lyra 架构的项目侧实现：Pawn 体系、Mover 移动、GameMode、UI 策略。

路径：`Source/cba_game`
Target：`cba_game` / `cba_gameEditor`

## 子目录

| 目录 | 内容 |
|---|---|
| `Public/Private/Pawn/` | `CBAPawnBase`、`CBAPawnWithAbilities`、`CBAPawnMover`、`CBACharacterCMC`、`CBAPawnComponent_Hero`、`CBACommandPawn`（不可见指挥壳：ASC 走基类 PlayerState 路径 + `UGameplayCameraComponent` + `UCBAPawnComponent_Hero` + `UCBASelectionComponent`，**无移动组件**；`bReplicateMovement=false` 在蓝图 CDO 关）、`CBASelectionComponent`（选中名单，纯客户端本地状态） |
| `Public/Private/Movement/` | `CBACharacterMovementComponent`（CMC 路径）、`CBAMoverInputComponent`（Mover 路径：`SetMoveTarget` 点地目标 + 仅 Yaw 的轴意图转世界）—— 双轨移动 |
| `Public/Private/AbilitySystem/` | `CBAAbilitySystemComponent`、`CBAGameplayAbility`（通用 GA 基类：`OnGiveAbility` 补 `OnSpawn` 自动激活、激活组、`IsLocalControlledInstance`）、`CBAGameplayAbility_Command`（命令 GA 基类：`IssueCommand` / `BeginWaitCommandTargetData` / `OnCommandTargetDataReady`，仅 GA_ContextCommand_AS 继承）、`CBAAbilitySet`、`CBAGameplayAbility_EventRoutedInput`、`CBAGameplayAbility_FromInventory` / `_FromEquipment`（读 Spec.SourceObject）、`CBAInventoryFragment_GrantAbilities`（物品授予技能片段，自 InventoryFramework 迁入） |
| `Public/Private/GameModes/` | `CBAGameMode`、`CBAGameState` |
| `Public/Private/Animation/` | `CBAAnimInstance_MotionMatching` —— 运动匹配动画实例 |
| `Public/Private/Gameplay/` | `CBAGameplayTags`、`CBACommandTypes`（`FCBACommandTargetData` + NetSerialize）、`CBACommandStatics`（命令载荷/光标拾取/逐单位分发 StateTree 事件） |
| `Public/Private/Player/` | `CBAPlayerController`、`CBAPlayerState` |
| `Public/Private/Input/` | 输入相关（InputConfig 等） |
| 根级 Public | `CBACommonGameInstance`、`CBAGameUIManagerSubsystem`、`CBAGameUIPolicy`、`CBAPrimaryGameLayout`、`CBALocalSettings` —— UI 策略与本地设置 |

## 子主题（按被问到的顺序补）

- [ ] Pawn 体系与 Hero 组件装配（`CBAPawnWithAbilities` 与 AAF 的装配契约）
- [ ] 双轨移动：CMC 路径 vs Mover 路径的切换与边界
- [ ] UI 策略（`CBAGameUIPolicy` / `CBAPrimaryGameLayout` / `CBAGameUIManagerSubsystem`）
- [ ] 本地设置（`CBALocalSettings` 与 SettingsFramework 的关系）
- [ ] 运动匹配（`CBAAnimInstance_MotionMatching` 与 PoseSearch）

## 相关

- 技能机制在 [AssemblyAbilityFramework](../../Plugins/AssemblyAbilityFramework/Docs/AGENTS.md)
- 设置系统在 [SettingsFramework](../../Plugins/SettingsFramework/Docs/AGENTS.md)
