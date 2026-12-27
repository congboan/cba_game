// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBASelectionComponent.h"

#include "GameFramework/Actor.h"

UCBASelectionComponent::UCBASelectionComponent()
{
	// 纯本地状态：服务器不维护选中
	SetIsReplicatedByDefault(false);
}

TArray<AActor*> UCBASelectionComponent::GetSelectedUnits() const
{
	TArray<AActor*> Result;
	Result.Reserve(SelectedUnits.Num());
	for (const TObjectPtr<AActor>& Unit : SelectedUnits)
	{
		if (Unit != nullptr)
		{
			Result.Add(Unit.Get());
		}
	}
	return Result;
}

void UCBASelectionComponent::SetSelectedUnits(const TArray<AActor*>& InUnits)
{
	TArray<TObjectPtr<AActor>> NewUnits;
	NewUnits.Reserve(InUnits.Num());
	for (AActor* Unit : InUnits)
	{
		if (IsValid(Unit) && !NewUnits.Contains(Unit))
		{
			NewUnits.Add(Unit);
		}
	}

	if (HasSameUnits(NewUnits))
	{
		return;
	}

	SelectedUnits = MoveTemp(NewUnits);
	OnSelectionChanged.Broadcast(GetSelectedUnits());
}

void UCBASelectionComponent::ClearSelection()
{
	if (SelectedUnits.Num() == 0)
	{
		return;
	}

	SelectedUnits.Reset();
	OnSelectionChanged.Broadcast(GetSelectedUnits());
}

int32 UCBASelectionComponent::PruneInvalidUnits()
{
	const int32 NumBefore = SelectedUnits.Num();
	SelectedUnits.RemoveAll([](const TObjectPtr<AActor>& Unit) { return !IsValid(Unit); });
	const int32 NumRemoved = NumBefore - SelectedUnits.Num();

	if (NumRemoved > 0)
	{
		OnSelectionChanged.Broadcast(GetSelectedUnits());
	}

	return NumRemoved;
}

bool UCBASelectionComponent::HasSameUnits(const TArray<TObjectPtr<AActor>>& InUnits) const
{
	if (SelectedUnits.Num() != InUnits.Num())
	{
		return false;
	}

	for (int32 Index = 0; Index < SelectedUnits.Num(); ++Index)
	{
		if (SelectedUnits[Index] != InUnits[Index])
		{
			return false;
		}
	}

	return true;
}
