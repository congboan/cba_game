// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/CBAGameplayAbility.h"
#include "InputActionValue.h"
#include "CBAGameplayAbility_EventRoutedInput.generated.h"

/**
 * 带值输入的通用转发 GA —— **唯一基类**。C++ 只承载机制，业务全部在蓝图子类。
 *
 * 谁走这条路：`InputTag.WithValue.*` 命名空间下的**全部**输入，不限于移动。
 * 分流依据是根标签 `InputTag_WithValue`，由
 * `UCBAPawnComponent_Hero::InitializePlayerInput` 按标签匹配决定，组件不认识任何具体 tag。
 * 与它平行的是「无值按钮」路径：`Input_AbilityPressed` → `DynamicSpecSourceTags` 队列。
 *
 * 当前子类：
 *   - `GA_Nero_Move_Mover`：移动意图（X=右 / Y=前，图里再交换成 X=前 / Y=右）
 *   - `GA_Nero_Look`：视角（X→AddYawInput，Y→AddPitchInput）
 *   - 未来任何带 `FInputActionValue` 的业务（瞄准、转向、载具油门…）再加蓝图子类即可
 *
 * 机制（本类负责，蓝图不可改）：
 *   - 从 `FGameplayEventData::InstancedEventData` 取 `FInputActionValue`
 *   - 调 `ApplyRoutedInput` 蓝图钩子
 *   - 立即 `EndAbility`，不占能力槽
 *
 * 触发路由**不在本类声明**：
 *   由 `UCBAAbilitySet::GiveGameplayAbilities` 在 `GiveAbility` **之前**把 InputTag 写进
 *   `Spec.DynamicAbilityTriggers`（TriggerSource = GameplayEvent），`GiveAbility` 内部
 *   再注册进 ASC 的 GameplayEvent 索引。
 *   **CDO 上的 `AbilityTriggers` 必须保持为空** —— 两处都配会让同一 TriggerTag 注册两次，
 *   语义冲突且极难排查。（此处曾误记为「触发靠 CDO 的 AbilityTriggers」，与实际相反。）
 *
 * 业务（蓝图子类负责）：
 *   Mover 轨把意图写进 `UCBAMoverInputComponent::SetMoveIntent`；
 *   CMC 轨写进 `UCBACharacterMovementComponent::AddInputVector`。
 *   本类不认识任何具体移动组件类型，也不做运行时方案判断。
 *
 * 为什么业务不进 C++：不同业务的轴语义完全不同 —— 移动要按 ControlRotation 解算成世界方向，
 * 视角直接喂给 PlayerController。沉到蓝图后，新增业务不必改 C++、不必重编译。
 *
 * 网络：LocalOnly。
 *   - `IsPredictingClient()` 对 LocalOnly 恒为 false（GameplayAbility.cpp:1951-1955 只认
 *     LocalPredicted / ServerInitiated），因此 AbilityTask 的输入回调走
 *     `ConsumeGenericReplicatedEvent` 本地消费分支，**不发 ServerSetReplicatedEvent**
 *     （AbilityTask_WaitInputPress.cpp:30-38）。
 *   - 结论：LocalOnly 能力**可以使用** WaitInputPress / WaitInputRelease 等 Task，
 *     只是这些 Task 不做网络复制。不要因为"想用 Task"就把它改成 LocalPredicted。
 *
 * 唯一硬约束：带值输入最终只允许有一条复制通道 —— Mover 的 InputCmd / CMC 的
 * MoveAutonomous。本 GA 及其子类只写意图缓存，不得自行复制位移数据，
 * 否则服务器会收到两份可能不一致的输入。
 */
UCLASS(Abstract)
class CBA_GAME_API UCBAGameplayAbility_EventRoutedInput : public UCBAGameplayAbility
{
	GENERATED_BODY()

public:
	UCBAGameplayAbility_EventRoutedInput();

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/**
	 * 业务实现点：把这一帧的带值输入交给具体系统。
	 *
	 * 参数是**原样的 `FInputActionValue`**：HeroComponent 不解算语义，只做搬运。
	 * 蓝图里用 `Break Input Action Value` 节点取值，自己决定轴约定与朝向解算。
	 *
	 * 松手时 HeroComponent 会补发一帧零值（`UCBAPawnComponent_Hero::Input_EventRoutedCompleted`
	 * → `MakeZeroInputValue`，按原 IA 的 ValueType 构造），接收方按「无输入」处理即可。
	 *
	 * C++ 刻意不给默认实现 —— 蓝图子类必须实现，否则这一帧输入会被静默丢弃。
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "CBA|Input", DisplayName = "Apply Routed Input")
	void ApplyRoutedInput(const FInputActionValue& InputValue);
};
