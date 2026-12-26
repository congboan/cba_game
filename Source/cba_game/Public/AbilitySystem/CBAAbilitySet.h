// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ExperienceAbilitySet.h"
#include "CBAAbilitySet.generated.h"

class UAbilitySystemComponent;

/**
 * 项目 AbilitySet：按 **InputTag 命名空间**自动选择输入路由。
 *
 *   - `InputTag.WithValue.*` → 写 `Spec.DynamicAbilityTriggers`，由 `HandleGameplayEvent` 触发
 *                             （带值：payload 为 `FInputActionValue`）
 *   - 其它 InputTag          → 写 `Spec.DynamicSpecSourceTags`，由 `AbilityInputTagPressed`
 *                             触发（Lyra 原生，支持 `OnInputTriggered` / `WhileInputActive`）
 *
 * 分流依据与 HeroComponent 完全一致（同一个 `InputTag_WithValue` 根标签），
 * 所以**配错 Set 类型不再可能** —— 项目里所有 AbilitySet 都用本类即可。
 *
 * 因为 `GiveToAbilitySystem` 是 virtual（`ExperienceAbilitySet.h:89`），
 * 授予点按 `UExperiencePawnData::AbilitySets` 遍历即可，虚分派自动到位，无需向下转型。
 */
UCLASS(BlueprintType, Const)
class CBA_GAME_API UCBAAbilitySet : public UExperienceAbilitySet
{
	GENERATED_BODY()

public:
	UCBAAbilitySet();

protected:
	/**
	 * 与父类的差异：按 `InputTag_WithValue` 分流 —— 带值的绑 trigger，其余保持父类的 dynamic tag 语义。
	 */
	virtual void GiveGameplayAbilities(
		UAbilitySystemComponent* AbilitySystemComponent,
		FExperienceAbilitySet_GrantedHandles* OutGrantedHandles,
		UObject* SourceObject) const override;
};
