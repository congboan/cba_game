// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/CBAAbilityActivationGroup.h"
#include "AbilitySystem/UGA_AssemblyBase.h"
#include "CBAGameplayAbility.generated.h"

/**
 * 项目 GA 基类。
 *
 * 继承 AAF 的 UGA_AssemblyBase（保留其 ActivationPolicy / 失败消息 / 取消日志），
 * 补上 Lyra 侧的 ASC 协作契约：激活组。
 *
 * 为什么激活组不做进 AAF：AAF 的 specs/aaf-named-slots.md 把它列为暂缓项；
 * 放在这里，数据驱动 GA 与手写 GA 都能复用，且不用改插件。
 */
UCLASS(Abstract)
class CBA_GAME_API UCBAGameplayAbility : public UGA_AssemblyBase
{
	GENERATED_BODY()

public:
	UCBAGameplayAbility();

	UFUNCTION(BlueprintPure, Category = "CBA|Ability")
	ECBAAbilityActivationGroup GetActivationGroup() const { return ActivationGroup; }

	/**
	 * 激活失败通知入口。
	 * AAF 的 NativeOnAbilityFailedToActivate 是 protected，ASC 需要 public 转发点。
	 */
	void NotifyActivationFailed(const FGameplayTagContainer& FailureReason) const;

protected:
	//~ Begin UGameplayAbility interface
	virtual bool CanActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;
	//~ End UGameplayAbility interface

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "CBA|Ability")
	ECBAAbilityActivationGroup ActivationGroup = ECBAAbilityActivationGroup::Independent;
};
