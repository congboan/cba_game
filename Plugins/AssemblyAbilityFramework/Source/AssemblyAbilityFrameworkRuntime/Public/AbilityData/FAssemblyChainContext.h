#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "FAssemblyChainContext.generated.h"

struct FGameplayEventData;

/**
 * 链事件上下文 — 通过 FGameplayEventData 的事件载荷通道传递。
 *
 * 与 FGameplayEventData::OptionalObject 不同，链上下文是值语义的，可在链中直接
 * 读写累积，无需 NewObject 或 CloneForChild。
 *
 * 典型流程：
 *   1. 链上第一个技能创建 FAssemblyChainContext{Depth=1, RootId=...}
 *   2. 经 WriteToEventData 写入 FGameplayEventData
 *   3. HandleGameplayEvent → 下一跳技能从 ReadFromEventData 读取
 *   4. 下一跳修改 ChainDepth/DamageModifiers → 继续传递
 *
 * 写入载体按引擎版本适配（5.9+ InstancedEventData / <5.9 TargetData 通道），
 * 调用方不必感知差异。见 FAssemblyChainTargetData.h 的 AAF_HAS_INSTANCED_EVENT_DATA。
 */
USTRUCT(BlueprintType)
struct ASSEMBLYABILITYFRAMEWORKRUNTIME_API FAssemblyChainContext
{
	GENERATED_BODY()

	/** 当前链深度（根 = 0，每次跳转 +1）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Chain")
	int32 ChainDepth = 0;

	/** 此链的根事件唯一 ID。 */
	UPROPERTY(BlueprintReadWrite, Category = "Chain")
	FGuid RootEventId;

	/** 发起此事件链的 Actor。 */
	UPROPERTY(BlueprintReadWrite, Category = "Chain")
	TWeakObjectPtr<AActor> InstigatorActor;

	/** 整条链中累积的伤害修正映射（Tag → 倍率）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Chain")
	TMap<FGameplayTag, float> DamageModifiers;

	// ── 事件载荷读写（发送侧 / 接收侧统一入口）────────

	/** 把链上下文写入事件数据（按引擎版本选择载体）。发送侧调用。 */
	static void WriteToEventData(FGameplayEventData& EventData, const FAssemblyChainContext& Ctx);

	/** 从事件数据读取链上下文（无则返回 nullptr）。接收侧调用。 */
	static const FAssemblyChainContext* ReadFromEventData(const FGameplayEventData& EventData);

	/** 取事件数据中的目标 Actor（跳过链上下文载体）。 */
	static void CollectTargetActors(const FGameplayEventData& EventData, TArray<AActor*>& OutActors);
};
