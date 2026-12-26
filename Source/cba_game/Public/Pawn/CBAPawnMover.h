// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Pawn/CBAPawnBase.h"
#include "CBAPawnMover.generated.h"

class UCharacterMoverComponent;
class UCBAMoverInputComponent;

/**
 * Mover 移动方案基类。
 *
 * 与基类的分工：基类只管 Experience 生命周期与组件布局，这里注入移动能力。
 * 派生类（如 Mover + Motion Matching、Mover + BlendSpace）只需改动画侧，不必重写移动。
 *
 * 输入模型：意图缓存在 UCBAMoverInputComponent（实现 IMoverInputProducerInterface），
 * Mover 组件在 BeginPlay 自动 gather owner 上所有输入生产者组件并每帧调用 ProduceInput
 * （MoverComponent.h:232 / :242）。本类**不实现**该接口、不持有意图缓存 ——
 * 这样输入侧只依赖组件，不依赖任何具体 Pawn 类。
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBAPawnMover : public ACBAPawnBase
{
	GENERATED_BODY()

public:
	ACBAPawnMover(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "CBA|Mover")
	UCharacterMoverComponent* GetMoverComponent() const { return MoverComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Mover")
	UCBAMoverInputComponent* GetMoverInputComponent() const { return MoverInputComponent; }

	/**
	 * 以方向意图移动。参数是**控制空间**方向（相对 ControlRotation，X=前 / Y=右），
	 * 长度 1 表示最大速度意图；由 UCBAMoverInputComponent 统一转成世界空间。
	 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Mover")
	virtual void RequestMoveByIntent(const FVector& ControlSpaceIntent);

	/** 以目标速度移动，优先于方向意图。转发给输入组件，保留是为了不打断既有蓝图调用 */
	UFUNCTION(BlueprintCallable, Category = "CBA|Mover")
	virtual void RequestMoveByVelocity(const FVector& DesiredVelocity);

protected:
	virtual void PostInitializeComponents() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Mover")
	TObjectPtr<UCharacterMoverComponent> MoverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Mover")
	TObjectPtr<UCBAMoverInputComponent> MoverInputComponent;
};
