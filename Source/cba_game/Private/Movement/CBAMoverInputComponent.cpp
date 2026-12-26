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
}

void UCBAMoverInputComponent::SetMoveVelocity(const FVector& WorldVelocity)
{
	CachedMoveInputVelocity = WorldVelocity;
}

void UCBAMoverInputComponent::SetOrientationIntent(const FVector& WorldDirection)
{
	CachedOrientationIntent = WorldDirection.GetSafeNormal();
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
		// 意图是控制空间（X=前 / Y=右），这里转成世界空间再交给 Mover：
		// FCharacterDefaultInputs::MoveInput 在无 MovementBase 时就是世界空间
		// （MoverDataModelTypes.cpp:37 "already in world space"）。
		// 全链路只在这里旋转一次 —— HeroComponent 只搬运原始 FInputActionValue。
		const FVector WorldIntent = CharacterInputs.ControlRotation.RotateVector(CachedMoveInputIntent);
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
