// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBAPawnBase.h"

#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Experience/ExperiencePawnExtensionComponent.h"
#include "GameFramework/PlayerState.h"
#include "Player/CBAPlayerController.h"
#include "Player/CBAPlayerState.h"
#include "System/ExperienceGameplayTags.h"

const FName ACBAPawnBase::NAME_ActorFeatureName(TEXT("CBA.PawnAbilityInit"));

ACBAPawnBase::ACBAPawnBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CapsuleComponent"));
	CapsuleComponent->InitCapsuleSize(42.0f, 96.0f);
	CapsuleComponent->SetCollisionProfileName(TEXT("Pawn"));
	SetRootComponent(CapsuleComponent);

	MeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(CapsuleComponent);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PawnExtensionComponent = CreateDefaultSubobject<UExperiencePawnExtensionComponent>(TEXT("PawnExtensionComponent"));
}

void ACBAPawnBase::PostInitializeComponents()
{
	// AModularPawn::PreInitializeComponents 已注册 GameFrameworkComponentReceiver；
	// 这里注册本 Pawn 自己的 init state feature。
	Super::PostInitializeComponents();

	RegisterInitStateFeature();

	PawnExtensionComponent->OnAbilitySystemInitialized_RegisterAndCall(
		FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::OnAbilitySystemInitialized));
	PawnExtensionComponent->OnAbilitySystemUninitialized_Register(
		FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::OnAbilitySystemUninitialized));
}

void ACBAPawnBase::BeginPlay()
{
	Super::BeginPlay();

	// 只监听 PawnExtension 的推进（对齐 LyraHeroComponent.cpp:211）：本类的 DataInitialized
	// 依赖它的 DataInitialized，监听 NAME_None + DataAvailable 会漏掉那一次事件。
	BindOnActorInitStateChanged(UExperiencePawnExtensionComponent::NAME_ActorFeatureName, FGameplayTag(), false);
	ensure(TryToChangeInitState(ExperienceGameplayTags::InitState_Spawned));
	CheckDefaultInitialization();
}

void ACBAPawnBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterInitStateFeature();

	Super::EndPlay(EndPlayReason);
}

bool ACBAPawnBase::CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const
{
	check(Manager);

	if (!CurrentState.IsValid() && DesiredState == ExperienceGameplayTags::InitState_Spawned)
	{
		return true;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_Spawned && DesiredState == ExperienceGameplayTags::InitState_DataAvailable)
	{
		// 与 PawnExtensionComponent 的 DataAvailable 条件保持一致：必须有控制器
		// （本地玩家或 AIController 都算），否则后续拿不到 PlayerState 也就没有 ASC。
		return GetController() != nullptr;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable && DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 等 PlayerState（ASC 载体）与 PawnExtensionComponent（PawnData）就绪
		const APlayerState* OwningPlayerState = GetPlayerState();
		// HasFeatureReachedInitState 是精确状态匹配（不是「已到达或超过」）。PawnExtension
		// 会在同一次 ContinueInitStateChain 里从 DataAvailable 一路冲到 GameplayReady，
		// 等到本类求值时 DataInitialized 已经错过 —— 两个状态都要认，否则永远 ExtReady=0。
		const bool bExtensionReady =
			Manager->HasFeatureReachedInitState(
				const_cast<ACBAPawnBase*>(this),
				UExperiencePawnExtensionComponent::NAME_ActorFeatureName,
				ExperienceGameplayTags::InitState_DataInitialized)
			|| Manager->HasFeatureReachedInitState(
				const_cast<ACBAPawnBase*>(this),
				UExperiencePawnExtensionComponent::NAME_ActorFeatureName,
				ExperienceGameplayTags::InitState_GameplayReady);
		return OwningPlayerState != nullptr && bExtensionReady;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataInitialized && DesiredState == ExperienceGameplayTags::InitState_GameplayReady)
	{
		return true;
	}

	return false;
}

