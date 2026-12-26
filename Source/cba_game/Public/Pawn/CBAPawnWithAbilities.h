// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Pawn/CBAPawnBase.h"
#include "CBAPawnWithAbilities.generated.h"

class UCBAAbilitySystemComponent;

/**
 * 自带 ASC 的 Pawn 变体，对应 Lyra 的 ALyraCharacterWithAbilities。
 *
 * 用途：没有 PlayerState 的场合 —— AI、测试角色、单机演示关卡。
 * 正常玩家 Pawn 应走 ACBAPawnBase + ACBAPlayerState 的路径，让 ASC 跨 Pawn 存活。
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBAPawnWithAbilities : public ACBAPawnBase
{
	GENERATED_BODY()

public:
	ACBAPawnWithAbilities(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~ Begin AActor interface
	virtual void PostInitializeComponents() override;
	//~ End AActor interface

	//~ Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~ End IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category = "CBA|Ability")
	UCBAAbilitySystemComponent* GetCBAAbilitySystemComponent() const { return AbilitySystemComponent; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Ability")
	TObjectPtr<UCBAAbilitySystemComponent> AbilitySystemComponent;
};
