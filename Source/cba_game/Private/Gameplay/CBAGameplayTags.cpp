// Copyright Epic Games, Inc. All Rights Reserved.

#include "Gameplay/CBAGameplayTags.h"

namespace CBAGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag, "InputTag",
		"输入动作根标签。AbilitySet 的 InputTag 列必须落在此树下，否则编辑器的 Categories 过滤选不到。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_WithValue, "InputTag.WithValue",
		"带值输入的根标签：其子 tag 走 GameplayEvent（payload 为 FInputActionValue）。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_WithValue_Move, "InputTag.WithValue.Move",
		"移动轴输入（带值）。HeroComponent 每帧以 GameplayEvent 派发 FInputActionValue。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_WithValue_Look, "InputTag.WithValue.Look",
		"视角轴输入（带值）。HeroComponent 每帧以 GameplayEvent 派发 FInputActionValue。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Jump, "InputTag.Jump",
		"跳跃输入（离散按钮）。走 AbilityInputTagPressed/Released 路径，支持 OnInputTriggered 与 WhileInputActive。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Gameplay_AbilityInputBlocked, "Gameplay.AbilityInputBlocked",
		"拥有该标签时清空能力输入缓存。");
}