void ACBAPawnBase::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState)
{
	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable
		&& DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 与 Lyra 等价：ASC 活在 PlayerState 上，Pawn 只是 Avatar。
		// 差别仅在于入口位置（Lyra 在 HeroComponent，这里在 Pawn 基类，理由见头文件）。
		APlayerState* OwningPlayerState = GetPlayerState();
		IAbilitySystemInterface* PlayerStateAsASI = Cast<IAbilitySystemInterface>(OwningPlayerState);
		if (PlayerStateAsASI == nullptr)
		{
			return;
		}

		UAbilitySystemComponent* AbilitySystemComponent = PlayerStateAsASI->GetAbilitySystemComponent();
		if (AbilitySystemComponent == nullptr)
		{
			return;
		}

		PawnExtensionComponent->InitializeAbilitySystem(AbilitySystemComponent, OwningPlayerState);
	}
}

void ACBAPawnBase::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
	if (Params.FeatureName == UExperiencePawnExtensionComponent::NAME_ActorFeatureName)
	{
		// 对齐 LyraHeroComponent.cpp:186-196：等 PawnExtension 到 DataInitialized 才重新求值。
		// 本类的 DataInitialized 判据就是「PawnExtension 到了 DataInitialized」。
		if (Params.FeatureState == ExperienceGameplayTags::InitState_DataInitialized
			|| Params.FeatureState == ExperienceGameplayTags::InitState_GameplayReady)
		{
			CheckDefaultInitialization();
		}
	}
}

void ACBAPawnBase::CheckDefaultInitialization()
{
	// 刻意不调 CheckDefaultInitializationForImplementers()：驱动方只有 PawnExtension，
	// 它负责遍历所有 implementer 并回调。本类是被驱动方，若也调会与 PawnExtension
	// 互相回调导致无限递归（栈溢出）。Lyra 的 ALyraCharacter 不实现该接口，故无此问题。

	static const TArray<FGameplayTag> StateChain =
	{
		ExperienceGameplayTags::InitState_Spawned,
		ExperienceGameplayTags::InitState_DataAvailable,
		ExperienceGameplayTags::InitState_DataInitialized,
		ExperienceGameplayTags::InitState_GameplayReady
	};

	ContinueInitStateChain(StateChain);
}

void ACBAPawnBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	PawnExtensionComponent->HandleControllerChanged();
}

void ACBAPawnBase::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// Lyra 不在 NotifyControllerChanged 里处理（它放在 OnRep_Controller + PossessedBy）。
	// 这里保留调用：HandleControllerChanged 内部幂等（只刷新 AbilityActorInfo 并推进 init state），
	// 而在服务器上 relocate/重获 Controller 时 NotifyControllerChanged 会先于复制回调触发。
	PawnExtensionComponent->HandleControllerChanged();
}

void ACBAPawnBase::OnRep_Controller()
{
	Super::OnRep_Controller();

	// 与 Lyra 的 ALyraCharacter::OnRep_Controller 对位（LyraCharacter.cpp:249-254）：
	// 客户端拿到新 Controller 后刷新 ASC 的 actor info 并推进 init state。
	PawnExtensionComponent->HandleControllerChanged();
}

void ACBAPawnBase::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	PawnExtensionComponent->HandlePlayerStateReplicated();
}

void ACBAPawnBase::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 让 init state 链继续推进；真正的输入绑定在 HeroComponent 里做
	PawnExtensionComponent->SetupPlayerInputComponent();
}

void ACBAPawnBase::OnAbilitySystemInitialized()
{
}

void ACBAPawnBase::OnAbilitySystemUninitialized()
{
}

UAbilitySystemComponent* ACBAPawnBase::GetAbilitySystemComponent() const
{
	return PawnExtensionComponent ? PawnExtensionComponent->GetAbilitySystemComponent() : nullptr;
}

ACBAPlayerState* ACBAPawnBase::GetCBAPlayerState() const
{
	return Cast<ACBAPlayerState>(GetPlayerState());
}

ACBAPlayerController* ACBAPawnBase::GetCBAPlayerController() const
{
	return Cast<ACBAPlayerController>(GetController());
}

void ACBAPawnBase::GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const
{
	if (const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent())
	{
		AbilitySystemComponent->GetOwnedGameplayTags(TagContainer);
	}
}

bool ACBAPawnBase::HasMatchingGameplayTag(FGameplayTag TagToCheck) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasMatchingGameplayTag(TagToCheck) : false;
}

bool ACBAPawnBase::HasAllMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasAllMatchingGameplayTags(TagContainer) : false;
}

bool ACBAPawnBase::HasAnyMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasAnyMatchingGameplayTags(TagContainer) : false;
}
