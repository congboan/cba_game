// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAInventoryFragment_GrantAbilities.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/GameplayAbility.h"
#include "GameFramework/Actor.h"
#include "Gameplay/CBAGameplayTags.h"
#include "GameplayAbilitySpec.h"
#include "Inventory/InventoryItemInstance.h"

namespace
{
	AActor* FindInstanceOwnerActor(const UInventoryItemInstance* Instance)
	{
		if (!Instance)
		{
			return nullptr;
		}

		if (AActor* OuterActor = Cast<AActor>(Instance->GetOuter()))
		{
			return OuterActor;
		}

		return Instance->GetTypedOuter<AActor>();
	}

	UAbilitySystemComponent* FindInstanceOwnerASC(const UInventoryItemInstance* Instance)
	{
		AActor* OwnerActor = FindInstanceOwnerActor(Instance);
		return OwnerActor ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwnerActor, /*LookForComponent*/ true) : nullptr;
	}

	/** 该物品实例是否已经授予过同类技能（同一 SourceObject 防重复授予）。 */
	bool HasGrantedAbilitySpec(const UAbilitySystemComponent* ASC, const UInventoryItemInstance* Instance, const UClass* AbilityClass)
	{
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.SourceObject.Get() == Instance && Spec.Ability && Spec.Ability->GetClass() == AbilityClass)
			{
				return true;
			}
		}

		return false;
	}
}

void FCBAInventoryFragment_GrantAbilities::OnInstanceCreated(UInventoryItemInstance* Instance) const
{
	if (!Instance || Abilities.IsEmpty())
	{
		return;
	}

	UAbilitySystemComponent* ASC = FindInstanceOwnerASC(Instance);
	if (!ASC)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[CBA] GrantAbilities: no ASC found for item instance %s (outer=%s)."),
			*GetNameSafe(Instance), *GetNameSafe(Instance->GetOuter()));
		return;
	}

	if (!ASC->IsOwnerActorAuthoritative())
	{
		return;
	}

	TSet<const UClass*> GrantedClasses;
	for (const FCBAInventoryAbilityGrantEntry& Entry : Abilities)
	{
		UClass* AbilityClass = Entry.AbilityClass.LoadSynchronous();
		if (!AbilityClass || !AbilityClass->IsChildOf(UGameplayAbility::StaticClass()))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[CBA] GrantAbilities: skip invalid AbilityClass '%s' on item %s."),
				*Entry.AbilityClass.ToString(), *GetNameSafe(Instance));
			continue;
		}

		if (GrantedClasses.Contains(AbilityClass))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[CBA] GrantAbilities: duplicate ability class '%s' on item %s; skipped."),
				*AbilityClass->GetName(), *GetNameSafe(Instance));
			continue;
		}
		GrantedClasses.Add(AbilityClass);

		// 幂等：同一实例重复进包（AddItemInstance 无查重）时不叠第二份 spec。
		if (HasGrantedAbilitySpec(ASC, Instance, AbilityClass))
		{
			continue;
		}

		FGameplayAbilitySpec Spec(AbilityClass, FMath::Max(1, Entry.Level));
		Spec.SourceObject = Instance;

		if (Entry.InputTag.IsValid())
		{
			// 与 UCBAAbilitySet / HeroComponent 同一判据：带值走 trigger，其余走 dynamic spec source tag。
			if (Entry.InputTag.MatchesTag(CBAGameplayTags::InputTag_WithValue))
			{
				FAbilityTriggerData& Trigger = Spec.DynamicAbilityTriggers.AddDefaulted_GetRef();
				Trigger.TriggerTag = Entry.InputTag;
				Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
			}
			else
			{
				Spec.GetDynamicSpecSourceTags().AddTag(Entry.InputTag);
			}
		}

		const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(Spec);
		if (!Handle.IsValid())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[CBA] GrantAbilities: failed to grant %s from item %s."),
				*AbilityClass->GetName(), *GetNameSafe(Instance));
		}
	}
}

void FCBAInventoryFragment_GrantAbilities::OnInstanceRemoved(UInventoryItemInstance* Instance) const
{
	if (!Instance)
	{
		return;
	}

	UAbilitySystemComponent* ASC = FindInstanceOwnerASC(Instance);
	if (!ASC || !ASC->IsOwnerActorAuthoritative())
	{
		return;
	}

	TArray<FGameplayAbilitySpecHandle> HandlesToClear;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.SourceObject.Get() == Instance)
		{
			HandlesToClear.Add(Spec.Handle);
		}
	}

	for (const FGameplayAbilitySpecHandle& Handle : HandlesToClear)
	{
		if (Handle.IsValid())
		{
			ASC->ClearAbility(Handle);
		}
	}

	if (HandlesToClear.Num() > 0)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[CBA] GrantAbilities: revoked %d abilities granted from item %s."),
			HandlesToClear.Num(), *GetNameSafe(Instance));
	}
}
