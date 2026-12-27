// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Gameplay/CBACommandTypes.h"
#include "CBACommandStatics.generated.h"

class APlayerController;

/**
 * 上下文命令（Command.Context）的收发工具。
 *
 * 命令链路（不另设命令对象 / 队列 / 派发器）：
 *   CommandPawn 右键 GA（GA_ContextCommand_AS，LocalPredicted）的 ActivateAbility：
 *       · 远程客户端：读本机 UCBASelectionComponent + 光标落点 → IssueCommand（GAS TargetData RPC 上行）
 *       · 房主 / 单机：同上 → IssueCommand（权威端即时分发）
 *       · 服务器（代表远程客户端）：等 TargetData RPC → 回调里 DispatchCommandTargetData
 *   → DispatchCommandTargetData：逐单位校验（可命令）+ UStateTreeComponent->SendStateTreeEvent(Command.Context, FCBACommandTargetData)
 *   → 单位 StateTree 按目标类型 + 自身能力进入移动 / 攻击 / 采集 / 忽略。
 *
 * 语义解析全部在单位侧；本类只做「载荷打包 / 光标拾取 / 事件投递 / 逐单位发送 StateTree 事件」这些纯搬运。
 * 全部用静态函数（无状态、无命令对象）。
 *
 * 脚本调用名：AngelScript 绑定会剥掉 BlueprintFunctionLibrary 的 U 前缀与 Statics 后缀
 * （AngelscriptSettings.h:126-139），所以 AS 里写 `CBACommand::PickCursorTarget(...)`，
 * 不是 `UCBACommandStatics::`。
 */
UCLASS()
class CBA_GAME_API UCBACommandStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 可命令单位判定：存活、有 ASC、且不是玩家控制的 Pawn（CommandPawn 是指挥壳，不算单位）。
	 * 单位侧归属 / 标签白名单等规则等有单位系统后再收紧（现在先按「有 ASC 的非玩家对象」）。
	 */
	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	static bool IsCommandableUnit(AActor* Actor);

	/**
	 * 光标世界拾取：从鼠标射线 LineTrace（Visibility，忽略 GroundReference）得目标 Actor + 落点；
	 * 未命中时退化为与 GroundReference 高度水平面求交（白盒期平地假设）。
	 * 落点夹在 GroundReference 水平 40 m 内；失败返回 false（OutLocation / OutTargetActor 清零）。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Command")
	static bool PickCursorTarget(APlayerController* PlayerController, AActor* GroundReference, FVector& OutLocation, AActor*& OutTargetActor);

	/**
	 * 屏幕矩形框选：遍历世界中可命令单位（IsCommandableUnit），把单位位置投影到视口像素
	 * （ProjectWorldLocationToScreen），落在 [ScreenMin, ScreenMax] 矩形内的选中。返回命中单位（未排序）。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Command")
	static TArray<AActor*> PickUnitsInScreenRect(APlayerController* PlayerController, FVector2D ScreenMin, FVector2D ScreenMax);

	/** C++ 侧：构造命令 TargetData（Location + TargetActor + Units；UFUNCTION 不可用时由 C++ 内部调用） */
	static FGameplayAbilityTargetDataHandle MakeCommandTargetData(
		const FVector& Location, AActor* TargetActor, const TArray<AActor*>& Units = TArray<AActor*>());

	/**
	 * 权威端执行命令：从 TargetData 取 FCBACommandTargetData（落点 + 目标 + 单位列表），
	 * 逐单位校验（IsCommandableUnit、去重、跳过 Instigator）→ 找 UStateTreeComponent → SendStateTreeEvent。
	 * 返回实际分发事件的数量。
	 */
	static int32 DispatchCommandTargetData(const FGameplayAbilityTargetDataHandle& TargetData, FGameplayTag EventTag, AActor* Instigator);
};
