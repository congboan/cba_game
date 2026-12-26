#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/CBAGameplayAbility.h"
#include "CBAGameplayAbility_FromInventory.generated.h"

class UInventoryItemInstance;

/**
 * 由物品实例授予并与之关联的 Ability 基类。
 *
 * 契约：物品片段 `FCBAInventoryFragment_GrantAbilities` 授予时把物品实例写进
 * `Spec.SourceObject`，本类据此反查：
 *   AbilitySpec.SourceObject -> UInventoryItemInstance
 *
 * 装备授予的 Ability 继承本类并覆写 `GetAssociatedItem()`（见 CBAGameplayAbility_FromEquipment）。
 */
UCLASS()
class CBA_GAME_API UCBAGameplayAbility_FromInventory : public UCBAGameplayAbility
{
	GENERATED_BODY()

public:
	UCBAGameplayAbility_FromInventory();

	/** 授予此能力的物品实例（SourceObject 直接是 UInventoryItemInstance）。 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Ability")
	virtual UInventoryItemInstance* GetAssociatedItem() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
