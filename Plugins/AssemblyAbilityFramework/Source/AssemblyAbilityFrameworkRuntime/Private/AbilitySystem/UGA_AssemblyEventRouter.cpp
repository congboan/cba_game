#include "AbilitySystem/UGA_AssemblyEventRouter.h"
#include "AbilitySystem/UGETriggerComponent_Assembly.h"
#include "AbilityData/FAssemblyChainContext.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AssemblyAbilityFrameworkLog.h"
#include "GameplayEffect.h"

UGA_AssemblyEventRouter::UGA_AssemblyEventRouter()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

UGA_AssemblyEventRouter* UGA_AssemblyEventRouter::EnsureOnASC(UAbilitySystemComponent* ASC)
{
	if (!ASC)
	{
		return nullptr;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->IsA<UGA_AssemblyEventRouter>())
		{
			return Cast<UGA_AssemblyEventRouter>(Spec.GetPrimaryInstance());
		}
	}

	FGameplayAbilitySpec RouterSpec(UGA_AssemblyEventRouter::StaticClass(), 1);
	FGameplayAbilitySpecHandle RouterHandle = ASC->GiveAbility(RouterSpec);

	const bool bActivated = ASC->TryActivateAbility(RouterHandle);

	UGA_AssemblyEventRouter* Router = nullptr;
	if (bActivated)
	{
		FGameplayAbilitySpec* GrantedSpec = ASC->FindAbilitySpecFromHandle(RouterHandle);
		Router = GrantedSpec
			? Cast<UGA_AssemblyEventRouter>(GrantedSpec->GetPrimaryInstance())
			: nullptr;
	}

	if (!Router)
	{
		UE_LOG(LogAssemblyAbility, Error,
			TEXT("[AssemblyAbility] EventRouter activation failed (ASC: %s, Handle: %s)."),
			*GetNameSafe(ASC->GetOwner()), *RouterHandle.ToString());
	}

	return Router;
}

// ── ActivateAbility — 监听 ASC 上所有 ActiveGE 的添加 + 历史补扫 ──

void UGA_AssemblyEventRouter::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

	// ① 载体注册路径：挂在 OnActiveGameplayEffectAddedDelegateToSelf 上。
	//    该委托只对 duration based GE 触发（Instant 不触发），载体"必须持续"由委托语义保证。
	GEAddedDelegateHandle = ASC->OnActiveGameplayEffectAddedDelegateToSelf.AddUObject(
		this, &UGA_AssemblyEventRouter::OnAnyGEAdded);

	// ② 效果路由匹配路径（Self 视角）：该委托含 Instant GE。
	GEAppliedToSelfDelegateHandle = ASC->OnGameplayEffectAppliedDelegateToSelf.AddUObject(
		this, &UGA_AssemblyEventRouter::OnAnyGEApplied);

	// ③ 效果路由匹配路径（Target 视角）：我施加给他人。
	GEAppliedToTargetDelegateHandle = ASC->OnGameplayEffectAppliedDelegateToTarget.AddUObject(
		this, &UGA_AssemblyEventRouter::OnAnyGEAppliedToTarget);

	// 历史补扫：EventRouter 可能后于其它 GA 激活，把 ASC 上已存在的 ActiveGE 全扫一遍
	{
		FGameplayEffectQuery Query;
		TArray<FActiveGameplayEffectHandle> ExistingHandles = ASC->GetActiveEffects(Query);
		for (const FActiveGameplayEffectHandle& ExistingHandle : ExistingHandles)
		{
			const FActiveGameplayEffect* ActiveGE = ASC->GetActiveGameplayEffect(ExistingHandle);
			if (ActiveGE)
			{
				RegisterTriggersFromActiveGE(ASC, ActiveGE->Spec, ExistingHandle);
			}
		}
	}

	UE_LOG(LogAssemblyAbility, Log, TEXT("EventRouter activated for %s (TriggerTable=%d, EffectRouteTable=%d after backfill)."),
		*GetNameSafe(ASC->GetOwner()), TriggerTable.Num(), EffectRouteTable.Num());
}

