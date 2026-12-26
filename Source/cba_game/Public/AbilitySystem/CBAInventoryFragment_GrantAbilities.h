#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "Inventory/InventoryFragmentBase.h"
#include "CBAInventoryFragment_GrantAbilities.generated.h"

class UGameplayAbility;
class UInventoryItemInstance;

/**
 * 物品授予条目 — 描述一条由此物品授予（或撤销）的技能。
 *
 * 条目只引用技能类本身（C++ / 蓝图 / AngelScript 子类均可），技能身份与数值
 * 由该类的默认属性与 AssetTags 承担。
 */
USTRUCT(BlueprintType)
struct CBA_GAME_API FCBAInventoryAbilityGrantEntry
{
	GENERATED_BODY()

	/** 授予的技能类。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TSoftClassPtr<UGameplayAbility> AbilityClass;

	/** 授予等级。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "1"))
	int32 Level = 1;

	/**
	 * 可选输入标签。
	 * `InputTag_WithValue.*` 写入 Spec.DynamicAbilityTriggers（HandleGameplayEvent 路由）；
	 * 其余写入 DynamicSpecSourceTags（AbilityInputTagPressed 队列）——与 UCBAAbilitySet 同一判据。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	FGameplayTag InputTag;
};

/**
 * 物品片段 — 物品实例创建时授予技能、移除时撤销技能。
 *
 * 由 InventoryFramework 插件迁入项目层：授予策略依赖项目级输入路由判据
 * （CBAGameplayTags::InputTag_WithValue）与项目 GA 基类体系
 * （UCBAGameplayAbility_FromInventory / _FromEquipment 读写 Spec.SourceObject），
 * 底层插件不应知道这些。
 *
 * 行为：从物品实例的 Outer Actor 解析 ASC，仅服务器执行；Spec.SourceObject = 物品实例，
 * 撤销时按 SourceObject 精确回收；同一 Instance 已授予过同类技能时跳过（幂等）。
 * 持有/装备时机由片段种类决定：本片走 OnInstanceCreated/OnInstanceRemoved（持有即生效）。
 */
USTRUCT(BlueprintType)
struct CBA_GAME_API FCBAInventoryFragment_GrantAbilities : public FInventoryFragment_Base
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TArray<FCBAInventoryAbilityGrantEntry> Abilities;

	virtual void OnInstanceCreated(UInventoryItemInstance* Instance) const override;
	virtual void OnInstanceRemoved(UInventoryItemInstance* Instance) const override;
};
