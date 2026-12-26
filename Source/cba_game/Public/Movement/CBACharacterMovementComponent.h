// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "CBACharacterMovementComponent.generated.h"

/**
 * CMC 轨的移动组件。
 *
 * 与 Mover 轨刻意**不共用任何东西**：两套并行实现同一功能，差异本身是学习目标。
 *
 * 这里只落 CMC 的三层扩展点骨架：
 *   1. 状态登记：GetPredictionData_Client + FSavedMove 子类（本文件 .cpp 内定义）
 *   2. 物理结算：PhysCustom（MOVE_Custom 分支）
 *   3. 校正：暂不覆写 ServerCheckClientError，等有真实误差要观察时再加
 *
 * 刻意不做的事：
 *   - 不预设手感参数（默认值全交给引擎），参数对照表在功能逐个实现时再填
 *   - 不实现任何"方案无关"接口：输入由 `UCBAGameplayAbility_EventRoutedInput` 的**蓝图子类**
 *     直接调 AddInputVector（C++ 侧只有那一个带值输入基类，不认识本组件类型）
 */
UCLASS()
class CBA_GAME_API UCBACharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UCBACharacterMovementComponent();

	//~ Begin UCharacterMovementComponent
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	//~ End

	/** MOVE_Custom 的子模式编号。注意它走属性复制，不随 move RPC 逐帧过去。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|Movement")
	uint8 CBACustomMovementMode = 0;

	/** 每次结算后打印移动模式/速度/位置，用来确认漏斗跑到了。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CBA|Movement")
	bool bLogMovement = false;
};
