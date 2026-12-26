// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAAbilitySystemComponent.h"

#include "AbilitySystem/CBAGameplayAbility.h"
#include "AbilitySystem/ExperienceAbilityTagRelationshipMapping.h"
#include "AbilitySystem/UGA_AssemblyEventRouter.h"
#include "Gameplay/CBAGameplayTags.h"
#include "GameplayAbilitySpec.h"

UCBAAbilitySystemComponent::UCBAAbilitySystemComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	InputPressedSpecHandles.Reset();
	InputReleasedSpecHandles.Reset();
	InputHeldSpecHandles.Reset();

	FMemory::Memzero(ActivationGroupCounts, sizeof(ActivationGroupCounts));
}

void UCBAAbilitySystemComponent::InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor)
{
	Super::InitAbilityActorInfo(InOwnerActor, InAvatarActor);

	if (IsOwnerActorAuthoritative())
	{
		UGA_AssemblyEventRouter::EnsureOnASC(this);
	}
}

void UCBAAbilitySystemComponent::CancelAbilitiesByFunc(TShouldCancelAbilityFunc ShouldCancelFunc, bool bReplicateCancelAbility)
{
	ABILITYLIST_SCOPE_LOCK();

	for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
	{
		if (!AbilitySpec.IsActive())
		{
			continue;
		}

		for (UGameplayAbility* AbilityInstance : AbilitySpec.GetAbilityInstances())
		{
			UCBAGameplayAbility* CBAAbility = Cast<UCBAGameplayAbility>(AbilityInstance);
			if (CBAAbility == nullptr || !ShouldCancelFunc(CBAAbility, AbilitySpec.Handle))
			{
				continue;
			}

			// UGA_AssemblyBase 把 CancelAbility 收成了 protected，只能经 UGameplayAbility 基类指针调用
			AbilityInstance->CancelAbility(
				AbilitySpec.Handle,
				AbilityActorInfo.Get(),
				AbilityInstance->GetCurrentActivationInfo(),
				bReplicateCancelAbility);
		}
	}
}

void UCBAAbilitySystemComponent::CancelInputActivatedAbilities(bool bReplicateCancelAbility)
{
	auto ShouldCancelFunc = [](const UCBAGameplayAbility* CBAAbility, FGameplayAbilitySpecHandle Handle)
	{
		const EAssemblyAbilityActivationPolicy ActivationPolicy = CBAAbility->ActivationPolicy;
		return ActivationPolicy == EAssemblyAbilityActivationPolicy::OnInputTriggered
			|| ActivationPolicy == EAssemblyAbilityActivationPolicy::WhileInputActive;
	};

	CancelAbilitiesByFunc(ShouldCancelFunc, bReplicateCancelAbility);
}

void UCBAAbilitySystemComponent::AbilitySpecInputPressed(FGameplayAbilitySpec& Spec)
{
	Super::AbilitySpecInputPressed(Spec);

	// 引擎的 Super 只调 UGameplayAbility::InputPressed（默认空实现），不发输入事件。
	// AbilityTask 绑定的是 AbilityReplicatedEventDelegate(EventType, SpecHandle,
	// ActivationPredictionKey)，必须在这里补 InvokeReplicatedEvent 才能收到（与 Lyra 一致）。
	//
	// InvokeReplicatedEvent 本身**只做本地缓存标记 + 本地广播，不发 RPC**
	// （AbilitySystemComponent_Abilities.cpp:3948-3964）。网络通知由 Task 在
	// IsPredictingClient() 为真时自行调 ServerSetReplicatedEvent
	// （AbilityTask_WaitInputPress.cpp:30-38）；而 IsPredictingClient 只认
	// LocalPredicted / ServerInitiated（GameplayAbility.cpp:1951-1955），
	// 所以 LocalOnly 能力零网络成本。
	//
	// 与 Lyra 的差异：5.5 起 FGameplayAbilitySpec::ActivationInfo 已废弃
	// （只对同样废弃的 NonInstanced 有意义），预测键统一从实例上取。
	if (Spec.IsActive())
	{
		if (const UGameplayAbility* PrimaryInstance = Spec.GetPrimaryInstance())
		{
			const FPredictionKey OriginalPredictionKey = PrimaryInstance->GetCurrentActivationInfo().GetActivationPredictionKey();
			InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputPressed, Spec.Handle, OriginalPredictionKey);
		}
	}
}

