// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBAPawnComponent_Hero.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Components/GameFrameworkComponentManager.h"
#include "EnhancedInputComponent.h"
#include "Experience/ExperiencePawnData.h"
#include "Experience/ExperiencePawnExtensionComponent.h"
#include "Gameplay/CBAGameplayTags.h"
#include "Input/ExperienceInputConfig.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Pawn/CBAPawnBase.h"
#include "System/ExperienceGameplayTags.h"

const FName UCBAPawnComponent_Hero::NAME_ActorFeatureName(TEXT("CBA.Hero"));

UCBAPawnComponent_Hero::UCBAPawnComponent_Hero(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCBAPawnComponent_Hero::OnRegister()
{
	Super::OnRegister();

	const APawn* Pawn = GetPawn<APawn>();
	ensureAlwaysMsgf(Pawn != nullptr, TEXT("CBAPawnComponent_Hero on [%s] can only be added to Pawn actors."), *GetNameSafe(GetOwner()));

	if (Pawn)
	{
		TArray<UActorComponent*> HeroComponents;
		Pawn->GetComponents(UCBAPawnComponent_Hero::StaticClass(), HeroComponents);
		ensureAlwaysMsgf(HeroComponents.Num() == 1, TEXT("Only one CBAPawnComponent_Hero should exist on [%s]."), *GetNameSafe(GetOwner()));
	}

	RegisterInitStateFeature();
}

void UCBAPawnComponent_Hero::BeginPlay()
{
	Super::BeginPlay();

	// 只监听 Pawn 侧的推进（对齐 LyraHeroComponent.cpp:211）：本类的 DataInitialized
	// 依赖 ACBAPawnBase 的 DataInitialized，监听 NAME_None + DataAvailable 会漏掉那一次事件。
	BindOnActorInitStateChanged(ACBAPawnBase::NAME_ActorFeatureName, FGameplayTag(), false);

	ensure(TryToChangeInitState(ExperienceGameplayTags::InitState_Spawned));
	CheckDefaultInitialization();
}

void UCBAPawnComponent_Hero::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterInitStateFeature();

	Super::EndPlay(EndPlayReason);
}

bool UCBAPawnComponent_Hero::CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const
{
	check(Manager);

	const APawn* Pawn = GetPawn<APawn>();

	if (!CurrentState.IsValid() && DesiredState == ExperienceGameplayTags::InitState_Spawned)
	{
		return Pawn != nullptr;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_Spawned && DesiredState == ExperienceGameplayTags::InitState_DataAvailable)
	{
		// 只有被控制器接管、且是本地玩家的 Pawn 才需要绑输入
		if (!Pawn || !Pawn->IsLocallyControlled())
		{
			return false;
		}

		// 本地受控时 InputComponent 必须已就绪（对齐 LyraHeroComponent.cpp:116-125）。
		// 它由 PawnClientRestart 创建，晚于 PossessedBy；不在这里卡住的话，
		// DataInitialized 那一步会拿到 nullptr 而跳过绑定，而 init state 不回退 ——
		// InitializePlayerInput 将永久错过唯一一次调用机会。
		if (Pawn->InputComponent == nullptr)
		{
			return false;
		}

		return Pawn->GetController() != nullptr;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable && DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 必须等 Pawn 到 DataInitialized —— 那一步才把 ASC 挂到 Avatar 上
		if (!Pawn || !Pawn->IsLocallyControlled())
		{
			return false;
		}

		// 同为精确状态匹配：Pawn 也可能在同一次推进里越过 DataInitialized，
		// 两个状态都要认（见 CBAPawnBase.cpp 里的同源说明）。
		return Manager->HasFeatureReachedInitState(
				const_cast<APawn*>(Pawn),
				ACBAPawnBase::NAME_ActorFeatureName,
				ExperienceGameplayTags::InitState_DataInitialized)
			|| Manager->HasFeatureReachedInitState(
				const_cast<APawn*>(Pawn),
				ACBAPawnBase::NAME_ActorFeatureName,
				ExperienceGameplayTags::InitState_GameplayReady);
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataInitialized && DesiredState == ExperienceGameplayTags::InitState_GameplayReady)
	{
		return true;
	}

	return false;
}

void UCBAPawnComponent_Hero::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState)
{
	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable
		&& DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 与 Lyra 相同位置：DataInitialized 时绑定输入（此时 ASC 已就绪、AbilitySet 已授予）
		APawn* Pawn = GetPawn<APawn>();
		if (Pawn && Pawn->InputComponent)
		{
			InitializePlayerInput(Pawn->InputComponent);
		}
	}
}

void UCBAPawnComponent_Hero::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
	if (Params.FeatureName == ACBAPawnBase::NAME_ActorFeatureName)
	{
		// 对齐 LyraHeroComponent.cpp:186-196：等 Pawn 到 DataInitialized 才重新求值。
		if (Params.FeatureState == ExperienceGameplayTags::InitState_DataInitialized
			|| Params.FeatureState == ExperienceGameplayTags::InitState_GameplayReady)
		{
			CheckDefaultInitialization();
		}
	}
}

void UCBAPawnComponent_Hero::CheckDefaultInitialization()
{
	// 刻意不调 CheckDefaultInitializationForImplementers()：那是「驱动方」组件（PawnExtension）
	// 的职责，它会遍历所有其他 implementer 并回调它们的 CheckDefaultInitialization。
	// 本组件是被驱动方，若也调它，就会和 PawnExtension 互相回调，导致无限递归直至栈溢出。
	// Lyra 的 ULyraHeroComponent 同样不调（LyraHeroComponent.cpp:198-204）。

	static const TArray<FGameplayTag> StateChain =
	{
		ExperienceGameplayTags::InitState_Spawned,
		ExperienceGameplayTags::InitState_DataAvailable,
		ExperienceGameplayTags::InitState_DataInitialized,
		ExperienceGameplayTags::InitState_GameplayReady
	};

	ContinueInitStateChain(StateChain);
}

void UCBAPawnComponent_Hero::InitializePlayerInput(UInputComponent* PlayerInputComponent)
{
	if (bReadyToBindInputs)
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (EnhancedInputComponent == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[%s] InputComponent 不是 UEnhancedInputComponent（检查 DefaultInputComponentClass），输入不会被绑定。"),
			*GetNameSafe(GetOwner()));
		return;
	}

	// InputConfig 优先取 **PawnData**（与 Lyra 一致：Experience 驱动的数据源，随角色切换而变），
	// 组件上的 EditAnywhere 仅作 fallback（临时测试 / 没有 PawnData 的场景）。
	const UExperienceInputConfig* ResolvedInputConfig = InputConfig;
	if (const APawn* Pawn = GetPawn<APawn>())
	{
		if (const UExperiencePawnExtensionComponent* PawnExtComp =
				UExperiencePawnExtensionComponent::FindPawnExtensionComponent(Pawn))
		{
			if (const UExperiencePawnData* PawnData = PawnExtComp->GetPawnData<UExperiencePawnData>())
			{
				if (PawnData->InputConfig != nullptr)
				{
					ResolvedInputConfig = PawnData->InputConfig;
				}
			}
		}
	}

	if (ResolvedInputConfig == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[%s] 找不到 InputConfig：PawnData->InputConfig 与组件上的 InputConfig 都为空，输入不会被绑定。"),
			*GetNameSafe(GetOwner()));
		return;
	}

	UAbilitySystemComponent* AbilitySystemComponent = GetOwnerAbilitySystemComponent();
	if (AbilitySystemComponent == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[%s] 绑输入时 ASC 尚未就绪（Pawn 的 ASC 通常来自 PlayerState），输入不会被绑定。"),
			*GetNameSafe(GetOwner()));
		return;
	}

	// ---- 分流依据是 InputTag 的命名空间，不是 IA 的 ValueType ----
	//   InputTag.WithValue.*  → GameplayEvent 路由（payload 为 FInputActionValue）
	//   其它 InputTag         → Lyra 原生 InputTag 队列（DynamicSpecSourceTags）
	// 路由由数据声明，HeroComponent 不认识任何具体 tag。
	for (const FExperienceInputAction& Action : ResolvedInputConfig->AbilityInputActions)
	{
		if (Action.InputAction == nullptr || !Action.InputTag.IsValid())
		{
			continue;
		}

		if (Action.InputTag.MatchesTag(CBAGameplayTags::InputTag_WithValue))
		{
			// 带值：每帧把原始 FInputActionValue 塞进 FGameplayEventData 转发出去
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Triggered,
				this, &ThisClass::Input_EventRouted, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Completed,
				this, &ThisClass::Input_EventRoutedCompleted, Action.InputTag);
		}
		else
		{
			// 普通：Lyra 原路径，靠 DynamicSpecSourceTags 匹配 spec
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Triggered,
				this, &ThisClass::Input_AbilityPressed, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Completed,
				this, &ThisClass::Input_AbilityReleased, Action.InputTag);
		}
	}

	bReadyToBindInputs = true;
}

namespace
{
	/** 按原 IA 的值类型构造零值，保证松手帧与正常帧的 ValueType 一致 */
	FInputActionValue MakeZeroInputValue(EInputActionValueType ValueType)
	{
		switch (ValueType)
		{
		case EInputActionValueType::Boolean:
			return FInputActionValue(false);

		case EInputActionValueType::Axis1D:
			return FInputActionValue(0.0f);

		case EInputActionValueType::Axis2D:
			return FInputActionValue(FVector2D::ZeroVector);

		case EInputActionValueType::Axis3D:
			return FInputActionValue(FVector::ZeroVector);

		default:
			break;
		}

		return FInputActionValue();
	}
}

void UCBAPawnComponent_Hero::Input_EventRouted(const FInputActionValue& Value, FGameplayTag InputTag)
{
	SendInputEvent(InputTag, Value);
}

void UCBAPawnComponent_Hero::Input_EventRoutedCompleted(const FInputActionValue& Value, FGameplayTag InputTag)
{
	// 松手必须补一帧零值：GameplayEvent 只在 Triggered 时发，不补的话下游
	//（Mover 的意图缓存 / CMC 的 ControlInputVector）会保留最后一帧的值，角色会一直走。
	// 零值沿用原 IA 的 ValueType —— 否则接收方按固定类型取值会断言失败。
	SendInputEvent(InputTag, MakeZeroInputValue(Value.GetValueType()));
}

void UCBAPawnComponent_Hero::Input_AbilityPressed(const FInputActionValue& Value, FGameplayTag InputTag)
{
	SendAbilityInputTag(InputTag, /*bPressed*/ true);
}

void UCBAPawnComponent_Hero::Input_AbilityReleased(const FInputActionValue& Value, FGameplayTag InputTag)
{
	SendAbilityInputTag(InputTag, /*bPressed*/ false);
}

UAbilitySystemComponent* UCBAPawnComponent_Hero::GetOwnerAbilitySystemComponent() const
{
	const APawn* Pawn = GetPawn<APawn>();
	const IAbilitySystemInterface* PawnAsASI = Cast<IAbilitySystemInterface>(Pawn);
	return PawnAsASI ? PawnAsASI->GetAbilitySystemComponent() : nullptr;
}

void UCBAPawnComponent_Hero::SendAbilityInputTag(const FGameplayTag& InputTag, bool bPressed)
{
	UCBAAbilitySystemComponent* CBAAbilitySystemComponent =
		Cast<UCBAAbilitySystemComponent>(GetOwnerAbilitySystemComponent());

	if (CBAAbilitySystemComponent == nullptr)
	{
		return;
	}

	if (bPressed)
	{
		CBAAbilitySystemComponent->AbilityInputTagPressed(InputTag);
	}
	else
	{
		CBAAbilitySystemComponent->AbilityInputTagReleased(InputTag);
	}
}

void UCBAPawnComponent_Hero::SendInputEvent(const FGameplayTag& InputTag, const FInputActionValue& Value)
{
	UAbilitySystemComponent* AbilitySystemComponent = GetOwnerAbilitySystemComponent();
	if (AbilitySystemComponent == nullptr)
	{
		// ASC 还没挂上：说明 init state 链没走完，绑输入时机不对
		return;
	}

	FGameplayEventData Payload;
	Payload.EventTag = InputTag;
	Payload.Instigator = GetPawn<APawn>();

	// FInputActionValue 不是 POD，但 TStructOpsTypeTraits 的 WithCopy 默认是
	// !TIsPODType（StructOpsTypeTraits.h:17）→ FInstancedStruct 复制时走
	// CppStructOps->Copy（C++ 拷贝赋值），不是属性反射，所以 Value/ValueType
	// 能完整穿过 HandleGameplayEvent 内部的 FGameplayEventData 拷贝
	// （AbilitySystemComponent_Abilities.cpp:2523）。
	FInputActionValue& StoredValue = Payload.InstancedEventData.InitializeAs<FInputActionValue>();
	StoredValue = Value;

	AbilitySystemComponent->HandleGameplayEvent(InputTag, &Payload);
}
