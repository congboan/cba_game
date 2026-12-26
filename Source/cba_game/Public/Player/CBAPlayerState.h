// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "ModularPlayerState.h"
#include "CBAPlayerState.generated.h"

class UAbilitySystemComponent;
class UCBAAbilitySystemComponent;
class UExperienceDefinition;
class UExperiencePawnData;

/**
 * 玩家状态，结构对齐 Lyra 的 ALyraPlayerState（去掉队伍/回放相关部分）。
 *
 * 承担三件事：
 *  1. 持有 ASC —— Pawn 会随死亡/换人销毁，ASC 上的能力与属性必须跨 Pawn 存活
 *  2. 持有 PawnData 并复制 —— **它是 PawnData 的真相源**，GameMode 通过
 *     GetPawnDataForController 从这里取，Pawn 只是通过 PawnExtensionComponent 转发
 *  3. 监听 Experience 加载，把 Experience 的 DefaultPawnData 落到自己身上
 *
 * 刻意省略（相对于 Lyra）：
 *  - HealthSet / CombatSet：属性数值方案未定（AAF 与独立 AttributeSet 未决）
 *  - TeamID / SquadID / StatTags：项目无队伍系统
 *  - 回放相关（ReplicatedViewRotation / RecorderPlayerState）
 */
UCLASS(Blueprintable)
class CBA_GAME_API ACBAPlayerState : public AModularPlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ACBAPlayerState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~ Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~ End IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category = "CBA|Ability")
	UCBAAbilitySystemComponent* GetCBAAbilitySystemComponent() const { return AbilitySystemComponent; }

	/** 与 Lyra 的 GetPawnData<T>() 对位 */
	template <class T>
	const T* GetPawnData() const { return Cast<T>(PawnData); }

	/** 由 Experience 加载回调调用；已存在时忽略，保证单次写入 */
	void SetPawnData(const UExperiencePawnData* InPawnData);

	//~ Begin AActor interface
	virtual void PostInitializeComponents() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//~ End AActor interface

protected:
	UFUNCTION()
	void OnRep_PawnData();

	/** Experience 加载完成：把 DefaultPawnData 落到 PlayerState */
	void OnExperienceLoaded(const UExperienceDefinition* Experience);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Ability")
	TObjectPtr<UCBAAbilitySystemComponent> AbilitySystemComponent;

	/** PawnData 真相源；复制给客户端，Pawn 侧只读 */
	UPROPERTY(ReplicatedUsing = OnRep_PawnData)
	TObjectPtr<const UExperiencePawnData> PawnData;
};