// ── EndAbility — 清理所有委托 + 两条路由表 ──────

void UGA_AssemblyEventRouter::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UAbilitySystemComponent* ASC = GetASC();
	if (ASC)
	{
		if (GEAddedDelegateHandle.IsValid())
		{
			ASC->OnActiveGameplayEffectAddedDelegateToSelf.Remove(GEAddedDelegateHandle);
		}
		if (GEAppliedToSelfDelegateHandle.IsValid())
		{
			ASC->OnGameplayEffectAppliedDelegateToSelf.Remove(GEAppliedToSelfDelegateHandle);
		}
		if (GEAppliedToTargetDelegateHandle.IsValid())
		{
			ASC->OnGameplayEffectAppliedDelegateToTarget.Remove(GEAppliedToTargetDelegateHandle);
		}
		if (PeriodicExecuteDelegateHandle.IsValid())
		{
			ASC->OnPeriodicGameplayEffectExecuteDelegateOnSelf.Remove(PeriodicExecuteDelegateHandle);
		}
		if (PeriodicExecuteOnTargetDelegateHandle.IsValid())
		{
			ASC->OnPeriodicGameplayEffectExecuteDelegateOnTarget.Remove(PeriodicExecuteOnTargetDelegateHandle);
		}

		for (const TPair<FGameplayTag, FDelegateHandle>& Pair : ActiveDelegates)
		{
			if (FGameplayEventMulticastDelegate* Delegate = ASC->GenericGameplayEventCallbacks.Find(Pair.Key))
			{
				Delegate->Remove(Pair.Value);
			}
		}
	}

	// 解绑已绑到各 ActiveGE EventSet 上的移除回调
	if (ASC)
	{
		for (const TPair<FActiveGameplayEffectHandle, FDelegateHandle>& Pair : GERemovedHandles)
		{
			if (const FActiveGameplayEffect* ActiveGE = ASC->GetActiveGameplayEffect(Pair.Key))
			{
				const_cast<FActiveGameplayEffect*>(ActiveGE)->EventSet.OnEffectRemoved.Remove(Pair.Value);
			}
		}
	}
	GERemovedHandles.Empty();

	GEAddedDelegateHandle.Reset();
	GEAppliedToSelfDelegateHandle.Reset();
	GEAppliedToTargetDelegateHandle.Reset();
	PeriodicExecuteDelegateHandle.Reset();
	PeriodicExecuteOnTargetDelegateHandle.Reset();
	ActiveDelegates.Empty();
	TriggerTable.Empty();
	EffectRouteTable.Empty();

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ── ASC 上任何 ActiveGE 添加时回调 ─────────────────

void UGA_AssemblyEventRouter::OnAnyGEAdded(
	UAbilitySystemComponent* OwningASC,
	const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle GEHandle)
{
	// 注册路径。本回调挂在 OnActiveGameplayEffectAddedDelegateToSelf 上，
	// 该委托只对 duration based GE 触发，Instant GE 不会到达这里。
	RegisterTriggersFromActiveGE(OwningASC, Spec, GEHandle);
}

// ── 效果路由匹配路径（Self / Target 两个视角）────────

void UGA_AssemblyEventRouter::OnAnyGEApplied(
	UAbilitySystemComponent* /*Source*/,
	const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle /*GEHandle*/)
{
	MatchEffectRoutes(Spec);
}

void UGA_AssemblyEventRouter::OnAnyGEAppliedToTarget(
	UAbilitySystemComponent* Target,
	const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle /*GEHandle*/)
{
	// 自施加时 Self 与 Target 两个委托都会广播
	// （AbilitySystemComponent.cpp:1196 / :1201），此处跳过以保证规则只求值一次。
	if (Target && Target == GetASC())
	{
		return;
	}

	MatchEffectRoutes(Spec);
}

// ── 核心：从 GE Spec 抽 Triggers 注册 ───────────────

