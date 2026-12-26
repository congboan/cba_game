#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/CBAGameplayAbility_FromInventory.h"
#include "CBAGameplayAbility_FromEquipment.generated.h"

class UEquipmentInstance;

/**
 * 由装备实例授予并与之关联的 Ability。
 *
 * SourceObject 链：
 *   AbilitySpec.SourceObject -> UEquipmentInstance -> Instigator -> UInventoryItemInstance
 *
 * 继承 `UCBAGameplayAbility_FromInventory`（基类默认把 SourceObject 当物品实例），
 * 本类覆写 `GetAssociatedItem()` 走装备路径。
 */
UCLASS()
class CBA_GAME_API UCBAGameplayAbility_FromEquipment : public UCBAGameplayAbility_FromInventory
{
	GENERATED_BODY()

public:
	UCBAGameplayAbility_FromEquipment();

	/** 授予此能力的装备实例。 */
	UFUNCTION(BlueprintCallable, Category = "Equipment|Ability")
	UEquipmentInstance* GetAssociatedEquipment() const;

	/** 覆写：经装备实例的 Instigator 取提供装备的物品实例。 */
	virtual UInventoryItemInstance* GetAssociatedItem() const override;
};
