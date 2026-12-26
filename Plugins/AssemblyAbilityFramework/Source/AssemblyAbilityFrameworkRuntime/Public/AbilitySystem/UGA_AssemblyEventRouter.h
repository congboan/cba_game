#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayTagContainer.h"
#include "AbilityData/FAssemblyAbilityTrigger.h"
#include "AbilityData/FAssemblyEffectRoute.h"
#include "UGA_AssemblyEventRouter.generated.h"

class UAbilitySystemComponent;
struct FActiveGameplayEffect;
struct FGameplayEffectRemovalInfo;
struct FGameplayEffectSpec;

/**
 * 调度表条目 — 自包含全部触发信息。
 * Trigger 字段已包含 ListenTag / TriggerTag / Modifiers，可脱离 Map Key 独立使用。
 */
USTRUCT()
struct FAssemblyTriggerSpec
{
	GENERATED_BODY()

	/** 完整的触发器数据（ListenTag, TriggerTag, Modifiers）。 */
	UPROPERTY()
	FAssemblyAbilityTrigger Trigger;

	/** 关联的 GE 句柄（用于 GE 过期时精确清理）。 */
	UPROPERTY()
	FActiveGameplayEffectHandle GEHandle;
};

/**
 * 效果路由运行时条目 — 规则配置 + 载体 GE 句柄 + TriggerOnce 状态。
 *
 * 规则表为**无 key 数组**：每次 GE 应用全量求值，故同批派发无顺序契约。
 */
USTRUCT()
struct FAssemblyEffectRouteSpec
{
	GENERATED_BODY()

	/** 规则配置（来自载体 GE 上的 UGETriggerComponent_Assembly::StaticEffectRoutes）。 */
	UPROPERTY()
	FAssemblyEffectRoute Route;

	/** 载体 GE 的句柄，用于按 handle 反查清理。 */
	UPROPERTY()
	FActiveGameplayEffectHandle GEHandle;

	/** bTriggerOnce 的运行时状态（随条目一并注册/回收）。 */
	bool bTriggered = false;
};

/**
 * AssemblyAbilityFramework 事件路由器 — 直读 GE 组件的单向流。
 *
 * 工作原理：
 *   - ActivateAbility 时挂 OnActiveGameplayEffectAddedDelegateToSelf，
 *     并补扫 ASC 上已存在的所有 ActiveGE（防漏注册）。
 *   - 每个新 ActiveGE 到达时：从 Spec.Def 上查找 UGETriggerComponent_Assembly，
 *     读取其 StaticTriggers，把每条 Trigger 注册到 TriggerTable，并通过
 *     ActiveGE.EventSet.OnEffectRemoved 绑定生命周期清理。
 *   - Instant GE 不能用于注册 Trigger（瞬时移除无监听窗口） — 直接拒绝并 Warning。
 *   - 监听到 ListenTag 触发的 GameplayEvent 时，遍历 TriggerTable 匹配 ListenTag 并派发为 TriggerTag。
 *
 * 设计要点：
 *   - Trigger 在效果资产（GE）上静态配置，路由器不依赖运行时 EffectContext。
 *   - 两条路由表均为数组，按 GEHandle RemoveAll 注销；派发顺序 = 注册序（确定）。
 *   - 历史 ActiveGE 补扫：EventRouter 后于 ActiveGE 激活时不会漏。
 *   - GE 应用即注册（读组件），GE 移除即注销。
 */
UCLASS()
class ASSEMBLYABILITYFRAMEWORKRUNTIME_API UGA_AssemblyEventRouter : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_AssemblyEventRouter();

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

	void DebugDumpTable() const;

	/**
	 * 确保目标 ASC 上有 EventRouter 正在运行：已授予则直接复用，否则授予并激活。
	 * 返回 Router 实例；ASC 为空或激活失败返回 nullptr。
	 */
	static UGA_AssemblyEventRouter* EnsureOnASC(UAbilitySystemComponent* ASC);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AssemblyAbility|Safety")
	int32 MaxFanOutCount = 64;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AssemblyAbility|Safety")
	int32 MaxEventsPerFrame = 256;

	bool TryConsumeEventSlot();
	int32 GetFrameEventCount() const { return FrameEventCount; }

protected:
	/**
	 * 载体 GE 注册回调 —— 挂在 OnActiveGameplayEffectAddedDelegateToSelf 上。
	 *
	 * 该委托第一参数为 **Owner**（即本 ASC，见 GameplayEffect.cpp:4678），且
	 * **只对 duration based GE 触发**（AbilitySystemComponent.h:524），所以 Instant GE
	 * 根本不会走到这里，载体"必须持续"由委托语义天然保证。
	 */
	void OnAnyGEAdded(UAbilitySystemComponent* OwningASC, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle GEHandle);

	/**
	 * 效果路由匹配回调（Self 视角）—— 挂在 OnGameplayEffectAppliedDelegateToSelf 上。
	 *
	 * 该委托**含 Instant GE**（AbilitySystemComponent.h:518），第一参数为 **Source**（源， 
	 * 可能不是自己），故匹配路径不依赖它取 Owner，一律用 GetASC() 定位本 ASC。
	 */
	void OnAnyGEApplied(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle GEHandle);

	/**
	 * 效果路由匹配回调（Target 视角）—— 挂在 OnGameplayEffectAppliedDelegateToTarget 上。
	 *
	 * 自施加（Target == 本 ASC）时直接返回，避免与 Self 路径双触发
	 * （引擎 AbilitySystemComponent.cpp:1196 与 :1201 对两个委托都会广播）。
	 */
	void OnAnyGEAppliedToTarget(UAbilitySystemComponent* Target, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle GEHandle);

	/** 派发路径专用回调：监听 ListenTag 的 GameplayEvent 后路由到 TriggerTag。 */
	void OnDispatchEvent(const FGameplayEventData* Payload);

	/** 单条 GE 的移除回调（按 GEHandle 反查索引清理）。 */
	void OnGERemoved(const FGameplayEffectRemovalInfo& Info);

