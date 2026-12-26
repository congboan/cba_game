// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAGameplayAbility_FromEquipment.h"

#include "Abilities/GameplayAbility.h"
#include "Equipment/EquipmentInstance.h"
#include "GameplayAbilitySpec.h"
#include "Inventory/InventoryItemInstance.h"

UCBAGameplayAbility_FromEquipment::UCBAGameplayAbility_FromEquipment()
	: Super()
{
}

UEquipmentInstance* UCBAGameplayAbility_FromEquipment::GetAssociatedEquipment() const
{
	if (FGameplayAbilitySpec* Spec = UGameplayAbility::GetCurrentAbilitySpec())
	{
		return Cast<UEquipmentInstance>(Spec->SourceObject.Get());
	}

	return nullptr;
}

UInventoryItemInstance* UCBAGameplayAbility_FromEquipment::GetAssociatedItem() const
{
	if (UEquipmentInstance* Equipment = GetAssociatedEquipment())
	{
		return Cast<UInventoryItemInstance>(Equipment->GetInstigator());
	}

	return nullptr;
}