void UCBAAbilitySystemComponent::AbilitySpecInputReleased(FGameplayAbilitySpec& Spec)
{
	Super::AbilitySpecInputReleased(Spec);

	if (Spec.IsActive())
	{
		if (const UGameplayAbility* PrimaryInstance = Spec.GetPrimaryInstance())
		{
			const FPredictionKey OriginalPredictionKey = PrimaryInstance->GetCurrentActivationInfo().GetActivationPredictionKey();
			InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputReleased, Spec.Handle, OriginalPredictionKey);
		}
	}
}

void UCBAAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
	{
		if (!AbilitySpec.Ability || !AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			continue;
		}

		// 本帧按下队列：每帧 Reset，直接追加
		InputPressedSpecHandles.Add(AbilitySpec.Handle);

		// 按住队列：同一句柄只保留一条
		InputHeldSpecHandles.AddUnique(AbilitySpec.Handle);
	}
}

void UCBAAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
	{
		if (!AbilitySpec.Ability || !AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			continue;
		}

		InputReleasedSpecHandles.AddUnique(AbilitySpec.Handle);
		InputHeldSpecHandles.Remove(AbilitySpec.Handle);
	}
}

void UCBAAbilitySystemComponent::ProcessAbilityInput(float DeltaTime, bool bGamePaused)
{
	if (HasMatchingGameplayTag(CBAGameplayTags::Gameplay_AbilityInputBlocked))
	{
		ClearAbilityInput();
		return;
	}

	static TArray<FGameplayAbilitySpecHandle> AbilitiesToActivate;
	AbilitiesToActivate.Reset();

	// 按住型：未激活则每帧尝试激活
	for (const FGameplayAbilitySpecHandle& Handle : InputHeldSpecHandles)
	{
		const FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(Handle);
		if (AbilitySpec == nullptr || AbilitySpec->Ability == nullptr || AbilitySpec->IsActive())
		{
			continue;
		}

		const UCBAGameplayAbility* CBACDO = Cast<UCBAGameplayAbility>(AbilitySpec->Ability);
		if (CBACDO && CBACDO->ActivationPolicy == EAssemblyAbilityActivationPolicy::WhileInputActive)
		{
			AbilitiesToActivate.AddUnique(Handle);
		}
	}

	// 本帧按下
	for (const FGameplayAbilitySpecHandle& Handle : InputPressedSpecHandles)
	{
		FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(Handle);
		if (AbilitySpec == nullptr || AbilitySpec->Ability == nullptr)
		{
			continue;
		}

		AbilitySpec->InputPressed = true;

		if (AbilitySpec->IsActive())
		{
			AbilitySpecInputPressed(*AbilitySpec);
		}
		else
		{
			const UCBAGameplayAbility* CBACDO = Cast<UCBAGameplayAbility>(AbilitySpec->Ability);
			if (CBACDO && CBACDO->ActivationPolicy == EAssemblyAbilityActivationPolicy::OnInputTriggered)
			{
				AbilitiesToActivate.AddUnique(Handle);
			}
		}
	}

	// 统一激活：InputTag 路径**不带 payload**（TriggerEventData 为 nullptr）。
	// 需要数值的能力请走 GameplayEvent 路径（HeroComponent 按 IA 的 ValueType 分流）。
	for (const FGameplayAbilitySpecHandle& Handle : AbilitiesToActivate)
	{
		InternalTryActivateAbility(Handle);
	}

	// 本帧释放
	for (const FGameplayAbilitySpecHandle& SpecHandle : InputReleasedSpecHandles)
	{
		FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(SpecHandle);
		if (AbilitySpec == nullptr || AbilitySpec->Ability == nullptr)
		{
			continue;
		}

		AbilitySpec->InputPressed = false;

		if (AbilitySpec->IsActive())
		{
			AbilitySpecInputReleased(*AbilitySpec);
		}
	}

	InputPressedSpecHandles.Reset();
	InputReleasedSpecHandles.Reset();
}

void UCBAAbilitySystemComponent::ClearAbilityInput()
{
	InputPressedSpecHandles.Reset();
	InputReleasedSpecHandles.Reset();
	InputHeldSpecHandles.Reset();
}

bool UCBAAbilitySystemComponent::IsActivationGroupBlocked(ECBAAbilityActivationGroup Group) const
{
	switch (Group)
	{
	case ECBAAbilityActivationGroup::Independent:
		return false;

	case ECBAAbilityActivationGroup::Exclusive_Replaceable:
	case ECBAAbilityActivationGroup::Exclusive_Blocking:
		// 独占型：只要有 Blocking 组在跑就进不去
		return ActivationGroupCounts[static_cast<uint8>(ECBAAbilityActivationGroup::Exclusive_Blocking)] > 0;

	default:
		checkf(false, TEXT("IsActivationGroupBlocked: invalid group [%d]"), static_cast<int32>(Group));
		return false;
	}
}

