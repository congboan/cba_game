// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystem/CBAAbilityActivationGroup.h"
#include "AbilitySystemComponent.h"
#include "CBAAbilitySystemComponent.generated.h"

class UCBAGameplayAbility;
class UExperienceAbilityTagRelationshipMapping;
struct FGameplayAbilitySpec;

/**
 * 项目 ASC，职责对齐 Lyra 的 ULyraAbilitySystemComponent。
 *
 * 两条输入路径共用同一个 ASC，**由 InputAction 的值类型决定走哪条**（HeroComponent 分流）：
 *
 *   1. GameplayEvent 路径（连续量：Axis1D/2D/3D）
 *      HeroComponent → HandleGameplayEvent（payload = 原始 FInputActionValue）
 *      → TriggerAbilityFromGameplayEvent → InternalTryActivateAbility(..., &EventData)
 *      → GA 的 ActivateAbility 拿到 TriggerEventData
 *
 *   2. InputTag 路径（按钮：Boolean）
 *      HeroComponent → AbilityInputTagPressed(Tag) → 入队
 *      → ProcessAbilityInput 按 ActivationPolicy 激活
 *      **不带 payload**：TriggerEventData 为 nullptr，需要数值的能力请走 GameplayEvent 路径。
 *
 * 与 Lyra 的差异：这里额外提供了激活组（ECBAAbilityActivationGroup）与
 * 「按句柄去重」的按住队列；输入 payload 的搬运则完全交给 GameplayEvent 路径。
 *
 * 未实现（刻意）：不提供 Lyra 的「输入 tag → 遍历 spec」之外的任何隐式匹配；
 * DynamicSpecSourceTags 由 AbilitySet 授予时写入（插件版 `UExperienceAbilitySet` 无条件写）。
 */
UCLASS()
class CBA_GAME_API UCBAAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UCBAAbilitySystemComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/**
	 * ASC 就绪回调：服务器侧确保 AAF EventRouter 正在运行（GE → Event / Event → Event 路由）。
	 * 基类 UAbilitySystemComponent 里是 public，此处保持 public —— CBAPawnWithAbilities 自持 ASC 时直接调它。
	 */
	virtual void InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor) override;

	typedef TFunctionRef<bool(const UCBAGameplayAbility* CBAAbility, FGameplayAbilitySpecHandle Handle)> TShouldCancelAbilityFunc;

	/** 按谓词取消能力（激活组取消、输入取消都走它） */
	void CancelAbilitiesByFunc(TShouldCancelAbilityFunc ShouldCancelFunc, bool bReplicateCancelAbility);

	/** 取消所有由输入激活的能力 */
	void CancelInputActivatedAbilities(bool bReplicateCancelAbility);

	// ---- 输入 API ----

	/** 按下：把带该 InputTag 的 spec 句柄入队，下一帧由 ProcessAbilityInput 激活（不带 payload） */
	void AbilityInputTagPressed(const FGameplayTag& InputTag);

	void AbilityInputTagReleased(const FGameplayTag& InputTag);

	/** 每帧消费输入队列：按 ActivationPolicy 决定激活时机 */
	void ProcessAbilityInput(float DeltaTime, bool bGamePaused);

	void ClearAbilityInput();

	// ---- 激活组 ----
	bool IsActivationGroupBlocked(ECBAAbilityActivationGroup Group) const;
	void AddAbilityToActivationGroup(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* Ability);
	void RemoveAbilityFromActivationGroup(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* Ability);
	void CancelActivationGroupAbilities(ECBAAbilityActivationGroup Group, UCBAGameplayAbility* IgnoreAbility, bool bReplicateCancelAbility);

	// ---- Tag 关系映射 ----
	void SetTagRelationshipMapping(UExperienceAbilityTagRelationshipMapping* NewMapping);
	void GetAdditionalActivationTagRequirements(const FGameplayTagContainer& AbilityTags, FGameplayTagContainer& OutActivationRequired, FGameplayTagContainer& OutActivationBlocked) const;

protected:
	//~ Begin UAbilitySystemComponent interface
	virtual void AbilitySpecInputPressed(FGameplayAbilitySpec& Spec) override;
	virtual void AbilitySpecInputReleased(FGameplayAbilitySpec& Spec) override;
	virtual void NotifyAbilityFailed(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason) override;
	virtual void ApplyAbilityBlockAndCancelTags(const FGameplayTagContainer& AbilityTags, UGameplayAbility* RequestingAbility, bool bEnableBlockTags, const FGameplayTagContainer& BlockTags, bool bExecuteCancelTags, const FGameplayTagContainer& CancelTags) override;
	virtual void HandleChangeAbilityCanBeCanceled(const FGameplayTagContainer& AbilityTags, UGameplayAbility* RequestingAbility, bool bCanBeCanceled) override;
	//~ End UAbilitySystemComponent interface

	UFUNCTION(Client, Unreliable)
	void ClientNotifyAbilityFailed(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason);

	void HandleAbilityFailed(const UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason);

	/** 本帧按下的输入（每帧消费后清空） */
	TArray<FGameplayAbilitySpecHandle> InputPressedSpecHandles;

	/** 本帧释放的输入 */
	TArray<FGameplayAbilitySpecHandle> InputReleasedSpecHandles;

	/** 当前按住中的输入（同一句柄只留一条），供 WhileInputActive 每帧重试激活 */
	TArray<FGameplayAbilitySpecHandle> InputHeldSpecHandles;

	int32 ActivationGroupCounts[static_cast<uint8>(ECBAAbilityActivationGroup::MAX)];

	UPROPERTY()
	TObjectPtr<UExperienceAbilityTagRelationshipMapping> TagRelationshipMapping;
};
