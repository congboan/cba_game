// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAGameplayAbility_Command.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Gameplay/CBACommandStatics.h"
#include "Gameplay/CBAGameplayTags.h"

bool UCBAGameplayAbility_Command::IssueCommand(FVector Location, AActor* TargetActor, const TArray<AActor*>& Units)
{
	if (CurrentActorInfo == nullptr)
	{
		return false;
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC == nullptr)
	{
		return false;
	}

	const FGameplayAbilityTargetDataHandle TargetData = UCBACommandStatics::MakeCommandTargetData(Location, TargetActor, Units);

	if (CurrentActorInfo->IsNetAuthority())
	{
		// 房主 / 单机：权威端即时执行
		UCBACommandStatics::DispatchCommandTargetData(TargetData, CBAGameplayTags::Command_Context, GetAvatarActorFromActorInfo());
		return true;
	}

	if (CurrentActorInfo->IsLocallyControlled())
	{
		// 远程客户端：走 GAS 的 TargetData RPC（同 LyraGameplayAbility_RangedWeapon.cpp:489-493）
		ASC->CallServerSetReplicatedTargetData(
			CurrentSpecHandle,
			CurrentActivationInfo.GetActivationPredictionKey(),
			TargetData,
			FGameplayTag(),
			ASC->ScopedPredictionKey);
		return true;
	}

	return false;
}

bool UCBAGameplayAbility_Command::BeginWaitCommandTargetData()
{
	if (CurrentActorInfo == nullptr || !CurrentActorInfo->IsNetAuthority() || CurrentActorInfo->IsLocallyControlled())
	{
		return false;
	}

	UAbilitySystemComponent* ASC = CurrentActorInfo->AbilitySystemComponent.Get();
	if (ASC == nullptr)
	{
		return false;
	}

	CommandTargetDataDelegateHandle = ASC
		->AbilityTargetDataSetDelegate(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey())
		.AddUObject(this, &ThisClass::OnCommandTargetDataReady);
	bWaitingCommandTargetData = true;
	return true;
}

void UCBAGameplayAbility_Command::OnCommandTargetDataReady(const FGameplayAbilityTargetDataHandle& InTargetData, FGameplayTag ApplicationTag)
{
	if (!bWaitingCommandTargetData)
	{
		return;
	}
	bWaitingCommandTargetData = false;

	const int32 Dispatched = UCBACommandStatics::DispatchCommandTargetData(
		InTargetData, CBAGameplayTags::Command_Context, GetAvatarActorFromActorInfo());
	UE_LOG(LogTemp, Verbose, TEXT("%s::OnCommandTargetDataReady: 分发 %d 个单位"), *GetName(), Dispatched);

	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, /*bReplicateEndAbility*/ true, /*bWasCancelled*/ false);
}

void UCBAGameplayAbility_Command::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	// 服务器等待客户端 TargetData 期间被结束（取消等）：解绑回调
	if (bWaitingCommandTargetData)
	{
		bWaitingCommandTargetData = false;
		if (CurrentActorInfo != nullptr)
		{
			if (UAbilitySystemComponent* ASC = CurrentActorInfo->AbilitySystemComponent.Get())
			{
				ASC->AbilityTargetDataSetDelegate(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey())
					.Remove(CommandTargetDataDelegateHandle);
			}
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
