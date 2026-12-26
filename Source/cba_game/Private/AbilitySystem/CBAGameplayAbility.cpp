// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAGameplayAbility.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"
#include "ClassGenerator/ASClass.h"

UCBAGameplayAbility::UCBAGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// UGameplayAbility 构造函数用 ImplementedInBlueprint 判定 K2_* 事件是否被子类实现，
	// 但它只认 UBlueprintGeneratedClass；AngelScript 生成的是 UASClass，判定恒为 false，
	// 脚本子类用 BlueprintOverride 实现的 ActivateAbility 永远不会被 K2_ActivateAbility 调到。
	// 这里按同样方式对 UASClass 补判一次（引擎 AngelscriptGAS 的 UAngelscriptGASAbility 同款做法）。
	// 只在脚本确实实现时置 true：蓝图子类的 true 是父构造函数按 UBlueprintGeneratedClass 判出来的，
	// 不能被这里的 false 覆盖。
	auto ImplementedInScript = [](const UFunction* Func) -> bool
	{
		return Func != nullptr && Func->GetOuter() != nullptr
			&& Func->GetOuter()->IsA(UASClass::StaticClass());
	};

	if (!bHasBlueprintShouldAbilityRespondToEvent)
	{
		static const FName FuncName(TEXT("K2_ShouldAbilityRespondToEvent"));
		bHasBlueprintShouldAbilityRespondToEvent = ImplementedInScript(GetClass()->FindFunctionByName(FuncName));
	}

	if (!bHasBlueprintCanUse)
	{
		static const FName FuncName(TEXT("K2_CanActivateAbility"));
		bHasBlueprintCanUse = ImplementedInScript(GetClass()->FindFunctionByName(FuncName));
	}

	if (!bHasBlueprintActivate)
	{
		static const FName FuncName(TEXT("K2_ActivateAbility"));
		if (UFunction* ActivateFunction = GetClass()->FindFunctionByName(FuncName))
		{
			// 与引擎 UGameplayAbility 构造函数的 crash 防御条件一致
			if (HasAnyFlags(RF_ClassDefaultObject) || ActivateFunction->IsValidLowLevelFast())
			{
				bHasBlueprintActivate = ImplementedInScript(ActivateFunction);
			}
		}
	}

	if (!bHasBlueprintActivateFromEvent)
	{
		static const FName FuncName(TEXT("K2_ActivateAbilityFromEvent"));
		bHasBlueprintActivateFromEvent = ImplementedInScript(GetClass()->FindFunctionByName(FuncName));
	}
}

void UCBAGameplayAbility::NotifyActivationFailed(const FGameplayTagContainer& FailureReason) const
{
	NativeOnAbilityFailedToActivate(FailureReason);
}

bool UCBAGameplayAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	if (const UCBAAbilitySystemComponent* CBAAbilitySystemComponent =
			Cast<UCBAAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()))
	{
		if (CBAAbilitySystemComponent->IsActivationGroupBlocked(ActivationGroup))
		{
			// 同 Lyra：独占能力被阻塞时不额外报失败 tag，直接不激活
			return false;
		}
	}

	return true;
}

void UCBAGameplayAbility::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (UCBAAbilitySystemComponent* CBAAbilitySystemComponent =
			Cast<UCBAAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()))
	{
		CBAAbilitySystemComponent->AddAbilityToActivationGroup(ActivationGroup, this);
	}

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UCBAGameplayAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UCBAAbilitySystemComponent* CBAAbilitySystemComponent =
			Cast<UCBAAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()))
	{
		CBAAbilitySystemComponent->RemoveAbilityFromActivationGroup(ActivationGroup, this);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
