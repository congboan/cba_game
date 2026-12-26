// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/TrajectoryTypes.h"
#include "CBAAnimInstance_MotionMatching.generated.h"

class UMoverTrajectoryPredictor;
class UPoseSearchDatabase;
class UCharacterMoverComponent;

/**
 * Mover 驱动的 Motion Matching AnimInstance。
 *
 * 为什么不用 HistoryCollector 的 bGenerateTrajectory：
 * 那条分支走 UpdatePrediction_SimulateCharacterMovement，按 CharacterMovementComponent
 * 的 MaxSpeed/Braking/Friction 模型外推，Mover 没有这套参数，预测出来的轨迹不可用。
 * 因此 Mover 路线必须自己调 PoseSearchGenerateTransformTrajectoryWithPredictor，
 * 用 UMoverTrajectoryPredictor 拿 Mover 的预测状态。
 *
 * 用法：AnimBP 里 PoseSearchHistoryCollector 的 bGenerateTrajectory 保持 false，
 * 把 TransformTrajectory 引脚接到本类的 Trajectory 属性。
 */
UCLASS(Blueprintable)
class CBA_GAME_API UCBAAnimInstance_MotionMatching : public UAnimInstance
{
	GENERATED_BODY()

public:
	//~ Begin UAnimInstance interface
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	//~ End UAnimInstance interface

	/** 手动刷新轨迹；NativeUpdateAnimation 已每帧调用，蓝图一般无需再调 */
	UFUNCTION(BlueprintCallable, Category = "CBA|MotionMatching")
	void UpdateTrajectory(float DeltaSeconds);

	/**
	 * Motion Matching 数据库 —— Template AnimBP 方案的注入点。
	 *
	 * 模板 ABP 用 bIsTemplate=true、TargetSkeleton 为空，因此**不能**在 AnimGraph
	 * 里硬引用 Database（它绑骨架）。三种注入方式，按已验证性从上到下：
	 *   1. 节点的 Database 暴露成引脚 → AnimGraph 里用 Property Access 接本属性
	 *   2. 节点勾 "Expose as Property" → C++ 持有 FAnimNode_MotionMatching 后调
	 *      SetDatabaseToSearch()（AnimNode_MotionMatching.h:24）
	 *   3. 每个 regular ABP 自己放 MotionMatching 节点并选库，模板只提供状态机骨架
	 *
	 * 各角色 ABP 在 Class Defaults 里覆盖此值。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "CBA|MotionMatching")
	TObjectPtr<UPoseSearchDatabase> MotionMatchingDatabase;

	UFUNCTION(BlueprintPure, Category = "CBA|MotionMatching")
	UPoseSearchDatabase* GetMotionMatchingDatabase() const { return MotionMatchingDatabase; }

	/** 接到 PoseSearchHistoryCollector 的 TransformTrajectory 引脚 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|MotionMatching")
	FTransformTrajectory Trajectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching", meta = (ClampMin = "2"))
	int32 TrajectoryHistoryCount = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching", meta = (ClampMin = "2"))
	int32 TrajectoryPredictionCount = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching", meta = (ClampMin = "0.001"))
	float HistorySamplingInterval = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching", meta = (ClampMin = "0.001"))
	float PredictionSamplingInterval = 0.2f;

	// ---------------------------------------------------------------------
	// 移动状态：从 Mover 组件同步到动画线程，供 Chooser 与高层状态路由消费。
	// 姿态选择交给 Motion Matching 之后，状态机只负责"选哪个库 / 走哪个分支"，
	// 它需要的信息就是这几个量 —— 不需要知道移动方案是 Mover 还是 CMC。
	// ---------------------------------------------------------------------

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	FVector Velocity = FVector::ZeroVector;

	/** 水平速度标量（cm/s），Chooser 里做速度分档用 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	float Speed2D = 0.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsOnGround = true;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsFalling = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsFlying = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsCrouching = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "CBA|Movement")
	bool bIsSlopeSliding = false;

	// ---------------------------------------------------------------------
	// 调试：把轨迹画到世界里。
	// 从零建库时最需要看的就是它 —— Mover 没有引擎内置的 CMC 外推，
	// 预测方向对不对只能自己画出来确认。
	// ---------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug")
	bool bDrawTrajectory = false;

	/** 每个采样点的球半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug", meta = (ClampMin = "0.1"))
	float DebugPointSize = 6.0f;

	/** 采样点整体上抬，避免埋进胶囊或地面 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug")
	float DebugHeightOffset = 90.0f;

	/** 历史采样段颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug")
	FColor DebugHistoryColor = FColor(140, 140, 140);

	/** 预测采样段颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug")
	FColor DebugPredictionColor = FColor(0, 220, 220);

	/** 把数据库名与采样数打到屏幕（每帧更新同一个 key，不刷屏） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|MotionMatching|Debug")
	bool bShowTrajectoryOnScreen = false;

protected:
	/** 每帧从 Mover 组件取一次状态，失败时保持上帧值（不归零，避免动画抖） */
	void UpdateMovementData();

	/** 把 Trajectory 的采样点与朝向画到世界（仅调试构建） */
	void DrawTrajectoryDebug() const;

	UPROPERTY(Transient)
	TObjectPtr<class UMoverComponent> CachedMoverComponent;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMoverComponent> CachedCharacterMover;

	UPROPERTY(Transient)
	TObjectPtr<UMoverTrajectoryPredictor> TrajectoryPredictor;

	/** PoseSearch 的生成函数要求把上一帧的期望控制器 yaw 回传，否则朝向预测会跳 */
	UPROPERTY(Transient)
	float DesiredControllerYawLastUpdate = 0.0f;
};