void UGA_AssemblyEventRouter::RegisterTriggersFromActiveGE(
	UAbilitySystemComponent* OwningASC,
	const FGameplayEffectSpec& Spec,
	FActiveGameplayEffectHandle GEHandle)
{
	if (!OwningASC || !GEHandle.IsValid())
	{
		return;
	}

	// 从 GE 定义上的 UGETriggerComponent_Assembly 读取 StaticTriggers。
	// 主框架 editor-first 路径：Trigger 在效果资产（GE）上静态配置，
	// 不依赖运行时 EffectContext。GE 不挂该组件时零开销跳过。
	const UGameplayEffect* GEDef = Spec.Def;
	if (!GEDef)
	{
		return;
	}

	const UGETriggerComponent_Assembly* TriggerComp =
		GEDef->FindComponent<UGETriggerComponent_Assembly>();
	if (!TriggerComp)
	{
		return;
	}

	const bool bHasTriggers     = !TriggerComp->StaticTriggers.IsEmpty();
	const bool bHasEffectRoutes = !TriggerComp->StaticEffectRoutes.IsEmpty();
	if (!bHasTriggers && !bHasEffectRoutes)
	{
		return;
	}

	// 载体 GE 必须持续 —— 两类规则共享同一约束（瞬时移除无监听窗口）。
	if (GEDef->DurationPolicy == EGameplayEffectDurationType::Instant)
	{
		UE_LOG(LogAssemblyAbility, Warning,
			TEXT("EventRouter: 拒绝在 Instant GE 上注册规则（GE=%s, Triggers=%d, EffectRoutes=%d）。请改用 Duration/Infinite GE。"),
			*GetNameSafe(GEDef), TriggerComp->StaticTriggers.Num(), TriggerComp->StaticEffectRoutes.Num());
		return;
	}

	// 绑定 GE 移除回调（两类规则共用同一清理入口）。
	// 保存 DelegateHandle 以便 EndAbility 解绑 —— 否则同实例再次激活会对同一 EventSet
	// 重复绑定，GE 移除时 OnGERemoved 被多次触发。
	if (const FActiveGameplayEffect* ActiveGE = OwningASC->GetActiveGameplayEffect(GEHandle))
	{
		if (!GERemovedHandles.Contains(GEHandle))
		{
			FDelegateHandle RemovedHandle = const_cast<FActiveGameplayEffect*>(ActiveGE)->EventSet.OnEffectRemoved.AddUObject(
				this, &UGA_AssemblyEventRouter::OnGERemoved);
			GERemovedHandles.Add(GEHandle, RemovedHandle);
		}
	}

	// ① 效果路由条目注册
	if (bHasEffectRoutes)
	{
		for (const FAssemblyEffectRoute& Route : TriggerComp->StaticEffectRoutes)
		{
			if (!Route.TriggerTag.IsValid())
			{
				UE_LOG(LogAssemblyAbility, Warning,
					TEXT("EventRouter: 跳过 TriggerTag 为空的 EffectRoute（GE=%s）。"), *GetNameSafe(GEDef));
				continue;
			}

			FAssemblyEffectRouteSpec& Entry = EffectRouteTable.AddDefaulted_GetRef();
			Entry.Route      = Route;
			Entry.GEHandle   = GEHandle;
			Entry.bTriggered = false;
		}

		RefreshPeriodicDelegate();

		UE_LOG(LogAssemblyAbility, Verbose, TEXT("EventRouter: registered %d EffectRoute(s)（GE=%s）。"),
			TriggerComp->StaticEffectRoutes.Num(), *GetNameSafe(GEDef));
	}

	// ② 事件触发器注册
	if (!bHasTriggers)
	{
		return;
	}

	const TArray<FAssemblyAbilityTrigger>& Triggers = TriggerComp->StaticTriggers;
	for (const FAssemblyAbilityTrigger& Trigger : Triggers)
	{
		if (!Trigger.ListenTag.IsValid() || !Trigger.TriggerTag.IsValid())
		{
			UE_LOG(LogAssemblyAbility, Warning,
				TEXT("EventRouter: 跳过非法 Trigger (ListenTag=%s, TriggerTag=%s)."),
				*Trigger.ListenTag.ToString(), *Trigger.TriggerTag.ToString());
			continue;
		}

		// 与 EffectRouteTable 同构：直接追加，无 map 层
		FAssemblyTriggerSpec& Entry = TriggerTable.AddDefaulted_GetRef();
		Entry.Trigger  = Trigger;
		Entry.GEHandle = GEHandle;

		// 派发委托仍按 ListenTag 唯一绑定 —— ASC 的 event 回调本身就是 per-tag 的
		if (!ActiveDelegates.Contains(Trigger.ListenTag))
		{
			FGameplayEventMulticastDelegate& DispatchDelegate =
				OwningASC->GenericGameplayEventCallbacks.FindOrAdd(Trigger.ListenTag);
			FDelegateHandle Handle = DispatchDelegate.AddUObject(this, &UGA_AssemblyEventRouter::OnDispatchEvent);
			ActiveDelegates.Add(Trigger.ListenTag, Handle);
		}

		UE_LOG(LogAssemblyAbility, Verbose, TEXT("EventRouter: registered '%s' -> '%s' (GE=%s)."),
			*Trigger.ListenTag.ToString(), *Trigger.TriggerTag.ToString(), *GetNameSafe(Spec.Def));
	}
}

