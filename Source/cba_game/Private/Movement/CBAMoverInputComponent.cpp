// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/CBAMoverInputComponent.h"

#include "DefaultMovementSet/CharacterMoverSimulationTypes.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UCBAMoverInputComponent::UCBAMoverInputComponent()
{
	// 输入生产在 Mover 的模拟步里被调用，本组件自己不需要 tick
	PrimaryComponentTick.bCanEverTick = false;
}

void UCBAMoverInputComponent::SetMoveIntent(const FVector& ControlSpaceIntent)
{
	CachedMoveInputIntent = ControlSpaceIntent.GetClampedToMaxSize(1.0f);

	// 非零轴输入表示玩家在手动推方向：取消点地目标（松手补的零值不清目标）
	if (!CachedMoveInputIntent.IsNearlyZero())
	{
		bHasMoveTarget = false;
	}
}

void UCBAMoverInputComponent::SetMoveVelocity(const FVector& WorldVelocity)
{
	CachedMoveInputVelocity = WorldVelocity;
}

void UCBAMoverInputComponent::SetOrientationIntent(const FVector& WorldDirection)
{
	CachedOrientationIntent = WorldDirection.GetSafeNormal();
}

void UCBAMoverInputComponent::SetMoveTarget(const FVector& WorldLocation, float InAcceptanceRadius)
{
	MoveTarget = WorldLocation;
	MoveTargetAcceptanceRadius = FMath::Max(0.0f, InAcceptanceRadius);
	bHasMoveTarget = true;

	// 点地与轴输入互斥：清掉轴意图，避免同一帧两套意图打架
	CachedMoveInputIntent = FVector::ZeroVector;
}

void UCBAMoverInputComponent::ClearMoveTarget()
{
	bHasMoveTarget = false;
}

void UCBAMoverInputComponent::ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmdResult)
{
	FCharacterDefaultInputs& CharacterInputs =
		InputCmdResult.InputCollection.FindOrAddMutableDataByType<FCharacterDefaultInputs>();

	AActor* Owner = GetOwner();
	APawn* OwnerPawn = Cast<APawn>(Owner);
	if (OwnerPawn == nullptr)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	if (PC == nullptr)
	{
		// 无本地控制器：服务端的模拟代理给一份干净输入，避免沿用上一帧的脏状态
		if (Owner->GetLocalRole() == ROLE_Authority && Owner->GetRemoteRole() == ROLE_SimulatedProxy)
		{
			CharacterInputs = FCharacterDefaultInputs();
		}
		return;
	}

	CharacterInputs.ControlRotation = PC->GetControlRotation();

	// 速度输入优先于方向意图
	if (!CachedMoveInputVelocity.IsZero())
	{
		CharacterInputs.SetMoveInput(EMoveInputType::Velocity, CachedMoveInputVelocity);
	}
	else
	{
		FVector WorldIntent = FVector::ZeroVector;

		if (bHasMoveTarget)
		{
			// 点地目标：每模拟步按「Pawn → 目标」的 XY 方向解算（追点逻辑在 Producer 内，
			// 预测与服务端回滚走同一条路径；目标本身不入复制）
			FVector ToTarget = MoveTarget - Owner->GetActorLocation();
			ToTarget.Z = 0.0;

			if (ToTarget.SizeSquared() <= FMath::Square(MoveTargetAcceptanceRadius))
			{
				bHasMoveTarget = false; // 到达：停步
				LastAffirmativeOrientationIntent = FVector::ZeroVector;
			}
			else
			{
				WorldIntent = ToTarget.GetSafeNormal();
			}
		}
		else if (!CachedMoveInputIntent.IsNearlyZero())
		{
			// 意图是控制空间（X=前 / Y=右），这里转成世界空间再交给 Mover：
			// FCharacterDefaultInputs::MoveInput 在无 MovementBase 时就是世界空间
			// （MoverDataModelTypes.cpp:37 "already in world space"）。
			// 只取 ControlRotation 的 **Yaw**：GameplayCameras 俯视镜头带俯角
			// （bSetControlRotationWhenViewTarget），完整旋转会把水平意图旋出向下分量。
			const FRotator YawOnly(0.0f, CharacterInputs.ControlRotation.Yaw, 0.0f);
			WorldIntent = YawOnly.RotateVector(CachedMoveInputIntent);
		}

		CharacterInputs.SetMoveInput(EMoveInputType::DirectionalIntent, WorldIntent);
	}

	const bool bHasAffirmativeMoveInput = CharacterInputs.GetMoveInput().SizeSquared() > 1e-6f;

	CharacterInputs.OrientationIntent = FVector::ZeroVector;
	if (!CachedOrientationIntent.IsNearlyZero())
	{
		// 显式朝向意图优先（锁定、瞄准等由能力指定的朝向）
		CharacterInputs.OrientationIntent = CachedOrientationIntent;
		LastAffirmativeOrientationIntent = CachedOrientationIntent;
	}
	else if (bHasAffirmativeMoveInput)
	{
		CharacterInputs.OrientationIntent = bOrientRotationToMovement
			? CharacterInputs.GetMoveInput().GetSafeNormal()
			: CharacterInputs.ControlRotation.Vector().GetSafeNormal();

		LastAffirmativeOrientationIntent = CharacterInputs.OrientationIntent;
	}
	else if (bMaintainLastInputOrientation)
	{
		CharacterInputs.OrientationIntent = LastAffirmativeOrientationIntent;
	}

	CharacterInputs.SuggestedMovementMode = NAME_None;
}
