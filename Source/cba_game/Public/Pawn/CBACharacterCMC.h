// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "Experience/ExperiencePawnExtensionComponent.h"
#include "GameplayCueInterface.h"
#include "GameplayTagAssetInterface.h"
#include "ModularCharacter.h"
#include "CBACharacterCMC.generated.h"

class ACBAPlayerController;
class ACBAPlayerState;
class UCBACharacterMovementComponent;
struct FActorInitStateChangedParams;
struct FGameplayTag;

/**
 * CMC 移动方案的 Character。
 *
 * 命名带 Character 而不是 Pawn：它必须继承 ACharacter（见下方硬理由），
 * 与 Mover 轨的 ACBAPawnMover（AModularPawn）形成对照。
 *
 * **刻意与 ACBAPawnBase 无关**：两条移动轨完全独立实现，差异本身是学习目标，
 * 也是将来适配不同项目的基础。所以 Experience/ASC 契约在这里再写一遍，不做抽取、不共用基类。
 *
 * 选 ACharacter 而不是 AModularPawn 的硬理由：
 *   CMC 的 CharacterOwner = Cast<ACharacter>(PawnOwner)（CharacterMovementComponent.cpp:894/1032），
 *   owner 不是 ACharacter 时跳跃 / 蹲伏改胶囊 / root motion / 朝移动方向转身全部静默失效
 *   （DoJump 在 :1154 直接 return false）。
 *
 * 与 Mover 轨的对位关系：
 *   ACBAPawnMover    → UCharacterMoverComponent + UCBAMoverInputComponent
 *   ACBACharacterCMC → UCBACharacterMovementComponent（ACharacter 自带，构造函数换子类）
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBACharacterCMC : public AModularCharacter,
	public IAbilitySystemInterface,
	public IGameplayCueInterface,
	public IGameplayTagAssetInterface,
	public IGameFrameworkInitStateInterface
{
	GENERATED_BODY()

public:
	ACBACharacterCMC(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** 本 feature 的名字，供其它组件写 init state 依赖 */
	static const FName NAME_ActorFeatureName;

	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	UExperiencePawnExtensionComponent* GetPawnExtensionComponent() const { return PawnExtensionComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Movement")
	UCBACharacterMovementComponent* GetCBACharacterMovement() const;

	/** 与 Lyra 的 GetLyraPlayerState 对位 */
	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	ACBAPlayerState* GetCBAPlayerState() const;

	/** 与 Lyra 的 GetLyraPlayerController 对位 */
	UFUNCTION(BlueprintPure, Category = "CBA|Pawn")
	ACBAPlayerController* GetCBAPlayerController() const;

	/** PawnData 只读访问：真相源在 PlayerState → GameMode 解析 → PawnExtensionComponent */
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

	/** Experience 初始化唯一入口；GameMode 靠它注入 PawnData */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Pawn")
	TObjectPtr<UExperiencePawnExtensionComponent> PawnExtensionComponent;
};
