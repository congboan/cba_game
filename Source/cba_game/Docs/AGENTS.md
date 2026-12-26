# Source/cba_game

项目自有 Runtime 模块。Lyra 架构的项目侧实现：Pawn 体系、Mover 移动、GameMode、UI 策略。

路径：`Source/cba_game`
Target：`cba_game` / `cba_gameEditor`

## 子目录

| 目录 | 内容 |
|---|---|
| `Public/Private/Pawn/` | `CBAPawnBase`、`CBAPawnWithAbilities`、`CBAPawnMover`、`CBACharacterCMC`、`CBAPawnComponent_Hero` —— Pawn 基类与 Hero 组件 |
| `Public/Private/Movement/` | `CBACharacterMovementComponent`（CMC 路径）、`CBAMoverInputComponent`（Mover 路径）—— 双轨移动 |
| `Public/Private/AbilitySystem/` | `CBAAbilitySystemComponent`、`CBAGameplayAbility`、`CBAAbilitySet`、`CBAGameplayAbility_EventRoutedInput`、`CBAGameplayAbility_FromInventory` / `_FromEquipment`（读 Spec.SourceObject）、`CBAInventoryFragment_GrantAbilities`（物品授予技能片段，自 InventoryFramework 迁入） |
| `Public/Private/GameModes/` | `CBAGameMode`、`CBAGameState` |
| `Public/Private/Animation/` | `CBAAnimInstance_MotionMatching` —— 运动匹配动画实例 |
| `Public/Private/Gameplay/` | `CBAGameplayTags` —— 原生 GameplayTag 声明 |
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
