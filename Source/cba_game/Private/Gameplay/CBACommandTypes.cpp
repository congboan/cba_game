// Copyright Epic Games, Inc. All Rights Reserved.

#include "Gameplay/CBACommandTypes.h"

#include "GameFramework/Actor.h"
#include "UObject/CoreNet.h"

namespace
{
	/** Units 上限：防止恶意包导致超大数组分配（远大于任何 RTS 编队规模） */
	constexpr int32 CBACommandMaxNetUnits = 255;
}

bool FCBACommandTargetData::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	if (Map == nullptr)
	{
		bOutSuccess = false;
		return false;
	}

	Ar << Location;

	UObject* Target = TargetActor.Get();
	Map->SerializeObject(Ar, AActor::StaticClass(), Target);
	if (Ar.IsLoading())
	{
		TargetActor = Cast<AActor>(Target);
	}

	int32 NumUnits = Units.Num();
	Ar << NumUnits;
	if (Ar.IsLoading())
	{
		if (NumUnits < 0 || NumUnits > CBACommandMaxNetUnits)
		{
			UE_LOG(LogTemp, Warning, TEXT("FCBACommandTargetData::NetSerialize: Units=%d 超出范围 [0,%d]，拒绝加载"),
				NumUnits, CBACommandMaxNetUnits);
			bOutSuccess = false;
			return false;
		}
		Units.SetNum(NumUnits);
	}
	else if (NumUnits > CBACommandMaxNetUnits)
	{
		UE_LOG(LogTemp, Warning, TEXT("FCBACommandTargetData::NetSerialize: Units=%d 超过上限 %d，拒绝发送"),
			NumUnits, CBACommandMaxNetUnits);
		bOutSuccess = false;
		return false;
	}

	for (int32 Index = 0; Index < NumUnits; ++Index)
	{
		UObject* Unit = Units.IsValidIndex(Index) ? Units[Index].Get() : nullptr;
		Map->SerializeObject(Ar, AActor::StaticClass(), Unit);
		if (Ar.IsLoading())
		{
			Units[Index] = Cast<AActor>(Unit);
		}
	}

	bOutSuccess = true;
	return true;
}