// ── GE 移除回调 — 按 GEHandle 反查索引清理 ─────────

void UGA_AssemblyEventRouter::OnGERemoved(const FGameplayEffectRemovalInfo& Info)
{
	if (!Info.ActiveEffect)
	{
		return;
	}
	UnregisterByGEHandle(Info.ActiveEffect->Handle);
}

void UGA_AssemblyEventRouter::UnregisterByGEHandle(FActiveGameplayEffectHandle GEHandle)
{
	if (!GEHandle.IsValid())
	{
		return;
	}

	// 效果路由条目清理
	UnregisterEffectRoutesByGEHandle(GEHandle);

	// GE 已自然移除，其 EventSet 回调记录同步回收（保持绑定/解绑配对，
	// 且让 EndAbility 的遍历规模与实际存活绑定一致）
	GERemovedHandles.Remove(GEHandle);

	// 收集受本 handle 影响的 ListenTag（用于判断是否该解绑派发委托）
	TSet<FGameplayTag> AffectedTags;
	for (const FAssemblyTriggerSpec& Entry : TriggerTable)
	{
		if (Entry.GEHandle == GEHandle)
		{
			AffectedTags.Add(Entry.Trigger.ListenTag);
		}
	}

	if (AffectedTags.IsEmpty())
	{
		return;
	}

	// 数组化后不再需要反查索引：按 handle 一次性删除
	TriggerTable.RemoveAll([GEHandle](const FAssemblyTriggerSpec& Entry)
	{
		return Entry.GEHandle == GEHandle;
	});

	// 某个 ListenTag 下已无任何规则时，解绑它的派发委托
	UAbilitySystemComponent* ASC = GetASC();
	for (const FGameplayTag& ListenTag : AffectedTags)
	{
		const bool bStillUsed = TriggerTable.ContainsByPredicate(
			[&ListenTag](const FAssemblyTriggerSpec& Entry)
			{
				return Entry.Trigger.ListenTag == ListenTag;
			});

		if (bStillUsed)
		{
			continue;
		}

		if (ASC)
		{
			if (FDelegateHandle* DelHandle = ActiveDelegates.Find(ListenTag))
			{
				if (FGameplayEventMulticastDelegate* Delegate = ASC->GenericGameplayEventCallbacks.Find(ListenTag))
				{
					Delegate->Remove(*DelHandle);
				}
			}
		}
		ActiveDelegates.Remove(ListenTag);
	}
}

// ── 效果路由：条件求值 + 命中派发 ──────────────────

