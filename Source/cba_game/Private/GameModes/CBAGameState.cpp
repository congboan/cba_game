// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/CBAGameState.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"

ACBAGameState::ACBAGameState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UCBAAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);

	// 全局 ASC 没有 PlayerState 那层 Ownership 裁剪，所有端都需要完整 GE/Cue 信息
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Full);
}

UAbilitySystemComponent* ACBAGameState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}
