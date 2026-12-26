// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/CBAPlayerController.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/PlayerState.h"

ACBAPlayerController::ACBAPlayerController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

UCBAAbilitySystemComponent* ACBAPlayerController::GetCBAAbilitySystemComponent() const
{
	if (const IAbilitySystemInterface* PlayerStateAsASI = Cast<IAbilitySystemInterface>(GetPlayerState<APlayerState>()))
	{
		return Cast<UCBAAbilitySystemComponent>(PlayerStateAsASI->GetAbilitySystemComponent());
	}

	return nullptr;
}

void ACBAPlayerController::PostProcessInput(const float DeltaTime, const bool bGamePaused)
{
	if (UCBAAbilitySystemComponent* CBAAbilitySystemComponent = GetCBAAbilitySystemComponent())
	{
		CBAAbilitySystemComponent->ProcessAbilityInput(DeltaTime, bGamePaused);
	}

	Super::PostProcessInput(DeltaTime, bGamePaused);
}