void UGA_AssemblyEventRouter::MatchEffectRoutes(const FGameplayEffectSpec& Spec)
{
	if (EffectRouteTable.IsEmpty())
	{
		return;
	}

	UAbilitySystemComponent* ASC = GetASC();
	const UGameplayEffect* GEDef = Spec.Def;
	if (!ASC || !GEDef)
	{
		return;
	}

	// 角色互斥：路由载体 GE 不作为效果路由的触发源（同时保证载体不自指）。
	if (GEDef->FindComponent<UGETriggerComponent_Assembly>())
	{
		return;
	}

	// 两个 tag 容器只算一次，供全部规则复用
	FGameplayTagContainer AllAssetTags;
	FGameplayTagContainer AllGrantedTags;
	Spec.GetAllAssetTags(AllAssetTags);
	Spec.GetAllGrantedTags(AllGrantedTags);

	// 先解析派发目标：取不到则整体放弃，避免白白消耗 bTriggerOnce 的触发机会。
	AActor* EventTarget = ASC->GetAvatarActor();
	if (!EventTarget)
	{
		EventTarget = ASC->GetOwnerActor();
	}
	if (!EventTarget)
	{
		return;
	}

	// 求值阶段只收集命中规则的**拷贝**：派发会触发新 GE 并重入本函数，
	// 重入时可能向 EffectRouteTable 追加条目导致数组重分配，直接遍历会失效。
	TArray<FAssemblyEffectRoute> HitRoutes;
	for (FAssemblyEffectRouteSpec& Entry : EffectRouteTable)
	{
		if (Entry.bTriggered)
		{
			continue;
		}

		if (!RouteMatches(Entry.Route, Spec, AllAssetTags, AllGrantedTags))
		{
			continue;
		}

		HitRoutes.Add(Entry.Route);

		if (Entry.Route.bTriggerOnce)
		{
			Entry.bTriggered = true;
		}
	}

	if (HitRoutes.IsEmpty())
	{
		return;
	}

	// 派发阶段：逐条派发。
	// 不做 GE 类级防递归 —— 概率性触发等场景下同名 GE 的递归是合法语义；
	// 兜底由 TryConsumeEventSlot 的帧事件预算提供。
	for (const FAssemblyEffectRoute& Route : HitRoutes)
	{
		if (!TryConsumeEventSlot())
		{
			break;
		}

		// Router 只负责命中与派发：事件固定发往本 ASC 的 Avatar，
		// 被谁消费、效果施加给谁由响应事件的 GA 决定。
		FGameplayEventData Payload;
		Payload.EventTag   = Route.TriggerTag;
		Payload.Instigator = EventTarget;
		Payload.Target     = EventTarget;

		DispatchRoutedEvent(Route.TriggerTag, Route.Modifiers, EventTarget, Payload);
	}
}

void UGA_AssemblyEventRouter::UnregisterEffectRoutesByGEHandle(FActiveGameplayEffectHandle GEHandle)
{
	const int32 NumRemoved = EffectRouteTable.RemoveAll(
		[GEHandle](const FAssemblyEffectRouteSpec& Entry)
		{
			return Entry.GEHandle == GEHandle;
		});

	if (NumRemoved > 0)
	{
		RefreshPeriodicDelegate();
	}
}