private:
	/** 把一个 ActiveGE 上的所有 Triggers 注册进表 + 绑生命周期。 */
	void RegisterTriggersFromActiveGE(UAbilitySystemComponent* OwningASC, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle GEHandle);

	/** 对一次 GE 应用求值全部效果路由规则；命中集合先拷贝再派发（重入安全）。 */
	void MatchEffectRoutes(const FGameplayEffectSpec& Spec);

	/** 按 GE 句柄清理效果路由条目（O(N)，N 为规则数）。 */
	void UnregisterEffectRoutesByGEHandle(FActiveGameplayEffectHandle GEHandle);

	/** 按表内是否存在 bListenForPeriodicEffects 规则，挂载/解绑周期执行委托。 */
	void RefreshPeriodicDelegate();

	/** 单条规则的条件求值（对齐引擎六组过滤顺序）。 */
	bool RouteMatches(const FAssemblyEffectRoute& Route, const FGameplayEffectSpec& Spec, const FGameplayTagContainer& AllAssetTags, const FGameplayTagContainer& AllGrantedTags) const;

	/**
	 * 单条派发：把 TriggerTag + Modifiers 注入链上下文后发给 EventTarget。
	 * Event 路由与效果路由共用，保证两条路径的注入语义一致。
	 */
	void DispatchRoutedEvent(
		FGameplayTag TriggerTag,
		const TMap<FGameplayTag, float>& Modifiers,
		AActor* EventTarget,
		const FGameplayEventData& InPayload);

	/** 按 GEHandle 清理两条路由表（Event 路由按 handle RemoveAll）。 */
	void UnregisterByGEHandle(FActiveGameplayEffectHandle GEHandle);

	void DispatchEvent(FGameplayTag EventTag, const FGameplayEventData& Payload);
	UAbilitySystemComponent* GetASC() const;

	/**
	 * 事件路由规则表（无 key，遍历求值）—— 与 EffectRouteTable **同构**。
	 *
	 * 2026-10-03 由 `TMap<ListenTag, TArray<Spec>>` 改为数组。依据：按**调用频率**评估后，
	 * 效果路由（GE 应用，含 periodic 每 tick 触发）才是热点，Event 路由是离散低频；
	 * 且单次匹配成本不对等（tag 相等比较 ≈ FName 比较 vs 四组 RequirementsMet）。
	 * 数组化额外收益：派发顺序变为**确定**（= 注册序）—— TMap 迭代顺序在 UE 中不保证。
	 */
	TArray<FAssemblyTriggerSpec> TriggerTable;

	/** 效果路由规则表（无 key，遍历求值）。 */
	TArray<FAssemblyEffectRouteSpec> EffectRouteTable;

	// 注：不做 GE 类级防递归硬限制 —— 概率性触发（如"命中时 X% 概率再次触发同类效果"）
	// 等场景下，同名 GE 的递归是合法语义，硬限制会挡掉它们。防环靠配置纪律 +
	// MaxEventsPerFrame / TryConsumeEventSlot 的事件预算兜底；需要显式链深限制时用
	// FAssemblyChainContext::ChainDepth。

	// 注：原先的 GEHandleIndex / FTriggerLocation 反查索引已随容器数组化一并删除 ——
	// 它们存在的唯一理由是"从 TMap 按 ListenTag 反查再删"，数组化后按 handle RemoveAll 即可。

	/** 派发委托：每个 ListenTag 一条委托句柄。 */
	TMap<FGameplayTag, FDelegateHandle> ActiveDelegates;

	/** OnActiveGameplayEffectAddedDelegateToSelf 句柄，用于 EndAbility 时解绑。 */
	FDelegateHandle GEAddedDelegateHandle;

	/** OnGameplayEffectAppliedDelegateToSelf 句柄（Self 视角匹配，含 Instant GE）。 */
	FDelegateHandle GEAppliedToSelfDelegateHandle;

	/** OnGameplayEffectAppliedDelegateToTarget 句柄（Target 视角匹配，含 Instant GE）。 */
	FDelegateHandle GEAppliedToTargetDelegateHandle;

	/** OnPeriodicGameplayEffectExecuteDelegateOnSelf 句柄（按需挂载，Self 视角）。 */
	FDelegateHandle PeriodicExecuteDelegateHandle;

	/** OnPeriodicGameplayEffectExecuteDelegateOnTarget 句柄（按需挂载，Target 视角）。 */
	FDelegateHandle PeriodicExecuteOnTargetDelegateHandle;

	/** 已绑定的 ActiveGE 移除回调句柄（按 GEHandle 索引，EndAbility 时统一解绑）。 */
	TMap<FActiveGameplayEffectHandle, FDelegateHandle> GERemovedHandles;

	int32 FrameEventCount = 0;
	uint64 LastFrameNumber = 0;
};
