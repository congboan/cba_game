// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/CBAAnimInstance_MotionMatching.h"

#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "MoverComponent.h"
#include "MoverPoseSearchTrajectoryPredictor.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchTrajectoryLibrary.h"

void UCBAAnimInstance_MotionMatching::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	APawn* OwnerPawn = TryGetPawnOwner();
	UMoverComponent* MoverComponent =
		OwnerPawn ? OwnerPawn->FindComponentByClass<UMoverComponent>() : nullptr;

	if (MoverComponent == nullptr)
	{
		UE_LOG(LogAnimation, Warning,
			TEXT("[CBA] %s: owner pawn 上没有 UMoverComponent，Motion Matching 轨迹与移动状态都不可用。"
			     "请确认 Pawn 上挂了 UCharacterMoverComponent。"),
			*GetNameSafe(this));
		return;
	}

	CachedMoverComponent = MoverComponent;
	CachedCharacterMover = Cast<UCharacterMoverComponent>(MoverComponent);

	TrajectoryPredictor = NewObject<UMoverTrajectoryPredictor>(this, TEXT("MoverTrajectoryPredictor"));
	TrajectoryPredictor->Setup(MoverComponent);
}

void UCBAAnimInstance_MotionMatching::NativeUninitializeAnimation()
{
	TrajectoryPredictor = nullptr;
	CachedMoverComponent = nullptr;
	CachedCharacterMover = nullptr;

	Super::NativeUninitializeAnimation();
}

void UCBAAnimInstance_MotionMatching::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	UpdateMovementData();
	UpdateTrajectory(DeltaSeconds);
}

void UCBAAnimInstance_MotionMatching::UpdateMovementData()
{
	if (CachedMoverComponent == nullptr)
	{
		return;
	}

	Velocity = CachedMoverComponent->GetVelocity();
	Speed2D = Velocity.Size2D();

	// 具体状态查询只在 CharacterMoverComponent 上；退化到基础组件时保留上帧值
	if (CachedCharacterMover == nullptr)
	{
		return;
	}

	bIsOnGround = CachedCharacterMover->IsOnGround();
	bIsFalling = CachedCharacterMover->IsFalling();
	bIsFlying = CachedCharacterMover->IsFlying();
	bIsCrouching = CachedCharacterMover->IsCrouching();
	bIsSlopeSliding = CachedCharacterMover->IsSlopeSliding();
}

void UCBAAnimInstance_MotionMatching::UpdateTrajectory(float DeltaSeconds)
{
	if (TrajectoryPredictor == nullptr)
	{
		return;
	}

	TScriptInterface<IPoseSearchTrajectoryPredictorInterface> PredictorInterface;
	PredictorInterface.SetObject(TrajectoryPredictor);

	FTransformTrajectory NewTrajectory;
	UPoseSearchTrajectoryLibrary::PoseSearchGenerateTransformTrajectoryWithPredictor(
		PredictorInterface,
		DeltaSeconds,
		Trajectory,
		DesiredControllerYawLastUpdate,
		NewTrajectory,
		HistorySamplingInterval,
		TrajectoryHistoryCount,
		PredictionSamplingInterval,
		TrajectoryPredictionCount);

	Trajectory = NewTrajectory;

	if (bDrawTrajectory || bShowTrajectoryOnScreen)
	{
		DrawTrajectoryDebug();
	}
}

void UCBAAnimInstance_MotionMatching::DrawTrajectoryDebug() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	const FVector HeightOffset(0.0f, 0.0f, DebugHeightOffset);
	const int32 SampleCount = Trajectory.Samples.Num();

	for (int32 Index = 0; Index < SampleCount; ++Index)
	{
		const FTransformTrajectorySample& Sample = Trajectory.Samples[Index];

		// TimeInSeconds < 0 是历史采样，> 0 是预测采样，0 是当前帧
		const bool bPrediction = Sample.TimeInSeconds > 0.0f;
		const FColor Color = bPrediction ? DebugPredictionColor : DebugHistoryColor;
		const FVector Point = Sample.Position + HeightOffset;

		if (bDrawTrajectory)
		{
			DrawDebugSphere(World, Point, DebugPointSize, 6, Color, false, 0.0f, 0, 1.0f);

			if (Index > 0)
			{
				const FVector PreviousPoint = Trajectory.Samples[Index - 1].Position + HeightOffset;
				DrawDebugLine(World, PreviousPoint, Point, Color, false, 0.0f, 0, 1.0f);
			}
		}
	}

	// 最后一个采样点的朝向：预测段末端的方向就是 MM 认为你要去的方向
	if (bDrawTrajectory && SampleCount > 0)
	{
		const FTransformTrajectorySample& LastSample = Trajectory.Samples.Last();
		const FVector ArrowStart = LastSample.Position + HeightOffset;
		const FVector ArrowEnd = ArrowStart + LastSample.Facing.GetForwardVector() * 60.0f;
		DrawDebugDirectionalArrow(World, ArrowStart, ArrowEnd, 12.0f, DebugPredictionColor, false, 0.0f, 0, 1.5f);
	}

	if (bShowTrajectoryOnScreen && GEngine != nullptr)
	{
		const FString DatabaseName = MotionMatchingDatabase != nullptr
			? MotionMatchingDatabase->GetName()
			: FString(TEXT("None"));

		const FString Message = FString::Printf(
			TEXT("[MM] DB=%s  Samples=%d  History=%d  Predict=%d  Predictor=%s"),
			*DatabaseName,
			SampleCount,
			FMath::Min(TrajectoryHistoryCount, SampleCount),
			FMath::Max(0, SampleCount - TrajectoryHistoryCount),
			TrajectoryPredictor != nullptr ? TEXT("OK") : TEXT("None"));

		// 固定 key：每帧覆盖同一行，不会刷满屏幕
		GEngine->AddOnScreenDebugMessage(0x1CBA, 0.0f, FColor::Yellow, Message);
	}
#endif // ENABLE_DRAW_DEBUG
}