void UGA_AssemblyEventRouter::RefreshPeriodicDelegate()
{
	UAbilitySystemComponent* ASC = GetASC();
	if (!ASC)
	{
		return;
	}

	bool bNeedsPeriodic = false;
	for (const FAssemblyEffectRouteSpec& Entry : EffectRouteTable)
	{
		if (Entry.Route.bListenForPeriodicEffects)
		{
			bNeedsPeriodic = true;
			break;
		}
	}

	// 按需挂载：无周期规则时不挂，避免无谓回调。
	// Self / Target 两个视角都要挂 —— 周期广播成对发生（GameplayEffect.cpp:4726 打给 Owner、
	// :4729 打给 SourceASC），只挂 Self 会漏掉"我施加给他人的周期效果"。
	if (bNeedsPeriodic)
	{
		if (!PeriodicExecuteDelegateHandle.IsValid())
		{
			PeriodicExecuteDelegateHandle = ASC->OnPeriodicGameplayEffectExecuteDelegateOnSelf.AddUObject(
				this, &UGA_AssemblyEventRouter::OnAnyGEApplied);
		}
		if (!PeriodicExecuteOnTargetDelegateHandle.IsValid())
		{
			PeriodicExecuteOnTargetDelegateHandle = ASC->OnPeriodicGameplayEffectExecuteDelegateOnTarget.AddUObject(
				this, &UGA_AssemblyEventRouter::OnAnyGEAppliedToTarget);
		}
	}
	else
	{
		if (PeriodicExecuteDelegateHandle.IsValid())
		{
			ASC->OnPeriodicGameplayEffectExecuteDelegateOnSelf.Remove(PeriodicExecuteDelegateHandle);
			PeriodicExecuteDelegateHandle.Reset();
		}
		if (PeriodicExecuteOnTargetDelegateHandle.IsValid())
		{
			ASC->OnPeriodicGameplayEffectExecuteDelegateOnTarget.Remove(PeriodicExecuteOnTargetDelegateHandle);
			PeriodicExecuteOnTargetDelegateHandle.Reset();
		}
	}
}

bool UGA_AssemblyEventRouter::RouteMatches(
	const FAssemblyEffectRoute& Route,
	const FGameplayEffectSpec& Spec,
	const FGameplayTagContainer& AllAssetTags,
	const FGameplayTagContainer& AllGrantedTags) const
{
	// 条件求值顺序对齐引擎 AbilityTask_WaitGameplayEffectApplied.cpp:23-107。
	// 源 Actor 取 Instigator —— 与引擎以 Source ASC 的 Avatar 过滤语义一致；
	// 引擎的 Filter 参数不参与资产配置，故以可序列化的类过滤替代
	// （见 FAssemblyEffectRoute::SourceActorClass 注释）。
	AActor* SourceActor = Spec.GetContext().GetInstigator();
	if (Route.SourceActorClass && (!SourceActor || !SourceActor->IsA(Route.SourceActorClass)))
	{
		return false;
	}

	if (!Route.SourceTagRequirements.RequirementsMet(*Spec.CapturedSourceTags.GetAggregatedTags()))
	{
		return false;
	}

	if (!Route.TargetTagRequirements.RequirementsMet(*Spec.CapturedTargetTags.GetAggregatedTags()))
	{
		return false;
	}

	if (!Route.AssetTagRequirements.RequirementsMet(AllAssetTags))
	{
		return false;
	}

	if (!Route.GrantedTagRequirements.RequirementsMet(AllGrantedTags))
	{
		return false;
	}

	return true;
}

void UGA_AssemblyEventRouter::DispatchRoutedEvent(
	FGameplayTag TriggerTag,
	const TMap<FGameplayTag, float>& Modifiers,
	AActor* EventTarget,
	const FGameplayEventData& InPayload)
{
	if (!TriggerTag.IsValid() || !EventTarget)
	{
		return;
	}

	FGameplayEventData RoutedPayload = InPayload;
	RoutedPayload.EventTag = TriggerTag;

	// 注入 Modifiers 到链上下文。
	// 经 FAssemblyChainContext 静态助手读写：5.9+ 落 InstancedEventData、<5.9 落 TargetData 通道，
	// 使用者无需感知版本差异，也避免直接访问 InstancedEventData 造成跨版本编译破口。
	if (!Modifiers.IsEmpty())
	{
		FAssemblyChainContext Ctx;
		if (const FAssemblyChainContext* ExistingCtx = FAssemblyChainContext::ReadFromEventData(RoutedPayload))
		{
			Ctx = *ExistingCtx;
		}

		for (const auto& [Tag, Value] : Modifiers)
		{
			if (Tag.IsValid())
			{
				Ctx.DamageModifiers.Add(Tag, Value);
			}
		}

		FAssemblyChainContext::WriteToEventData(RoutedPayload, Ctx);
	}

	UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(EventTarget, TriggerTag, RoutedPayload);
}

// ── 派发路径：监听 ListenTag 的 GameplayEvent ──────

