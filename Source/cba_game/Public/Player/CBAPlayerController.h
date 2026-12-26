// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ModularPlayerController.h"
#include "CBAPlayerController.generated.h"

class UCBAAbilitySystemComponent;

/**
 * 项目 PlayerController。
 *
 * 唯一职责：驱动 ASC 的输入队列消费（ProcessAbilityInput）。
 *
 * 为什么必须在 PlayerController 而不是 Pawn 或 ASC 自己：
 *   ProcessAbilityInput 的时机是「本帧输入处理完之后、下一帧开始之前」，
 *   PlayerController::PostProcessInput 正是这个点，且它对每个本地玩家恰好调用一次。
 *   放在 Pawn::Tick 会因为 PlayerController 与 Pawn 的 tick 顺序不确定而错位一帧。
 */
UCLASS(Blueprintable)
class CBA_GAME_API ACBAPlayerController : public AModularPlayerController
{
	GENERATED_BODY()

public:
	ACBAPlayerController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "CBA|Player")
	UCBAAbilitySystemComponent* GetCBAAbilitySystemComponent() const;

protected:
	//~ Begin APlayerController interface
	virtual void PostProcessInput(const float DeltaTime, const bool bGamePaused) override;
	//~ End APlayerController interface
};
