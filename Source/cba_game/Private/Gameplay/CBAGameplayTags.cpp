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

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_WithValue_CameraRotate, "InputTag.WithValue.CameraRotate",
		"俯视相机旋转轴（带值）。GA 写 GameplayCameras 的相机 Yaw 变量。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_WithValue_CameraZoom, "InputTag.WithValue.CameraZoom",
		"俯视相机缩放轴（带值）。GA 写 GameplayCameras 的相机距离变量。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_MoveTo, "InputTag.MoveTo",
		"右键点地移动（离散按钮）。CommandPawn 的 GA_MoveTo 承接，写 MoverInputComponent 目标点。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Jump, "InputTag.Jump",
		"跳跃输入（离散按钮）。走 AbilityInputTagPressed/Released 路径，支持 OnInputTriggered 与 WhileInputActive。");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Gameplay_AbilityInputBlocked, "Gameplay.AbilityInputBlocked",
		"拥有该标签时清空能力输入缓存。");
}
