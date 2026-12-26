// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "Experience/ExperiencePawnExtensionComponent.h"
#include "GameplayCueInterface.h"
#include "GameplayTagAssetInterface.h"
#include "ModularPawn.h"
#include "CBAPawnBase.generated.h"

class ACBAPlayerController;
class ACBAPlayerState;
class UCapsuleComponent;
class USkeletalMeshComponent;
struct FActorInitStateChangedParams;
struct FGameplayTag;

/**
 * 方案无关的 Pawn 基类。
 *
 * 承担三件事：
 *  1. Experience 契约（PawnExtensionComponent + 模块化 receiver，由 AModularPawn 提供）
 *  2. **ASC 初始化**（作为 init state feature：DataAvailable → DataInitialized 时把
 *     PlayerState 上的 ASC 交给 PawnExtensionComponent）
 *  3. 基础组件布局（Capsule 作 Root + SkeletalMesh）
 *
 * 为什么 ASC 初始化放在 Pawn 而不是组件：
 *   它既不属于「移动方案」（Mover/CMC 都一样），也不属于「玩家输入」（AI 也需要 ASC）。
 *   Lyra 把它放在 HeroComponent 是因为它只有一个方案；多方案下放 HeroComp 会导致
 *   每个方案的 HeroComp 都重复这段。玩家侧的输入/相机仍由 UCBAPawnComponent_Hero 承担，
 *   AI Pawn 不挂 HeroComponent 即可。
 *
 * 不持有 MovementComponent，也不实现 TeamAgent 接口（项目无队伍系统）。
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBAPawnBase : public AModularPawn,
	public IAbilitySystemInterface,
	public IGameplayCueInterface,
	public IGameplayTagAssetInterface,
	public IGameFrameworkInitStateInterface
{
	GENERATED_BODY()

public:
	ACBAPawnBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** 本 feature 的名字，供其它组件写 init state 依赖（如 HeroComponent 等它到 DataInitialized） */
	static const FName NAME_ActorFeatureName;

	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	UExperiencePawnExtensionComponent* GetPawnExtensionComponent() const { return PawnExtensionComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	UCapsuleComponent* GetCapsuleComponent() const { return CapsuleComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	USkeletalMeshComponent* GetMeshComponent() const { return MeshComponent; }

	/** 与 Lyra 的 GetLyraPlayerState 对位 */
	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	ACBAPlayerState* GetCBAPlayerState() const;

	/** 与 Lyra 的 GetLyraPlayerController 对位 */
	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	ACBAPlayerController* GetCBAPlayerController() const;

	/**
	 * PawnData 只读访问：与 Lyra 一致，**Pawn 不持有 PawnData**，
	 * 真相源在 PlayerState（复制）→ GameMode 解析 → PawnExtensionComponent。
	 */
	template <class T>
	const T* GetPawnData() const { return PawnExtensionComponent ? PawnExtensionComponent->GetPawnData<T>() : nullptr; }

	//~ Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~ End IAbilitySystemInterface

	//~ Begin IGameplayTagAssetInterface
	virtual void GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const override;
	virtual bool HasMatchingGameplayTag(FGameplayTag TagToCheck) const override;
	virtual bool HasAllMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const override;
	virtual bool HasAnyMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const override;
	//~ End IGameplayTagAssetInterface

	//~ Begin IGameFrameworkInitStateInterface
	virtual FName GetFeatureName() const override { return NAME_ActorFeatureName; }
	virtual bool CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const override;
	virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) override;
	virtual void OnActorInitStateChanged(const FActorInitStateChangedParams& Params) override;
	virtual void CheckDefaultInitialization() override;
	//~ End IGameFrameworkInitStateInterface

	//~ Begin AActor interface
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End AActor interface

	//~ Begin APawn interface
	virtual void PossessedBy(AController* NewController) override;
	virtual void NotifyControllerChanged() override;
	virtual void OnRep_Controller() override;
	virtual void OnRep_PlayerState() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	//~ End APawn interface

protected:
	/** ASC 就绪后的扩展点 */
	virtual void OnAbilitySystemInitialized();

	/** ASC 被注销时的清理点 */
	virtual void OnAbilitySystemUninitialized();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Pawn")
	TObjectPtr<UCapsuleComponent> CapsuleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Pawn")
	TObjectPtr<USkeletalMeshComponent> MeshComponent;

	/** Experience 初始化唯一入口；GameMode 靠它注入 PawnData */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Pawn")
	TObjectPtr<UExperiencePawnExtensionComponent> PawnExtensionComponent;
};
