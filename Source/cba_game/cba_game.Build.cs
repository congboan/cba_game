// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class cba_game : ModuleRules
{
	public cba_game(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"CommonGame", "CommonUI", "UMG",
			// Pawn 基类的 Experience 契约
			"ExperienceFrameworkRuntime", "ModularGameplay", "ModularGameplayActors",
			// 移动方案：Mover（PoseSearch 由 Mover.uplugin 传递依赖带起）
			"Mover", "PoseSearch",
			// CommandPawn 的相机组件（UGameplayCameraComponent）与 GA 读写的相机变量
			"GameplayCameras",
			// 公开头文件暴露了 IGameplayTagAssetInterface / IGameplayCueInterface / ASC，
			// 三个模块必须是 public 依赖，否则语义符号不参与链接（LNK2019/2001）
			"GameplayAbilities", "GameplayTags", "GameplayTasks",
			// GA 基类继承 AAF 的 UGA_AssemblyBase
			"AssemblyAbilityFrameworkRuntime",
			// 物品授予片段继承插件的 FInventoryFragment_Base（公开头暴露其完整定义）
			"InventoryFrameworkRuntime"
		});

		// 只有 CBAGameplayAbility.cpp 用 UASClass 补判脚本类的 K2_* 事件实现标记；
		// CBACommandStatics.cpp 用 UStateTreeComponent / FStateTreeEvent 把命令事件转发进单位 StateTree
		PrivateDependencyModuleNames.AddRange(new string[] { "AngelscriptCode", "GameplayStateTreeModule", "StateTreeModule" });
	}
}
