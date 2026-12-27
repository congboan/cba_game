// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBACommandPawn.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/GameplayCameraComponent.h"
#include "Pawn/CBAPawnComponent_Hero.h"
#include "Pawn/CBASelectionComponent.h"

ACBACommandPawn::ACBACommandPawn(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	HeroComponent = CreateDefaultSubobject<UCBAPawnComponent_Hero>(TEXT("HeroComponent"));
	SelectionComponent = CreateDefaultSubobject<UCBASelectionComponent>(TEXT("SelectionComponent"));

	CameraComponent = CreateDefaultSubobject<UGameplayCameraComponent>(TEXT("GameplayCameraComponent"));
	CameraComponent->SetupAttachment(CapsuleComponent);
}
