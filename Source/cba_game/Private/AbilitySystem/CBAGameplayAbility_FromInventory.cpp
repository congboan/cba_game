// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/CBAGameplayAbility_FromInventory.h"

#include "Abilities/GameplayAbility.h"
#include "GameplayAbilitySpec.h"
#include "Inventory/InventoryItemInstance.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

UCBAGameplayAbility_FromInventory::UCBAGameplayAbility_FromInventory()
	: Super()
{
}

UInventoryItemInstance* UCBAGameplayAbility_FromInventory::GetAssociatedItem() const
{
	if (FGameplayAbilitySpec* Spec = UGameplayAbility::GetCurrentAbilitySpec())
	{
		return Cast<UInventoryItemInstance>(Spec->SourceObject.Get());
	}

	return nullptr;
}

#if WITH_EDITOR
EDataValidationResult UCBAGameplayAbility_FromInventory::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	if (InstancingPolicy == EGameplayAbilityInstancingPolicy::NonInstanced)
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	{
		Context.AddError(NSLOCTEXT("CBA", "InventoryAbilityMustBeInstanced", "Inventory-granted ability must be instanced"));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
