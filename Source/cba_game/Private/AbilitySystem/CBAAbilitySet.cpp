// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAAbilitySet.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Gameplay/CBAGameplayTags.h"
#include "GameplayAbilitySpec.h"

UCBAAbilitySet::UCBAAbilitySet()
{
}

void UCBAAbilitySet::GiveGameplayAbilities(
	UAbilitySystemComponent* AbilitySystemComponent,
	FExperienceAbilitySet_GrantedHandles* OutGrantedHandles,
	UObject* SourceObject) const
{
	for (int32 AbilityIndex = 0; AbilityIndex < GrantedGameplayAbilities.Num(); ++AbilityIndex)
	{
		const FExperienceAbilitySet_GameplayAbility& AbilityToGrant = GrantedGameplayAbilities[AbilityIndex];
		if (!IsValid(AbilityToGrant.Ability))
		{
			UE_LOG(LogTemp, Error, TEXT("GrantedGameplayAbilities[%d] on ability set [%s] is not valid."),
				AbilityIndex, *GetNameSafe(this));
			continue;
		}

		UGameplayAbility* AbilityCDO = AbilityToGrant.Ability->GetDefaultObject<UGameplayAbility>();

		FGameplayAbilitySpec AbilitySpec(AbilityCDO, AbilityToGrant.AbilityLevel);
		AbilitySpec.SourceObject = SourceObject;

		if (AbilityToGrant.InputTag.IsValid())
		{
			// 与 HeroComponent 用同一个判据（InputTag_WithValue 根标签）分流，
			// 两边不可能配错：带值的绑 trigger，其余保持父类的 dynamic tag 语义。
			if (AbilityToGrant.InputTag.MatchesTag(CBAGameplayTags::InputTag_WithValue))
			{
				// 带值：HandleGameplayEvent 路由。GiveAbility 内部会 RegisterAbilityTriggers
				// 把它写进 ASC 的 GameplayEventTriggeredAbilities 索引。
				FAbilityTriggerData& Trigger = AbilitySpec.DynamicAbilityTriggers.AddDefaulted_GetRef();
				Trigger.TriggerTag = AbilityToGrant.InputTag;
				Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
			}
			else
			{
				// 普通：AbilityInputTagPressed 按 DynamicSpecSourceTags 匹配 spec（Lyra 原生）
				AbilitySpec.GetDynamicSpecSourceTags().AddTag(AbilityToGrant.InputTag);
			}
		}

		const FGameplayAbilitySpecHandle AbilitySpecHandle = AbilitySystemComponent->GiveAbility(AbilitySpec);
		if (OutGrantedHandles)
		{
			OutGrantedHandles->AddAbilitySpecHandle(AbilitySpecHandle);
		}
	}
}
