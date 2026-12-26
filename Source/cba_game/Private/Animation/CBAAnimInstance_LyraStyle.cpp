// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/CBAAnimInstance_LyraStyle.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_StateMachine.h"
#include "Components/CapsuleComponent.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MoverComponent.h"

namespace
{
	const FName LocomotionStateMachineName(TEXT("LocomotionSM"));
}

double UCBAAnimInstance_LyraStyle::GetLocomotionStateElapsedTime()
{
	const int32 MachineIndex = GetStateMachineIndex(LocomotionStateMachineName);
	if (MachineIndex == INDEX_NONE)
	{
		return 0.0;
	}
	return static_cast<double>(GetInstanceCurrentStateElapsedTime(MachineIndex));
}

double UCBAAnimInstance_LyraStyle::GetLocomotionStateAnimRemainingTime()
{
	const int32 MachineIndex = GetStateMachineIndex(LocomotionStateMachineName);
	if (MachineIndex == INDEX_NONE)
	{
		return 0.0;
	}
	const FAnimNode_StateMachine* Machine = GetStateMachineInstance(MachineIndex);
	if (Machine == nullptr || Machine->GetCurrentState() == INDEX_NONE)
	{
		return 0.0;
	}
	return static_cast<double>(GetRelevantAnimTimeRemaining(MachineIndex, Machine->GetCurrentState()));
}

FName UCBAAnimInstance_LyraStyle::GetLocomotionCurrentStateName()
{
	const int32 MachineIndex = GetStateMachineIndex(LocomotionStateMachineName);
	if (MachineIndex == INDEX_NONE)
	{
		return NAME_None;
	}
	const FAnimNode_StateMachine* Machine = GetStateMachineInstance(MachineIndex);
	if (Machine == nullptr || Machine->GetCurrentState() == INDEX_NONE)
	{
		return NAME_None;
	}
	return Machine->GetCurrentStateName();
}

void UCBAAnimInstance_LyraStyle::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	CachedMoverComponent = nullptr;
	CachedCharacterMover = nullptr;
	CachedCharacter = nullptr;
	CachedCharacterMovement = nullptr;

	APawn* OwnerPawn = TryGetPawnOwner();
	if (OwnerPawn == nullptr)
	{
		return;
	}

	CachedMoverComponent = OwnerPawn->FindComponentByClass<UMoverComponent>();
	if (CachedMoverComponent != nullptr)
	{
		CachedCharacterMover = Cast<UCharacterMoverComponent>(CachedMoverComponent);
	}
	else
	{
		CachedCharacter = Cast<ACharacter>(OwnerPawn);
		if (CachedCharacter != nullptr)
		{
			CachedCharacterMovement = CachedCharacter->GetCharacterMovement();
		}
	}

	if (CachedMoverComponent == nullptr && CachedCharacterMovement == nullptr)
	{
		UE_LOG(LogAnimation, Warning,
			TEXT("[CBA] %s: owner pawn 上既没有 UMoverComponent 也没有 CharacterMovementComponent，动画移动状态将保持默认值。"),
			*GetNameSafe(this));
	}
}

void UCBAAnimInstance_LyraStyle::NativeUninitializeAnimation()
{
	CachedMoverComponent = nullptr;
	CachedCharacterMover = nullptr;
	CachedCharacter = nullptr;
	CachedCharacterMovement = nullptr;

	Super::NativeUninitializeAnimation();
}

void UCBAAnimInstance_LyraStyle::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	UpdateMovementData();
	UpdateGroundDistance();
}

void UCBAAnimInstance_LyraStyle::UpdateMovementData()
{
	APawn* OwnerPawn = TryGetPawnOwner();

	FVector NewVelocity = FVector::ZeroVector;
	bool bNewOnGround = true;
	bool bNewFalling = false;
	bool bNewCrouching = false;

	if (CachedMoverComponent != nullptr)
	{
		NewVelocity = CachedMoverComponent->GetVelocity();

		if (CachedCharacterMover != nullptr)
		{
			bNewOnGround = CachedCharacterMover->IsOnGround();
			bNewFalling = CachedCharacterMover->IsFalling();
			bNewCrouching = CachedCharacterMover->IsCrouching();
		}
	}
	else if (CachedCharacterMovement != nullptr)
	{
		NewVelocity = CachedCharacterMovement->Velocity;
		bNewOnGround = CachedCharacterMovement->IsMovingOnGround();
		bNewFalling = CachedCharacterMovement->IsFalling();
		bNewCrouching = CachedCharacter != nullptr && CachedCharacter->bIsCrouched;
	}

	Velocity = NewVelocity;
	Speed2D = NewVelocity.Size2D();
	bIsOnGround = bNewOnGround;
	bIsFalling = bNewFalling;
	bIsCrouching = bNewCrouching;
	bIsMoving = Speed2D > 10.0f;

	ActorYawAngle = OwnerPawn != nullptr ? OwnerPawn->GetActorRotation().Yaw : 0.0f;
	VelocityYawAngle = Speed2D > 1.0f ? NewVelocity.Rotation().Yaw : ActorYawAngle;
	VelocityYawAngleLocal = FMath::UnwindDegrees(VelocityYawAngle - ActorYawAngle);

	if (OwnerPawn != nullptr)
	{
		LocalVelocity = OwnerPawn->GetActorTransform().InverseTransformVectorNoScale(NewVelocity);
	}
	else
	{
		LocalVelocity = NewVelocity;
	}

	LocalVelocityX = LocalVelocity.X;
	LocalVelocityY = LocalVelocity.Y;
}

void UCBAAnimInstance_LyraStyle::UpdateGroundDistance()
{
	APawn* OwnerPawn = TryGetPawnOwner();
	UWorld* World = GetWorld();
	if (OwnerPawn == nullptr || World == nullptr)
	{
		GroundDistance = -1.0f;
		return;
	}

	float HalfHeight = 90.0f;
	if (const UCapsuleComponent* Capsule = OwnerPawn->FindComponentByClass<UCapsuleComponent>())
	{
		HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	}

	const FVector Start = OwnerPawn->GetActorLocation();
	const FVector End = Start - FVector(0.0f, 0.0f, HalfHeight + 200.0f);

	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CBAAnimGroundTrace), false, OwnerPawn);
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, QueryParams);

	GroundDistance = bHit
		? FMath::Max(0.0f, (Start.Z - Hit.ImpactPoint.Z) - HalfHeight)
		: -1.0f;
}
