// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "CBAAnimInstance_LyraStyle.generated.h"

class UCharacterMoverComponent;
class UCharacterMovementComponent;
class UMoverComponent;
class ACharacter;

/**
 * Lyra 风格动画蓝图的轻量 C++ 基类。
 *
 * 只负责把移动状态同步给 AnimBP（Velocity / LocalVelocity / Speed2D / 落地与蹲伏 / GroundDistance），
 * 不依赖 LyraAnimInstance / ALyraCharacter；同时兼容 Mover 与 CMC 两条移动轨：
 *  - Pawn 上有 UMoverComponent：走 Mover 分支（CharacterMoverComponent 可提供落地/蹲伏状态）
 *  - 否则是 ACharacter + UCharacterMovementComponent：走 CMC 分支
 *
 * 用法：新建 AnimBlueprint 时父类选择本类（或蓝图子类），在 AnimGraph 里用这些变量驱动
 * BlendSpace / StateMachine / FootPlacement。
 */
UCLASS(Blueprintable)
class CBA_GAME_API UCBAAnimInstance_LyraStyle : public UAnimInstance
{
	GENERATED_BODY()

public:
	//~ Begin UAnimInstance interface
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	//~ End UAnimInstance interface

	/** 世界空间速度（cm/s） */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	FVector Velocity = FVector::ZeroVector;

	/** 水平速度标量（cm/s） */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float Speed2D = 0.0f;

	/** 相对 Pawn 朝向的局部速度；X=前 / Y=右 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	FVector LocalVelocity = FVector::ZeroVector;

	/** 局部速度分量（方便蓝图直接接线） */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float LocalVelocityX = 0.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float LocalVelocityY = 0.0f;

	/** 脚底到地面的距离（cm）；无地面命中时为 -1 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float GroundDistance = -1.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsOnGround = true;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsFalling = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsCrouching = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsMoving = false;

	/** 速度方向的世界 yaw / Pawn 自身 yaw / 相对 Pawn 的 yaw（-180~180） */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float VelocityYawAngle = 0.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float ActorYawAngle = 0.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float VelocityYawAngleLocal = 0.0f;

	//~ Begin CBA Animation State Queries (thread-safe, 供 Chooser 转换表 / 自动规则条件输入)

	/** LocomotionSM 当前状态已播放时间（秒） */
	UFUNCTION(BlueprintPure, Category = "CBA|Animation", meta = (BlueprintThreadSafe))
	double GetLocomotionStateElapsedTime();

	/** LocomotionSM 当前状态内最相关资产播放器的剩余时间（秒）；未初始化时返回 0 */
	UFUNCTION(BlueprintPure, Category = "CBA|Animation", meta = (BlueprintThreadSafe))
	double GetLocomotionStateAnimRemainingTime();

	/** LocomotionSM 当前状态名（调试用） */
	UFUNCTION(BlueprintPure, Category = "CBA|Animation", meta = (BlueprintThreadSafe))
	FName GetLocomotionCurrentStateName();

	//~ End CBA Animation State Queries

protected:
	void UpdateMovementData();
	void UpdateGroundDistance();

	UPROPERTY(Transient)
	TObjectPtr<UMoverComponent> CachedMoverComponent;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMoverComponent> CachedCharacterMover;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> CachedCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> CachedCharacterMovement;
};
