// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBAPawnMover.h"

#include "Components/CapsuleComponent.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "Movement/CBAMoverInputComponent.h"

ACBAPawnMover::ACBAPawnMover(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	MoverComponent = CreateDefaultSubobject<UCharacterMoverComponent>(TEXT("MoverComponent"));

	// Mover 的输入生产者：意图缓存 + ProduceInput。Mover 组件会自动 gather 它。
	MoverInputComponent = CreateDefaultSubobject<UCBAMoverInputComponent>(TEXT("MoverInputComponent"));

	// Mover 组件自己处理移动复制，关掉 Actor 级复制避免双写
	SetReplicatingMovement(false);

	// 朝向由 Mover 的 OrientationIntent 驱动，不跟随控制器 yaw 硬转
	bUseControllerRotationYaw = false;
}

void ACBAPawnMover::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// UPawnMovementComponent 注册时通常会自己挂到 RootComponent；
	// 这里兜底：基类把 Capsule 设为 Root，Mover 必须作用在 Capsule 上。
	if (MoverComponent != nullptr && MoverComponent->GetUpdatedComponent() == nullptr)
	{
		MoverComponent->SetUpdatedComponent(CapsuleComponent);
	}
}

void ACBAPawnMover::RequestMoveByIntent(const FVector& ControlSpaceIntent)
{
	if (MoverInputComponent != nullptr)
	{
		MoverInputComponent->SetMoveIntent(ControlSpaceIntent);
	}
}

void ACBAPawnMover::RequestMoveByVelocity(const FVector& DesiredVelocity)
{
	if (MoverInputComponent != nullptr)
	{
		MoverInputComponent->SetMoveVelocity(DesiredVelocity);
	}
}
