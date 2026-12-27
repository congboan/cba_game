// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AbilitySystem/CBAGameplayAbility.h"
#include "CBAGameplayAbility_Command.generated.h"

struct FGameplayAbilityTargetDataHandle;

/**
 * 命令 GA 基类（CommandPawn 侧的能力，如 GA_Select_AS）。
 *
 * 只放命令专用逻辑：上下文命令（Command.Context）的 TargetData 上行 / 等待 / 权威端分发。
 * 通用 GA 能力（激活组、OnSpawn 自动激活、IsLocalControlledInstance）仍在 UCBAGameplayAbility。
 *
 * 三条执行路径（照 LyraGameplayAbility_RangedWeapon 的 LocalPredicted 写法）：
 *   - 房主 / 单机（权威 + 本地可控）：IssueCommand 直接 DispatchCommandTargetData；
 *   - 远程客户端（本地可控 + 非权威）：IssueCommand 调 CallServerSetReplicatedTargetData；
 *   - 服务器（权威、非本地可控，代表远程客户端）：BeginWaitCommandTargetData 绑
 *     AbilityTargetDataSetDelegate，等客户端 TargetData → OnCommandTargetDataReady 校验 + 分发 + EndAbility。
 */
UCLASS(Abstract)
class CBA_GAME_API UCBAGameplayAbility_Command : public UCBAGameplayAbility
{
	GENERATED_BODY()

public:
	/**
	 * 下发上下文命令（GA_ContextCommand_AS 的右键输入分支调用）：
	 *   - 权威端（房主 / 单机）：构造 FCBACommandTargetData 并即时分发 StateTree 事件；
	 *   - 远程客户端：构造 FCBACommandTargetData 后走 GAS TargetData RPC
	 *     （CallServerSetReplicatedTargetData，同 LyraGameplayAbility_RangedWeapon::OnTargetDataReadyCallback），
	 *     服务器端实例在 BeginWaitCommandTargetData 绑的回调里执行。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Ability")
	bool IssueCommand(FVector Location, AActor* TargetActor, const TArray<AActor*>& Units);

	/**
	 * 服务器：开始等待客户端上行的 Command TargetData（绑 ASC 的 AbilityTargetDataSetDelegate）。
	 * 只有「权威端且不是本机本地控制端」（专用 / 监听服务器上代表远程客户端的实例）返回 true 并保持激活；
	 * 客户端与房主返回 false（调用方自己 IssueCommand）。
	 * 收到数据后 OnCommandTargetDataReady 校验 + 分发 StateTree 事件 + EndAbility。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Ability")
	bool BeginWaitCommandTargetData();

protected:
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 服务器：收到客户端 TargetData（GAS RPC）→ 分发 StateTree 事件 → EndAbility */
	void OnCommandTargetDataReady(const FGameplayAbilityTargetDataHandle& InTargetData, FGameplayTag ApplicationTag);

	/** BeginWaitCommandTargetData 绑到 AbilityTargetDataSetDelegate 的句柄 */
	FDelegateHandle CommandTargetDataDelegateHandle;

	/** 正等待客户端 TargetData（EndAbility 时据此解绑） */
	bool bWaitingCommandTargetData = false;
};
