// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MoverSimulationTypes.h"
#include "CBAMoverInputComponent.generated.h"

/**
 * Mover 轨的输入生产者（组件形态）。
 *
 * 为什么是组件而不是 Pawn：
 *   Mover 的连续移动输入**没有**组件级 setter，它只认
 *   IMoverInputProducerInterface::ProduceInput（MoverComponent.h:186）。
 *   而 UMoverComponent 默认 bGatherInputFromAllInputProducerComponents = true（:232），
 *   BeginPlay 时会把 owner 上所有实现该接口的组件收进 InputProducers（:242）并每帧依次调用。
 *
 * 因此把意图缓存放在组件里，Pawn 不需要实现接口，输入转发 GA 也只需要
 * FindComponentByClass<UCBAMoverInputComponent>()，不引用任何具体 Pawn 类。
 */
UCLASS(ClassGroup = (CBA), meta = (BlueprintSpawnableComponent))
class CBA_GAME_API UCBAMoverInputComponent : public UActorComponent, public IMoverInputProducerInterface
{
	GENERATED_BODY()

public:
	UCBAMoverInputComponent();

	/**
	 * 方向意图。零向量表示无移动输入。
	 *
	 * **空间契约：控制空间**（相对 ControlRotation 的局部方向，UE 约定 X=前 / Y=右），
	 * 长度会被夹到 0..1。由 ProduceInput 统一转成世界空间后再交给 Mover。
	 *
	 * 为什么旋转放在这里：`FCharacterDefaultInputs::MoveInput` 要求世界空间
	 * （MoverDataModelTypes.cpp:37 "already in world space"，各 WalkingMode 走
	 * `GetMoveInput_WorldSpace()` 消费），而 ControlRotation 只有本组件持有。
	 * **全链路只旋转这一次** —— HeroComponent 只搬运原始 FInputActionValue，不做解算。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Mover")
	void SetMoveIntent(const FVector& ControlSpaceIntent);

	/** 目标速度（世界空间 cm/s），非零时优先于方向意图；传零向量表示交还方向意图控制。 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Mover")
	void SetMoveVelocity(const FVector& WorldVelocity);

	/** 显式朝向意图（世界空间单位向量）；零向量表示交给自动朝向规则。 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Mover")
	void SetOrientationIntent(const FVector& WorldDirection);

	//~ Begin IMoverInputProducerInterface
	virtual void ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmdResult) override;
	//~ End IMoverInputProducerInterface

	/** true = 朝移动方向转身（非锁定 locomotion）；false = 朝控制旋转（锁定/瞄准） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|Mover")
	bool bOrientRotationToMovement = true;

	/** 无移动输入时是否延续最后一次朝向意图，避免摇杆轻推后停转 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|Mover")
	bool bMaintainLastInputOrientation = false;

private:
	/** 已按 Scale 缩放的方向意图（世界空间） */
	FVector CachedMoveInputIntent = FVector::ZeroVector;

	FVector CachedMoveInputVelocity = FVector::ZeroVector;

	FVector CachedOrientationIntent = FVector::ZeroVector;

	/** 最近一次有效的朝向意图，供 bMaintainLastInputOrientation 使用 */
	FVector LastAffirmativeOrientationIntent = FVector::ZeroVector;
};
