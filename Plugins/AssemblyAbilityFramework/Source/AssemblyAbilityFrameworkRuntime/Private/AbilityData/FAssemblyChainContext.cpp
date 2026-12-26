#include "AbilityData/FAssemblyChainContext.h"
#include "AbilityData/FAssemblyChainTargetData.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "StructUtils/InstancedStruct.h"

void FAssemblyChainContext::WriteToEventData(FGameplayEventData& EventData, const FAssemblyChainContext& Ctx)
{
#if AAF_HAS_INSTANCED_EVENT_DATA
	EventData.InstancedEventData = FInstancedStruct::Make(Ctx);
#else
	EventData.TargetData.Add(new FAssemblyChainTargetData(Ctx));
#endif
}

const FAssemblyChainContext* FAssemblyChainContext::ReadFromEventData(const FGameplayEventData& EventData)
{
#if AAF_HAS_INSTANCED_EVENT_DATA
	if (EventData.InstancedEventData.IsValid())
	{
		return EventData.InstancedEventData.GetPtr<FAssemblyChainContext>();
	}
	return nullptr;
#else
	const FAssemblyChainTargetData* TD = EventData.TargetData.FindFirst<FAssemblyChainTargetData>();
	return TD ? &TD->Context : nullptr;
#endif
}

void FAssemblyChainContext::CollectTargetActors(const FGameplayEventData& EventData, TArray<AActor*>& OutActors)
{
#if !AAF_HAS_INSTANCED_EVENT_DATA
	const UScriptStruct* ChainType = FAssemblyChainTargetData::StaticStruct();
#endif
	for (const TSharedPtr<FGameplayAbilityTargetData>& TD : EventData.TargetData.Data)
	{
		if (!TD.IsValid())
		{
			continue;
		}
#if !AAF_HAS_INSTANCED_EVENT_DATA
		// <5.9: skip chain-context carrier (not target data)
		if (TD->GetScriptStruct() && TD->GetScriptStruct()->IsChildOf(ChainType))
		{
			continue;
		}
#endif
		for (TWeakObjectPtr<AActor> Actor : TD->GetActors())
		{
			if (Actor.IsValid())
			{
				OutActors.AddUnique(Actor.Get());
			}
		}
	}
}
