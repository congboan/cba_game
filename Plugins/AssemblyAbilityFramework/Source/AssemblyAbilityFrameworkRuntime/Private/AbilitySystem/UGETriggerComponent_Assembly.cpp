#include "AbilitySystem/UGETriggerComponent_Assembly.h"

UGETriggerComponent_Assembly::UGETriggerComponent_Assembly()
{
}

#if WITH_EDITOR
EDataValidationResult UGETriggerComponent_Assembly::IsDataValid(FDataValidationContext& Context) const
{
	// 先取基类结果：GameplayEffectComponent 默认实现校验"同类组件唯一"。
	EDataValidationResult Result = Super::IsDataValid(Context);

	for (int32 Index = 0; Index < StaticEffectRoutes.Num(); ++Index)
	{
		const FAssemblyEffectRoute& Route = StaticEffectRoutes[Index];

		// 条件全空 = 等价于「任何 GE 生效都触发」，视为配置错误
		// （与 spec 验收标准一致：判为 Invalid 而非仅告警）。
		const bool bHasAnyCondition =
			(Route.SourceActorClass != nullptr)
			|| !Route.SourceTagRequirements.IsEmpty()
			|| !Route.TargetTagRequirements.IsEmpty()
			|| !Route.AssetTagRequirements.IsEmpty()
			|| !Route.GrantedTagRequirements.IsEmpty();

		if (!bHasAnyCondition)
		{
			Context.AddError(FText::FromString(FString::Printf(
				TEXT("EffectRoute[%d] 的条件全空（类过滤与四组 tag 条件均未配置）：等价于「任何 GE 生效都触发」，请至少配置一组条件。"),
				Index)));

			Result = EDataValidationResult::Invalid;
		}

		if (!Route.TriggerTag.IsValid())
		{
			Context.AddError(FText::FromString(FString::Printf(
				TEXT("EffectRoute[%d] 的 TriggerTag 为空，命中后无派发目标。"),
				Index)));

			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif
