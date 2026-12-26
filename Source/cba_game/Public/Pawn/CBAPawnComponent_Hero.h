// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "Components/PawnComponent.h"
#include "GameplayTagContainer.h"
#include "CBAPawnComponent_Hero.generated.h"

class UAbilitySystemComponent;
class UExperienceInputConfig;
class UInputAction;
class UInputComponent;
struct FActorInitStateChangedParams;
struct FInputActionValue;

/**
 * 玩家侧组件：输入绑定。
 *
 * **数据驱动 —— 本类不含任何具体 InputTag 常量。** 绑什么、怎么绑，只来自两处数据：
 *   1. `InputConfig->AbilityInputActions` —— InputTag → InputAction 的映射表
 *   2. **InputTag 本身** —— 是否挂在 `InputTag.WithValue` 之下，决定走哪条触发通道
 *
 *   - **`InputTag.WithValue.*`**（带值）→ 每帧 `Triggered` 发 `SendGameplayEvent`，
 *     原始 `FInputActionValue` 经 `InstancedEventData` 转发；`Completed` 补一帧同类型零值。
 *     对应 GA 侧用 `AbilityTriggers` 声明（`UCBAAbilitySet` 授予时写 `DynamicAbilityTriggers`）。
 *   - **其它 InputTag**（普通）→ Lyra 原生路径：`AbilityInputTagPressed/Released`，
 *     由 ASC 的 `ProcessAbilityInput` 队列消费，支持 `OnInputTriggered` / `WhileInputActive`。
 *     对应 GA 侧靠 `DynamicSpecSourceTags` 匹配（`UExperienceAbilitySet` 授予时写入）。
 *
 * 为什么用 tag 而不是 `InputAction->ValueType` 分流：ValueType 描述「IA 输出什么形态的数据」，
 * 而路由描述「能力怎么被触发、需不需要数据」，两者正交。Axis1D 扳机可能想做按住型，
 * Boolean 也可能想读值 —— 按 ValueType 判断会静默走错。
 *
 * 新增能力只需配 InputConfig 映射 + 选对 InputTag 命名空间，本类一行不改。
 *
 * 为什么它是组件而不是 Pawn 的一部分：
 *   AI 控制的 Pawn 不需要输入绑定、不需要输入映射，也不需要玩家 UI 相关的委托。
 *   放在 Pawn 基类等于让所有 Pawn 承担玩家侧的耦合；做成可选组件后，
 *   AI 的 Pawn 蓝图不挂它即可。
 *
 * 职责边界（刻意收窄）：
 *   - 只做 InputAction → 事件的**搬运**，不解释轴值语义：不解算世界方向、不拆强度、
 *     不乘控制旋转。原始 `FInputActionValue` 原样转发，怎么解释由接收方（GA 蓝图）决定
 *   - 不含任何移动方案知识（不认识 Mover / CMC）
 *   - 相机由 GameplayCameras 负责（项目选型），这里不参与
 *
 * init state 依赖：等 Pawn 的 feature 到达 DataInitialized（ASC 已挂好、AbilitySet 已授予）
 * 之后才绑输入，否则会绑到一张空的 spec 表上。
 */
UCLASS(Blueprintable, meta = (BlueprintSpawnableComponent))
class CBA_GAME_API UCBAPawnComponent_Hero : public UPawnComponent, public IGameFrameworkInitStateInterface
{
	GENERATED_BODY()

public:
	UCBAPawnComponent_Hero(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	static const FName NAME_ActorFeatureName;

	UFUNCTION(BlueprintPure, Category = "CBA|Hero")
	static UCBAPawnComponent_Hero* FindHeroComponent(const AActor* Actor)
	{
		return Actor ? Actor->FindComponentByClass<UCBAPawnComponent_Hero>() : nullptr;
	}

	/** 输入是否已经绑定完毕（玩家控制且 init state 足够） */
	UFUNCTION(BlueprintPure, Category = "CBA|Hero")
	bool IsReadyToBindInputs() const { return bReadyToBindInputs; }

	//~ Begin IGameFrameworkInitStateInterface
	virtual FName GetFeatureName() const override { return NAME_ActorFeatureName; }
	virtual bool CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const override;
	virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) override;
	virtual void OnActorInitStateChanged(const FActorInitStateChangedParams& Params) override;
	virtual void CheckDefaultInitialization() override;
	//~ End IGameFrameworkInitStateInterface

protected:
	//~ Begin UActorComponent interface
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End UActorComponent interface

	virtual void InitializePlayerInput(UInputComponent* PlayerInputComponent);

	/** 带值路由：原始 FInputActionValue → FGameplayEventData → HandleGameplayEvent */
	void Input_EventRouted(const FInputActionValue& Value, FGameplayTag InputTag);

	/** 带值路由：松手补一帧**同类型**零值，否则下游意图缓存会保留最后一帧的值 */
	void Input_EventRoutedCompleted(const FInputActionValue& Value, FGameplayTag InputTag);

	/** 普通路由（Lyra 原生）：按下/松开交给 ASC 的 ProcessAbilityInput 队列 */
	void Input_AbilityPressed(const FInputActionValue& Value, FGameplayTag InputTag);
	void Input_AbilityReleased(const FInputActionValue& Value, FGameplayTag InputTag);

	/** 构造 FGameplayEventData + InstancedEventData 并派发（带值路由） */
	void SendInputEvent(const FGameplayTag& InputTag, const FInputActionValue& Value);

	/** 按钮类输入（普通路由）：由 ASC 的 ProcessAbilityInput 消费 */
	void SendAbilityInputTag(const FGameplayTag& InputTag, bool bPressed);

	UAbilitySystemComponent* GetOwnerAbilitySystemComponent() const;

	/**
	 * 输入映射表 **fallback**。
	 *
	 * 正常路径是从 PawnData 取（`UExperiencePawnData::InputConfig`，随角色/Experience 切换），
	 * 这里只用于临时测试或没有 PawnData 的场景。两者都为空时会打 Warning 并不绑输入。
	 */
	UPROPERTY(EditAnywhere, Category = "CBA|Input")
	TObjectPtr<const UExperienceInputConfig> InputConfig;

	bool bReadyToBindInputs = false;
};