void UGA_AssemblyEventRouter::OnDispatchEvent(const FGameplayEventData* Payload)
{
	if (!Payload)
	{
		return;
	}

	if (!TryConsumeEventSlot())
	{
		return;
	}

	DispatchEvent(Payload->EventTag, *Payload);
}

void UGA_AssemblyEventRouter::DispatchEvent(FGameplayTag EventTag, const FGameplayEventData& Payload)
{
	UAbilitySystemComponent* ASC = GetASC();
	if (!ASC)
	{
		return;
	}

	// 快照命中条目：派发会重入（响应方可能触发新的 GE / 事件）并可能改动本表
	TArray<FAssemblyTriggerSpec> EntriesCopy;
	for (const FAssemblyTriggerSpec& Entry : TriggerTable)
	{
		if (Entry.Trigger.ListenTag == EventTag)
		{
			EntriesCopy.Add(Entry);
		}
	}

	// 派发目标在循环外解析一次 —— 与 MatchEffectRoutes 的写法保持一致；
	// 取不到则整体放弃（原实现是每条各取一次，结果等价但不必要）
	AActor* EventTarget = ASC->GetAvatarActor();
	if (!EventTarget)
	{
		EventTarget = ASC->GetOwnerActor();
	}
	if (!EventTarget)
	{
		return;
	}

	int32 DispatchCount = 0;
	for (const FAssemblyTriggerSpec& Entry : EntriesCopy)
	{
		if (MaxFanOutCount > 0 && DispatchCount >= MaxFanOutCount)
		{
			UE_LOG(LogAssemblyAbility, Warning, TEXT("Event '%s' reached fan-out limit %d."), *EventTag.ToString(), MaxFanOutCount);
			break;
		}

		DispatchRoutedEvent(Entry.Trigger.TriggerTag, Entry.Trigger.Modifiers, EventTarget, Payload);
		++DispatchCount;
		UE_LOG(LogAssemblyAbility, Verbose, TEXT("Routed event '%s' as '%s'."), *EventTag.ToString(), *Entry.Trigger.TriggerTag.ToString());
	}
}

// ── 调试与限频 ──────────────────────────────────

void UGA_AssemblyEventRouter::DebugDumpTable() const
{
	UE_LOG(LogAssemblyAbility, Log, TEXT("EventRouter: TriggerTable=%d, EffectRouteTable=%d."),
		TriggerTable.Num(), EffectRouteTable.Num());

	for (const FAssemblyTriggerSpec& Entry : TriggerTable)
	{
		UE_LOG(LogAssemblyAbility, Log, TEXT("  [Event]  %s -> %s (GE: %s)"),
			*Entry.Trigger.ListenTag.ToString(), *Entry.Trigger.TriggerTag.ToString(),
			Entry.GEHandle.IsValid() ? TEXT("valid") : TEXT("invalid"));
	}

	for (const FAssemblyEffectRouteSpec& Entry : EffectRouteTable)
	{
		UE_LOG(LogAssemblyAbility, Log, TEXT("  [Effect] -> %s (bTriggered: %s)"),
			*Entry.Route.TriggerTag.ToString(), Entry.bTriggered ? TEXT("true") : TEXT("false"));
	}
}

bool UGA_AssemblyEventRouter::TryConsumeEventSlot()
{
	if (MaxEventsPerFrame <= 0)
	{
		return true;
	}

	const uint64 CurrentFrame = GFrameCounter;
	if (CurrentFrame != LastFrameNumber)
	{
		FrameEventCount = 0;
		LastFrameNumber = CurrentFrame;
	}

	if (FrameEventCount >= MaxEventsPerFrame)
	{
		UE_LOG(LogAssemblyAbility, Warning, TEXT("Per-frame event limit reached: %d."), MaxEventsPerFrame);
		return false;
	}

	++FrameEventCount;
	return true;
}

UAbilitySystemComponent* UGA_AssemblyEventRouter::GetASC() const
{
	return GetActorInfo().AbilitySystemComponent.Get();
}
