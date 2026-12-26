# GF_ActionGameTest

动作游戏测试内容：第三人称 Pawn、Camera、PawnMover 蓝图与关卡。

路径：`Plugins/GameFeatures/GF_ActionGameTest`
模块：`GF_ActionGameTestRuntime`

## 模块

| 模块 | Public 子目录 | Private 子目录 |
|---|---|---|
| `GF_ActionGameTestRuntime` | — | — |

## Content

顶层目录：`Experiences`, `Gameplay`

## Script（GF 专属 AS）

`Plugins/GameFeatures/GF_ActionGameTest/Script/ActionGame/`（模块名前缀 `ActionGame`；文件名/类名均带 `_AS` 后缀，被 `AS_Nero` 授予）：

| 文件 | 类 |
|---|---|
| `GA_Move_Mover_AS.as` | `UGA_Move_Mover_AS`（移动轴 → `UCBAMoverInputComponent.SetMoveIntent`） |
| `GA_Look_AS.as` | `UGA_Look_AS`（视角轴 → `PlayerController.AddYaw/PitchInput`） |
| `GA_Jump_AS.as` | `UGA_Jump_AS`（`UCharacterMoverComponent.Jump`） |

## 子主题（按被问到的顺序补）

- [ ] （待补：本插件无 C++ 模块）
