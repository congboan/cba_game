// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAGameplayAbility_EventRoutedInput.h"

UCBAGameplayAbility_EventRoutedInput::UCBAGameplayAbility_EventRoutedInput()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 本地执行：不预测、不复制，避免与 Mover 的回滚网络相互干扰
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 带值输入每帧激活一次，若占用独占组会不断取消别的能力
	ActivationGroup = ECBAAbilityActivationGroup::Independent;

	// 刻意**不在 CDO 上配 AbilityTriggers**：
	// 触发路由属于数据，由 AbilitySet 在**授予时**写进 Spec.DynamicAbilityTriggers
	// （CBAAbilitySet.cpp 的 GiveGameplayAbilities，TriggerSource = GameplayEvent）。
	// 这里再配一遍会让同一个 TriggerTag 注册两次，语义冲突且难以排查。
}

void UCBAGameplayAbility_EventRoutedInput::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// 走一次父链：UCBAGameplayAbility 在这里把本能力登记进激活组
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (TriggerEventData != nullptr)
	{
		if (const FInputActionValue* InputValue = TriggerEventData->InstancedEventData.GetPtr<FInputActionValue>())
		{
			// 业务在蓝图：本类不知道轴值代表什么，也不知道它最终写进哪个组件
			ApplyRoutedInput(*InputValue);
		}
	}

	// 一帧一次：转发完立即结束，不占用能力槽
	EndAbility(Handle, ActorInfo, ActivationInfo, /*bReplicateEndAbility*/ false, /*bWasCancelled*/ false);
}
