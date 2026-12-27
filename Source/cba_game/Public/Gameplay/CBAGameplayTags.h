// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

/**
 * 项目 gameplay tag 声明。
 *
 * 全部用 Native 声明（模块加载期注册），不依赖 DefaultGameplayTags.ini ——
 * 项目当前没有那个文件，而 Experience 的 InputConfig / AbilitySet 都靠
 * FGameplayTag 的属性面板过滤（meta=(Categories="InputTag")），
 * 因此 InputTag 根必须真实存在，否则下拉框是空的。
 */
namespace CBAGameplayTags
{
	/** 输入动作根标签。AbilitySet 的 InputTag 列只能落在这棵树下面 */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag);

	/**
	 * **带值输入**的根标签 —— 输入路由的唯一分流依据。
	 *
	 * 挂在它下面（`MatchesTag` 命中）的 InputTag 由 HeroComponent 以
	 * GameplayEvent + `FInputActionValue` 派发，GA 用 `AbilityTriggers` 接住；
	 * 其余 InputTag 走 Lyra 原生队列（`AbilityInputTagPressed/Released` +
	 * `DynamicSpecSourceTags`），支持 `OnInputTriggered` / `WhileInputActive`。
	 *
	 * 用 tag 而不是 IA 的 ValueType 分流：ValueType 描述「IA 输出什么形态的数据」，
	 * 而路由描述「能力怎么被触发、需不需要数据」，两者正交。
	 */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_WithValue);

	/** 移动轴（带值：每帧转发 FInputActionValue） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_WithValue_Move);

	/** 视角轴（带值） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_WithValue_Look);

	/** 俯视相机缩放轴（带值：1D 轴 → 相机距离变量） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_WithValue_CameraZoom);

	/** 左键点选单位（离散按钮，走 ASC 输入队列；CommandPawn 的 GA_Select_AS 承接） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Select);

	/**
	 * 右键上下文命令（离散按钮，走 ASC 输入队列；CommandPawn 的 GA_ContextCommand_AS 承接）：
	 * 只采集光标上下文（悬停 Actor + 落点）并驱动 Command.Context，不解析目标语义。
	 */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_ContextAction);

	/** 跳跃按钮（离散，走 Lyra 原生 InputTag 队列） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Jump);

	/** 存在时清空输入缓存，阻断能力输入 */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Gameplay_AbilityInputBlocked);

	/** 命令域根标签（非 InputTag：不参与输入路由） */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Command);

	/**
	 * 上下文命令事件（GameplayEvent）：EventTag = Command.Context，TargetData 承载 FCBACommandTargetData（落点 + 悬停目标 Actor）。
	 *
	 * 链路：CommandPawn 的右键 GA 本地发出 → 选中 GA 的 ActivateAbilityFromEvent 收到并 RPC 到服务器 →
	 * 服务器逐单位 HandleGameplayEvent → 单位接收 GA 转发为 StateTree 事件（payload 同载荷）。
	 * 行为语义（移动 / 攻击 / 采集 / 忽略）由单位自己的 StateTree 决定，命令层不解析目标类型。
	 */
	CBA_GAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Command_Context);
}
