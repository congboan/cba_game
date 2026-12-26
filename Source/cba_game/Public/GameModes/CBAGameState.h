// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameModes/ExperienceGameState.h"
#include "CBAGameState.generated.h"

class UCBAAbilitySystemComponent;

/**
 * 游戏状态，结构对齐 Lyra 的 ALyraGameState（去掉队伍/回放部分）。
 *
 * 两件事：
 *  1. 继承 AExperienceGameState，天然带 ExperienceManagerComponent —— 这是 Experience
 *     加载的宿主，**没有它就整个 Experience 流程不会启动**（GameMode 也从这里读 PawnData）
 *  2. 持有一个 game-wide ASC，主要给世界级 GameplayCue / 全局效果用，
 *     不承载玩家能力（那是 PlayerState 的 ASC）
 */
UCLASS()
class CBA_GAME_API ACBAGameState : public AExperienceGameState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ACBAGameState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~ Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~ End IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category = "CBA|Ability")
	UCBAAbilitySystemComponent* GetCBAAbilitySystemComponent() const { return AbilitySystemComponent; }

protected:
	/** 全局 ASC：只做 gameplay cue 等世界级效果，不授予玩家能力 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Ability")
	TObjectPtr<UCBAAbilitySystemComponent> AbilitySystemComponent;
};
