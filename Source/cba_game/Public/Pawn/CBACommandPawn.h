// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Pawn/CBAPawnBase.h"
#include "CBACommandPawn.generated.h"

class UCBAAbilitySystemComponent;
class UCBAPawnComponent_Hero;
class UExperienceAbilitySet;
class UGameplayCameraComponent;

/**
 * 受控对象外壳（CommandPawn）。
 *
 * 只承担「被玩家控制所需的最小装配」，不含任何具体玩法，也不含移动方案：
 *  - 自持 ASC（Owner = Avatar = 自己）：能力、属性都在对象自己身上，不寄居 PlayerState；
 *  - HeroComponent（输入绑定）、GameplayCameraComponent（相机组件挂在对象上）；
 *  - AbilitySets：共享控制能力集（AS_Control：点地移动 / 相机旋转缩放）+ 对象自有能力集。
 *
 * 移动不是 CommandPawn 的固有装配：会走的对象（如建筑工）自己带移动组件
 * （`UCharacterMoverComponent` + `UCBAMoverInputComponent`，后者是 BlueprintSpawnableComponent，
 * Mover 会自动绑定 RootComponent 并在每帧 gather 输入生产者）；不会动的对象（建筑/塔）不带。
 * 因此移除了对 ACBAPawnMover 的继承。
 *
 * 「命令」就是输入 → InputTag → ASC → GA 本身，本类不提供命令对象 / 队列 / 派发器。
 * 建筑工能建造、英雄能攻击，是对象（蓝图子类）带了对应的 AbilitySet / 组件。
 *
 * 相机：GameplayCameras 是数据驱动资产（CameraAsset → CameraDirector → CameraRig）；
 * 本类只挂组件。镜头旋转/缩放由 GA 写相机变量（UFloatCameraVariable）完成，不写相机 C++。
 *
 * init state：覆写 ACBAPawnBase 的 DataAvailable → DataInitialized。
 *   基类路径要求 PlayerState 上的 ASC（PlayerState != null + PawnExtension 就绪）；
 *   这里直接用自持 ASC 初始化 PawnExtensionComponent，不依赖 PlayerState。
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBACommandPawn : public ACBAPawnBase
{
	GENERATED_BODY()

public:
	ACBACommandPawn(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UCBAAbilitySystemComponent* GetCBAAbilitySystemComponent() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UGameplayCameraComponent* GetGameplayCameraComponent() const { return CameraComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UCBAPawnComponent_Hero* GetHeroComponent() const { return HeroComponent; }

	//~ Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~ End IAbilitySystemInterface

	//~ Begin IGameFrameworkInitStateInterface（经 ACBAPawnBase）
	virtual bool CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const override;
	virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) override;
	//~ End IGameFrameworkInitStateInterface

protected:
	//~ Begin ACBAPawnBase
	virtual void OnAbilitySystemInitialized() override;
	//~ End ACBAPawnBase

	/**
	 * 本对象拥有的能力集：共享控制集（AS_Control）+ 对象自有集（如建筑工的建造）。
	 * 在服务器上、自持 ASC 初始化完成后授予；客户端通过 GAS 的 Spec 复制拿到。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "CBA|Command|Ability")
	TArray<TObjectPtr<const UExperienceAbilitySet>> AbilitySets;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Ability")
	TObjectPtr<UCBAAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Input")
	TObjectPtr<UCBAPawnComponent_Hero> HeroComponent;

	/** 相机组件挂在对象上；镜头行为全部由 CameraAsset / CameraRig 与 GA 写的相机变量决定 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Camera")
	TObjectPtr<UGameplayCameraComponent> CameraComponent;
};
