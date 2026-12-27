// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CBASelectionComponent.generated.h"

class AActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FCBAOnSelectionChanged, const TArray<AActor*>&, SelectedUnits);

/**
 * 选中名单组件（挂在 ACBACommandPawn 上）。
 *
 * 纯客户端本地状态，不复制：
 *   - 持有玩家当前选中的可命令单位（GA_Select_AS 写入；后续技能目标 GA / 建造模式 GA / UI 读取）；
 *   - OnSelectionChanged 供 UI（选中面板 / 高亮 / 指令卡）绑定；
 *   - PruneInvalidUnits 剔除已被销毁的单位引用。
 *
 * 服务器不维护「选中」：命令由客户端把单位列表放进 TargetData 上行（CallServerSetReplicatedTargetData），
 * 服务器只按命令载荷校验并执行。
 *
 * 挂在 CommandPawn 上 → 换 Pawn 时随 Pawn 销毁，选中清空（可接受）。
 */
UCLASS(ClassGroup = (CBA), meta = (BlueprintSpawnableComponent))
class CBA_GAME_API UCBASelectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCBASelectionComponent();

	/** 当前选中单位（返回值副本；可能含失效引用，必要时先 PruneInvalidUnits） */
	UFUNCTION(BlueprintPure, Category = "CBA|Selection")
	TArray<AActor*> GetSelectedUnits() const;

	/** 整表写入（过滤 null / 重复 / 已失效）；有变化才广播 OnSelectionChanged */
	UFUNCTION(BlueprintCallable, Category = "CBA|Selection")
	void SetSelectedUnits(const TArray<AActor*>& InUnits);

	/** 清空（有变化才广播） */
	UFUNCTION(BlueprintCallable, Category = "CBA|Selection")
	void ClearSelection();

	/** 剔除已失效（销毁/待销毁）的单位，返回剔除数量；有剔除才广播 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Selection")
	int32 PruneInvalidUnits();

	/** 选中名单变化（仅本机客户端触发） */
	UPROPERTY(BlueprintAssignable, Category = "CBA|Selection")
	FCBAOnSelectionChanged OnSelectionChanged;

private:
	bool HasSameUnits(const TArray<TObjectPtr<AActor>>& InUnits) const;

	/** 本地选中名单（不复制） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SelectedUnits;
};
