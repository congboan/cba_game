// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "CBACommandTypes.generated.h"

/**
 * 上下文命令载荷（Command.Context 事件的 FGameplayEventData.TargetData 唯一元素）。
 *
 * 只携带「右键点到了什么 + 命令发给谁」这一纯数据：世界落点 + 悬停目标 Actor（点到地面时为空）
 * + 目标单位列表（客户端选中名单，随命令上行）。不携带任何行为语义（移动 / 攻击 / 采集）——
 * 行为由单位自己的 StateTree 按目标类型与自身能力决定。
 *
 * 两处用途：
 *   - 本地事件（Command.Context）与 StateTree 事件 payload；
 *   - 跨网（GAS TargetData RPC：CallServerSetReplicatedTargetData）—— 需要 NetSerialize
 *     （FGameplayAbilityTargetDataHandle::NetSerialize 要求 STRUCT_NetSerializeNative，同 Lyra
 *     FLyraGameplayAbilityTargetData_SingleTargetHit）。
 */
USTRUCT(BlueprintType)
struct FCBACommandTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	/** 世界空间命中落点（俯视平面上的点；单位侧移动任务写这里） */
	UPROPERTY(BlueprintReadWrite, Category = "CBA|Command")
	FVector Location = FVector::ZeroVector;

	/** 光标悬停到的目标 Actor（可空）；单位 StateTree 据此区分点地 / 点单位 / 点建筑 */
	UPROPERTY(BlueprintReadWrite, Category = "CBA|Command")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 命令接收单位列表（客户端选中名单随命令上行；服务器执行时以此为准并逐条校验） */
	UPROPERTY(BlueprintReadWrite, Category = "CBA|Command")
	TArray<TObjectPtr<AActor>> Units;

	//~ Begin FGameplayAbilityTargetData
	virtual TArray<TWeakObjectPtr<AActor>> GetActors() const override
	{
		TArray<TWeakObjectPtr<AActor>> Actors;
		if (TargetActor != nullptr)
		{
			Actors.Add(TargetActor);
		}
		return Actors;
	}

	virtual bool HasEndPoint() const override { return true; }
	virtual FVector GetEndPoint() const override { return Location; }

	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FCBACommandTargetData::StaticStruct();
	}

	virtual FString ToString() const override
	{
		return FString::Printf(TEXT("FCBACommandTargetData(Location=%s, TargetActor=%s, Units=%d)"),
			*Location.ToString(), *GetNameSafe(TargetActor.Get()), Units.Num());
	}
	//~ End FGameplayAbilityTargetData

	/** TargetDataHandle 网络序列化（Location + TargetActor + Units） */
	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess);
};

template <>
struct TStructOpsTypeTraits<FCBACommandTargetData> : public TStructOpsTypeTraitsBase2<FCBACommandTargetData>
{
	enum
	{
		WithNetSerializer = true,
	};
};
