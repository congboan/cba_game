// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/CBAGameMode.h"

#include "Experience/ExperiencePawnData.h"
#include "GameModes/CBAGameState.h"
#include "Player/CBAPlayerController.h"
#include "Player/CBAPlayerState.h"

ACBAGameMode::ACBAGameMode(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 与 Lyra 一致：这四类在 GameMode 上集中指定，不依赖蓝图或 ini 分散配置。
	// DefaultPawnClass 刻意不设 —— Pawn 一律由 PawnData->PawnClass 决定（见 GetPawnDataForController）。
	GameStateClass = ACBAGameState::StaticClass();
	PlayerStateClass = ACBAPlayerState::StaticClass();
	PlayerControllerClass = ACBAPlayerController::StaticClass();
}

const UExperiencePawnData* ACBAGameMode::GetPawnDataForController(const AController* InController) const
{
	// 1) PlayerState 上的 PawnData 优先 —— 它由 Experience 加载完成后注入（见 ACBAPlayerState）
	if (InController != nullptr)
	{
		if (const ACBAPlayerState* PlayerState = InController->GetPlayerState<ACBAPlayerState>())
		{
			if (const UExperiencePawnData* PawnData = PlayerState->GetPawnData<UExperiencePawnData>())
			{
				return PawnData;
			}
		}
	}

	// 2) 兜底：Experience 的 DefaultPawnData（基类行为）
	//    首次 spawn 时 PlayerState 的 PawnData 往往还没写入，必须保留这条路
	return Super::GetPawnDataForController(InController);
}
