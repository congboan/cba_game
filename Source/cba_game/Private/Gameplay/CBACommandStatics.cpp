// Copyright Epic Games, Inc. All Rights Reserved.

#include "Gameplay/CBACommandStatics.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "CollisionQueryParams.h"
#include "Components/StateTreeComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/CBAGameplayTags.h"
#include "StateTreeEvents.h"

namespace
{
	constexpr double CBACommandMaxPickDistance = 4000.0;
	constexpr double CBACommandCursorTraceDistance = 100000.0;

	const FCBACommandTargetData* FindCommandTargetData(const FGameplayAbilityTargetDataHandle& Handle)
	{
		for (int32 Index = 0; Index < Handle.Num(); ++Index)
		{
			const FGameplayAbilityTargetData* Data = Handle.Get(Index);
			if (Data != nullptr && Data->GetScriptStruct() == FCBACommandTargetData::StaticStruct())
			{
				return static_cast<const FCBACommandTargetData*>(Data);
			}
		}
		return nullptr;
	}
}

FGameplayAbilityTargetDataHandle UCBACommandStatics::MakeCommandTargetData(
	const FVector& Location, AActor* TargetActor, const TArray<AActor*>& Units)
{
	FGameplayAbilityTargetDataHandle Handle;
	FCBACommandTargetData* Data = new FCBACommandTargetData();
	Data->Location = Location;
	Data->TargetActor = TargetActor;
	Data->Units.Reserve(Units.Num());
	for (AActor* Unit : Units)
	{
		if (Unit != nullptr)
		{
			Data->Units.Add(Unit);
		}
	}
	Handle.Add(Data);
	return Handle;
}

bool UCBACommandStatics::IsCommandableUnit(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return false;
	}

	// 玩家控制的 Pawn（含 CommandPawn 指挥壳）不是局内单位
	if (const APawn* Pawn = Cast<APawn>(Actor))
	{
		if (Pawn->IsPlayerControlled())
		{
			return false;
		}
	}

	return UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Actor) != nullptr;
}

bool UCBACommandStatics::PickCursorTarget(APlayerController* PlayerController, AActor* GroundReference, FVector& OutLocation, AActor*& OutTargetActor)
{
	OutLocation = FVector::ZeroVector;
	OutTargetActor = nullptr;

	if (!IsValid(PlayerController) || !IsValid(GroundReference))
	{
		return false;
	}

	FVector RayStart = FVector::ZeroVector;
	FVector RayDir = FVector::ForwardVector;
	if (!PlayerController->DeprojectMousePositionToWorld(RayStart, RayDir))
	{
		return false;
	}

	UWorld* World = PlayerController->GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	// 忽略参照物自身：CommandPawn 是无网格的指挥壳，光标射线不应被它的胶囊挡住
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CBACommandPickCursor), /*bTraceComplex*/ false, GroundReference);
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(
		Hit, RayStart, RayStart + RayDir * CBACommandCursorTraceDistance, ECC_Visibility, QueryParams);

	const FVector GroundLocation = GroundReference->GetActorLocation();
	FVector Location = GroundLocation;

	if (bHit)
	{
		Location = Hit.ImpactPoint;
		OutTargetActor = Hit.GetActor();
	}
	else
	{
		// 白盒期：无物理命中时按「与参照物同高的水平面」求交（Mover 沿地面走）
		if (FMath::Abs(RayDir.Z) < UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		const double RayT = (GroundLocation.Z - RayStart.Z) / RayDir.Z;
		if (RayT <= 0.0)
		{
			return false;
		}
		Location = RayStart + RayDir * RayT;
	}

	// 落点过远时夹到 40 m 内，避免点到天空/远处把单位拉太远
	FVector ToLocation = Location - GroundLocation;
	ToLocation.Z = 0.0;
	if (ToLocation.Size() > CBACommandMaxPickDistance)
	{
		Location = GroundLocation + ToLocation.GetSafeNormal() * CBACommandMaxPickDistance;
	}

	OutLocation = Location;
	return true;
}

TArray<AActor*> UCBACommandStatics::PickUnitsInScreenRect(APlayerController* PlayerController, FVector2D ScreenMin, FVector2D ScreenMax)
{
	TArray<AActor*> Result;
	if (!IsValid(PlayerController))
	{
		return Result;
	}

	UWorld* World = PlayerController->GetWorld();
	if (World == nullptr)
	{
		return Result;
	}

	// 容忍调用方传反
	if (ScreenMin.X > ScreenMax.X)
	{
		Swap(ScreenMin.X, ScreenMax.X);
	}
	if (ScreenMin.Y > ScreenMax.Y)
	{
		Swap(ScreenMin.Y, ScreenMax.Y);
	}

	// 白盒期：直接遍历世界所有 Actor，用 IsCommandableUnit 过滤；单位系统建好后再换注册表
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsCommandableUnit(Actor))
		{
			continue;
		}

		FVector2D ScreenLocation = FVector2D::ZeroVector;
		if (!PlayerController->ProjectWorldLocationToScreen(Actor->GetActorLocation(), ScreenLocation, /*bPlayerViewportRelative*/ false))
		{
			continue;
		}

		if (ScreenLocation.X >= ScreenMin.X && ScreenLocation.X <= ScreenMax.X
			&& ScreenLocation.Y >= ScreenMin.Y && ScreenLocation.Y <= ScreenMax.Y)
		{
			Result.Add(Actor);
		}
	}

	return Result;
}

int32 UCBACommandStatics::DispatchCommandTargetData(const FGameplayAbilityTargetDataHandle& TargetData, FGameplayTag EventTag, AActor* Instigator)
{
	const FCBACommandTargetData* Data = FindCommandTargetData(TargetData);
	if (Data == nullptr)
	{
		return 0;
	}

	const FGameplayTag UseEventTag = EventTag.IsValid() ? EventTag : CBAGameplayTags::Command_Context;
	const FName Origin = IsValid(Instigator) ? Instigator->GetFName() : NAME_None;

	TSet<AActor*> Visited;
	int32 Dispatched = 0;
	for (const TObjectPtr<AActor>& UnitPtr : Data->Units)
	{
		AActor* Unit = UnitPtr.Get();
		if (Unit == nullptr || Unit == Instigator || Visited.Contains(Unit) || !IsCommandableUnit(Unit))
		{
			continue;
		}
		Visited.Add(Unit);

		UStateTreeComponent* StateTreeComponent = Unit->FindComponentByClass<UStateTreeComponent>();
		if (StateTreeComponent == nullptr)
		{
			continue;
		}

		// 载荷即整份 FCBACommandTargetData（含落点 + 悬停目标 + 单位列表）
		StateTreeComponent->SendStateTreeEvent(UseEventTag, FConstStructView::Make(*Data), Origin);
		++Dispatched;
	}

	UE_LOG(LogTemp, Verbose, TEXT("UCBACommandStatics::DispatchCommandTargetData: %s → %d/%d 单位（Location=%s, TargetActor=%s）"),
		*UseEventTag.ToString(), Dispatched, Data->Units.Num(), *Data->Location.ToString(), *GetNameSafe(Data->TargetActor.Get()));

	return Dispatched;
}
