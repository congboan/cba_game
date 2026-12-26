// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBAPawnWithAbilities.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"

ACBAPawnWithAbilities::ACBAPawnWithAbilities(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UCBAAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);

	// 与 Lyra 的 ALyraCharacterWithAbilities 一致：Mixed
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}

void ACBAPawnWithAbilities::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 与 Lyra 一致：自带 ASC 的变体绕过 PawnExtensionComponent，直接自持 Owner 与 Avatar
	check(AbilitySystemComponent);
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
}

UAbilitySystemComponent* ACBAPawnWithAbilities::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}
