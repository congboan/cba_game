#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GameplayEffectTypes.h"
#include "FAssemblyEffectRoute.generated.h"

/**
 * 效果路由规则条目 —— 由路由载体 GE 上的 UGETriggerComponent_Assembly 声明。
 *
 * 语义：「满足这些条件的效果被应用时 → 派发 TriggerTag」。
 * 规则**不表达「监听哪个 GE 资产」**，该语义由 AssetTagRequirements 覆盖；也不表达
 * 「把效果给谁」—— Router 只负责命中与派发，去向由响应事件的 GA 决定。
 *
 * 条件集对齐引擎 UAbilityTask_WaitGameplayEffectApplied 的过滤顺序
 * （AbilityTask_WaitGameplayEffectApplied.cpp:23-107）：
 *   Filter → Source/TargetTagRequirements → Asset/GrantedTagRequirements
 * 四组 FGameplayTagRequirements 各自内含 TagQuery，RequirementsMet 会一并求值
 * RequireTags / IgnoreTags / TagQuery 三者（GameplayEffectTypes.cpp:1165-1172），
 * 因此单结构体即已覆盖引擎 Requirements 与 _Query 两种形态。
 */
USTRUCT(BlueprintType)
struct ASSEMBLYABILITYFRAMEWORKRUNTIME_API FAssemblyEffectRoute
{
	GENERATED_BODY()

	// ── 条件 ──────────────────────────────────────────

	/**
	 * 源 Actor 必须是此类的实例（空 = 不限）。
	 *
	 * 不用引擎的 FGameplayTargetDataFilterHandle：其内部 Filter 是裸 TSharedPtr 而非
	 * UPROPERTY，不参与序列化，配置在 GE 资产上存不下来（引擎自身也只把它当运行时参数，
	 * 见 AbilityTask_WaitGameplayEffectApplied.h:26 的非 UPROPERTY 成员 Filter）。
	 * 故改用可序列化的类过滤，覆盖"只对某类施加者反应"的主用例。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Filter")
	TSubclassOf<AActor> SourceActorClass;

	/** 源 Actor 的 tag 条件（取自 Spec.CapturedSourceTags）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Filter")
	FGameplayTagRequirements SourceTagRequirements;

	/** 目标 Actor 的 tag 条件（取自 Spec.CapturedTargetTags）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Filter")
	FGameplayTagRequirements TargetTagRequirements;

	/** 被应用效果自身 tag 的条件（GE 资产的 'Tags this Effect Has'）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Filter")
	FGameplayTagRequirements AssetTagRequirements;

	/** 被应用效果授予目标的 tag 的条件（GE 资产的 'Grant Tags to Target Actor'）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Filter")
	FGameplayTagRequirements GrantedTagRequirements;

	// ── 行为开关 ──────────────────────────────────────

	/** 是否在周期效果每次执行时也参与求值（Duration + Period 的 GE）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute")
	bool bListenForPeriodicEffects = false;

	/** 是否只触发一次（载体 GE 实例存续期内）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute")
	bool bTriggerOnce = false;

	// ── 出口 ──────────────────────────────────────────

	/** 命中后派发的触发身份标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Emit")
	FGameplayTag TriggerTag;

	/** 命中后随事件注入的数值修正（Tag → 值），交由响应方 GA 解释。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EffectRoute|Emit")
	TMap<FGameplayTag, float> Modifiers;
};