void UCBAAbilitySystemComponent::AddAbilityToActivationGroup(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* Ability)
{
	check(Ability);

	const uint8 GroupIndex = static_cast<uint8>(Group);
	check(ActivationGroupCounts[GroupIndex] < INT32_MAX);

	ActivationGroupCounts[GroupIndex]++;

	const bool bReplicateCancelAbility = false;

	switch (Group)
	{
	case ECBAAbilityActivationGroup::Independent:
		// 独立组不取消任何能力
		break;

	case ECBAAbilityActivationGroup::Exclusive_Replaceable:
	case ECBAAbilityActivationGroup::Exclusive_Blocking:
		// 新的独占能力替换掉旧的「可替换独占」
		CancelActivationGroupAbilities(ECBAAbilityActivationGroup::Exclusive_Replaceable, Ability, bReplicateCancelAbility);
		break;

	default:
		checkf(false, TEXT("AddAbilityToActivationGroup: invalid group [%d]"), static_cast<int32>(Group));
		break;
	}
}

void UCBAAbilitySystemComponent::RemoveAbilityFromActivationGroup(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* Ability)
{
	check(Ability);

	const uint8 GroupIndex = static_cast<uint8>(Group);
	if (ensure(ActivationGroupCounts[GroupIndex] > 0))
	{
		ActivationGroupCounts[GroupIndex]--;
	}
}

void UCBAAbilitySystemComponent::CancelActivationGroupAbilities(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* IgnoreAbility, bool bReplicateCancelAbility)
{
	auto ShouldCancelFunc = [Group, IgnoreAbility](const UCBAGameplayAbility* CBAAbility, FGameplayAbilitySpecHandle Handle)
	{
		return CBAAbility->GetActivationGroup() == Group && CBAAbility != IgnoreAbility;
	};

	CancelAbilitiesByFunc(ShouldCancelFunc, bReplicateCancelAbility);
}

void UCBAAbilitySystemComponent::SetTagRelationshipMapping(UExperienceAbilityTagRelationshipMapping* NewMapping)
{
	TagRelationshipMapping = NewMapping;
}

void UCBAAbilitySystemComponent::GetAdditionalActivationTagRequirements(const FGameplayTagContainer& AbilityTags, FGameplayTagContainer& OutActivationRequired, FGameplayTagContainer& OutActivationBlocked) const
{
	if (TagRelationshipMapping)
	{
		TagRelationshipMapping->GetRequiredAndBlockedActivationTags(AbilityTags, &OutActivationRequired, &OutActivationBlocked);
	}
}

void UCBAAbilitySystemComponent::ApplyAbilityBlockAndCancelTags(const FGameplayTagContainer& AbilityTags, UGameplayAbility* RequestingAbility, bool bEnableBlockTags, const FGameplayTagContainer& BlockTags, bool bExecuteCancelTags, const FGameplayTagContainer& CancelTags)
{
	FGameplayTagContainer ModifiedBlockTags = BlockTags;
	FGameplayTagContainer ModifiedCancelTags = CancelTags;

	if (TagRelationshipMapping)
	{
		TagRelationshipMapping->GetAbilityTagsToBlockAndCancel(AbilityTags, &ModifiedBlockTags, &ModifiedCancelTags);
	}

	Super::ApplyAbilityBlockAndCancelTags(AbilityTags, RequestingAbility, bEnableBlockTags, ModifiedBlockTags, bExecuteCancelTags, ModifiedCancelTags);
}

void UCBAAbilitySystemComponent::HandleChangeAbilityCanBeCanceled(const FGameplayTagContainer& AbilityTags, UGameplayAbility* RequestingAbility, bool bCanBeCanceled)
{
	Super::HandleChangeAbilityCanBeCanceled(AbilityTags, RequestingAbility, bCanBeCanceled);
}

void UCBAAbilitySystemComponent::NotifyAbilityFailed(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason)
{
	Super::NotifyAbilityFailed(Handle, Ability, FailureReason);

	if (Ability && Ability->IsLocallyControlled())
	{
		HandleAbilityFailed(Ability, FailureReason);
	}
	else if (Ability)
	{
		ClientNotifyAbilityFailed(Ability, FailureReason);
	}
}

void UCBAAbilitySystemComponent::ClientNotifyAbilityFailed_Implementation(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason)
{
	HandleAbilityFailed(Ability, FailureReason);
}

void UCBAAbilitySystemComponent::HandleAbilityFailed(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason)
{
	if (const UCBAGameplayAbility* CBAAbility = Cast<const UCBAGameplayAbility>(Ability))
	{
		CBAAbility->NotifyActivationFailed(FailureReason);
	}
}
