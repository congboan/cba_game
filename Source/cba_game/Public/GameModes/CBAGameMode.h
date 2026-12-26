// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameModes/ExperienceGameMode.h"
#include "CBAGameMode.generated.h"

class UExperiencePawnData;

/**
 * 游戏模式。
 *
 * 与 Experience 插件的基类相比只改一处：PawnData 的解析顺序。
 *
 * 项目基类 `AExperienceGameMode::GetPawnDataForController` 直接返回 Experience 的
 * DefaultPawnData（ExperienceGameMode.cpp:25-40），而 Lyra 是 **PlayerState 上的
 * PawnData 优先**（LyraGameMode.cpp:45-57）。差异的后果：
 *   - 玩家在中途换角色/换 PawnData（Experience 之外的第二来源）时，基类实现永远读不到
 *   - PawnData 的真相源会分裂成两处（Experience 与 PlayerState），后续出现不一致时难以判定
 *
 * 因此这里恢复 Lyra 的顺序：先查 PlayerState，未就绪时回退到 Experience，
 * 再回退到基类行为。
 */
UCLASS()
class CBA_GAME_API ACBAGameMode : public AExperienceGameMode
{
	GENERATED_BODY()

public:
	ACBAGameMode(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual const UExperiencePawnData* GetPawnDataForController(const AController* InController) const override;
};
