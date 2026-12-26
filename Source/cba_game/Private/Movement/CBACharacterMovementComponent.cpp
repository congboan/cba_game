// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/CBACharacterMovementComponent.h"

#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogCBAMovement, Log, All);

// ---------------------------------------------------------------------------
// 预测重放的「状态登记簿」。
//
// 加任何需要参与回滚的自定义状态，都必须同时改这四个地方：
//   Clear / SetMoveFor / PrepMoveFor / CanCombineWith
// 少改一个，症状是「偶发」的输入丢失或回滚后状态错误 —— 不是每帧都错。
//
// 放在 .cpp 内部：它只被本组件消费，不进公共契约。将来若出现第二个需要扩展
// saved move 的 CMC 子类，再提到 Private/Movement/ 下的内部头文件。
// ---------------------------------------------------------------------------
class FCBASavedMove : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	virtual void Clear() override;
	virtual uint8 GetCompressedFlags() const override;
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override;
	virtual void PrepMoveFor(ACharacter* C) override;

	/**
	 * 骨架位：目前没有任何逻辑写它，只用来示范「新增一个预测状态」的完整登记路径。
	 * 接第一个自定义状态（冲刺/翻滚）时从这里长出来。
	 */
	uint8 bWantsDash : 1;
};

void FCBASavedMove::Clear()
{
	Super::Clear();

	bWantsDash = 0;
}

uint8 FCBASavedMove::GetCompressedFlags() const
{
	// 基类只压两个 bit（JumpPressed / WantsToCrouch）。
	// 剩下 FLAG_Reserved_1 ~ FLAG_Reserved_6 共 6 bit 是老通道。
	// 超过 6 个状态必须改用 FCharacterNetworkMoveDataContainer，不要先占 bit 再迁移。
	return Super::GetCompressedFlags();
}

bool FCBASavedMove::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FCBASavedMove* Other = static_cast<const FCBASavedMove*>(NewMove.Get());

	// 状态不同就不能合并，否则两次语义不同的 move 被压成一次，事件会被吞掉。
	if (Other != nullptr && Other->bWantsDash != bWantsDash)
	{
		return false;
	}

	return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
}

void FCBASavedMove::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);

	// 这里从角色/组件上把本帧的自定义状态抄进快照。
	// bWantsDash = ...;
}

void FCBASavedMove::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);

	// 重放前把快照里的状态写回角色/组件。
	// 漏了这一步，重放用的是「当前」状态而不是「当时」状态。
}

// ---------------------------------------------------------------------------
// 客户端预测数据：唯一职责是产出上面那个 FSavedMove。
// ---------------------------------------------------------------------------
class FCBANetworkPredictionData_Client : public FNetworkPredictionData_Client_Character
{
public:
	typedef FNetworkPredictionData_Client_Character Super;

	explicit FCBANetworkPredictionData_Client(const UCharacterMovementComponent& ClientMovement)
		: Super(ClientMovement)
	{
	}

	virtual FSavedMovePtr AllocateNewMove() override
	{
		return FSavedMovePtr(new FCBASavedMove());
	}
};

// ---------------------------------------------------------------------------
// UCBACharacterMovementComponent
// ---------------------------------------------------------------------------

UCBACharacterMovementComponent::UCBACharacterMovementComponent()
{
	// 骨架期保持引擎默认值，不预设任何手感参数。
}

FNetworkPredictionData_Client* UCBACharacterMovementComponent::GetPredictionData_Client() const
{
	check(PawnOwner != nullptr);

	if (ClientPredictionData == nullptr)
	{
		UCBACharacterMovementComponent* MutableThis = const_cast<UCBACharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FCBANetworkPredictionData_Client(*this);
	}

	return ClientPredictionData;
}

void UCBACharacterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	Super::PhysCustom(DeltaTime, Iterations);

	// MOVE_Custom 的分支。骨架期只确认 StartNewPhysics 会走到这里，
	// 不动位移；真正接管时要自己调 SafeMoveUpdatedComponent / SlideAlongSurface。
	if (bLogMovement)
	{
		UE_LOG(LogCBAMovement, Log, TEXT("[CMC] PhysCustom SubMode=%d Iterations=%d"), CBACustomMovementMode, Iterations);
	}
}
