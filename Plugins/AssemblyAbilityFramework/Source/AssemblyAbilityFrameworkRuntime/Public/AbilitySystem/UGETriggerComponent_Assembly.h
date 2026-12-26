#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectComponent.h"
#include "AbilityData/FAssemblyAbilityTrigger.h"
#include "AbilityData/FAssemblyEffectRoute.h"
#if WITH_EDITOR
	#include "Misc/DataValidation.h"
#endif
#include "UGETriggerComponent_Assembly.generated.h"

struct FActiveGameplayEffect;
struct FActiveGameplayEffectsContainer;

/**
 * GE Component — 让 GameplayEffect 资产侧静态配置一批 Triggers。
 *
 * 单一职责：
 *   在 GE 资产上配置 StaticTriggers（编辑器）。EventRouter 在 GE 添加时
 *   从 Spec.Def 上 FindComponent 直读本组件的 StaticTriggers 注册到 TriggerTable。
 *
 * Component 不知道 EventRouter / TriggerTable 的存在；
 * EventRouter 自驱动监听 ASC 上的 ActiveGE 添加事件，直读本组件。
 *
 * 数据流：
 *   1. GE 资产配置 StaticTriggers
 *   2. GE 应用 → ASC OnActiveGameplayEffectAddedDelegateToSelf →
 *      EventRouter.OnAnyGEAdded 从 Spec.Def 上 FindComponent 读本组件 StaticTriggers
 *   3. Router 注册 Triggers → GE 移除 → EventRouter 反查索引清理
 *
 * 注意：本组件是纯静态配置容器 — 不读写 EffectContext、不做任何运行时注入、
 * 不发 GameplayEvent。属于主框架（editor-first）。
 *
 * 两类规则共用本组件作为声明载体：
 *   - StaticTriggers：Event → Event（监听 ListenTag 的 GameplayEvent）
 *   - StaticEffectRoutes：GE → Event（监听 GE 被应用 / 周期执行）
 */
UCLASS(BlueprintType, EditInlineNew, DisplayName = "Assembly Trigger Component")
class ASSEMBLYABILITYFRAMEWORKRUNTIME_API UGETriggerComponent_Assembly : public UGameplayEffectComponent
{
	GENERATED_BODY()

public:
	UGETriggerComponent_Assembly();

	/** 静态触发器列表 — 编辑器在 GE 资产上配置。所有 Apply 实例都会注册。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AssemblyTriggers")
	TArray<FAssemblyAbilityTrigger> StaticTriggers;

	/**
	 * 效果路由规则列表 — 事件驱动路由之外的第二类规则：监听 GE 被应用 / 周期执行。
	 *
	 * 与 StaticTriggers 共享本组件所属 GE 实例的存续期：GE 授予即注册，移除即清理。
	 * 注意本组件所属的 GE 必须是 Duration / Infinite —— 载体 GE 自身走
	 * OnActiveGameplayEffectAddedDelegateToSelf 才会被 Router 读到，而该委托只对
	 * duration based GE 触发（Instant GE 不触发）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AssemblyTriggers")
	TArray<FAssemblyEffectRoute> StaticEffectRoutes;

#if WITH_EDITOR
	/** 校验：效果路由的条件不可全空（全空等价于「任何 GE 生效都触发」）。 */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
