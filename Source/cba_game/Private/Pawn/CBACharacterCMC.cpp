// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBACharacterCMC.h"

#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Experience/ExperiencePawnExtensionComponent.h"
#include "GameFramework/PlayerState.h"
#include "Movement/CBACharacterMovementComponent.h"
#include "Player/CBAPlayerController.h"
#include "Player/CBAPlayerState.h"
#include "System/ExperienceGameplayTags.h"

const FName ACBACharacterCMC::NAME_ActorFeatureName(TEXT("CBA.CharacterCMCInit"));

ACBACharacterCMC::ACBACharacterCMC(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCBACharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	// 刻意保持 ACharacter 的胶囊尺寸与 Mesh 相对位置（34/88）。
	// 改胶囊要同步改 Mesh 的 Z 偏移，否则脚会离地 —— 等做物理对比实验时再一起改。
	// 手感参数同理：此处不预设，全部交给引擎默认值，逐个功能实现时再填对照表。

	PawnExtensionComponent = CreateDefaultSubobject<UExperiencePawnExtensionComponent>(TEXT("PawnExtensionComponent"));
}

UCBACharacterMovementComponent* ACBACharacterCMC::GetCBACharacterMovement() const
{
	return Cast<UCBACharacterMovementComponent>(GetCharacterMovement());
}

void ACBACharacterCMC::PostInitializeComponents()
{
	// AModularCharacter 的父链已注册 GameFrameworkComponentReceiver；
	// 这里注册本 Character 自己的 init state feature。
	Super::PostInitializeComponents();

	RegisterInitStateFeature();

	PawnExtensionComponent->OnAbilitySystemInitialized_RegisterAndCall(
		FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::OnAbilitySystemInitialized));
	PawnExtensionComponent->OnAbilitySystemUninitialized_Register(
		FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::OnAbilitySystemUninitialized));
}

void ACBACharacterCMC::BeginPlay()
{
	Super::BeginPlay();

	BindOnActorInitStateChanged(NAME_None, FGameplayTag(), false);
	ensure(TryToChangeInitState(ExperienceGameplayTags::InitState_Spawned));
	CheckDefaultInitialization();
}

void ACBACharacterCMC::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterInitStateFeature();

	Super::EndPlay(EndPlayReason);
}

bool ACBACharacterCMC::CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const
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
		return OwningPlayerState != nullptr
			&& Manager->HasFeatureReachedInitState(const_cast<ACBACharacterCMC*>(this), UExperiencePawnExtensionComponent::NAME_ActorFeatureName, ExperienceGameplayTags::InitState_DataInitialized);
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataInitialized && DesiredState == ExperienceGameplayTags::InitState_GameplayReady)
	{
		return true;
	}

	return false;
}

void ACBACharacterCMC::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState)
{
	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable
		&& DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// ASC 活在 PlayerState 上，Character 只是 Avatar。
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

void ACBACharacterCMC::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
	if (Params.FeatureName != NAME_ActorFeatureName)
	{
		if (Params.FeatureState == ExperienceGameplayTags::InitState_DataAvailable)
		{
			CheckDefaultInitialization();
		}
	}
}

void ACBACharacterCMC::CheckDefaultInitialization()
{
	// 刻意不调 CheckDefaultInitializationForImplementers()：驱动方只有 PawnExtension，
	// 它负责遍历所有 implementer 并回调。本类是被驱动方，若也调会与 PawnExtension
	// 互相回调导致无限递归（栈溢出）。

	static const TArray<FGameplayTag> StateChain =
	{
		ExperienceGameplayTags::InitState_Spawned,
		ExperienceGameplayTags::InitState_DataAvailable,
		ExperienceGameplayTags::InitState_DataInitialized,
		ExperienceGameplayTags::InitState_GameplayReady
	};

	ContinueInitStateChain(StateChain);
}

void ACBACharacterCMC::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	PawnExtensionComponent->HandleControllerChanged();
}

void ACBACharacterCMC::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// HandleControllerChanged 内部幂等；服务器 relocate/重获 Controller 时
	// NotifyControllerChanged 会先于复制回调触发，所以这里也要调。
	PawnExtensionComponent->HandleControllerChanged();
}

void ACBACharacterCMC::OnRep_Controller()
{
	Super::OnRep_Controller();

	PawnExtensionComponent->HandleControllerChanged();
}

void ACBACharacterCMC::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	PawnExtensionComponent->HandlePlayerStateReplicated();
}

void ACBACharacterCMC::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 让 init state 链继续推进；真正的输入绑定在 HeroComponent 里做
	PawnExtensionComponent->SetupPlayerInputComponent();
}

void ACBACharacterCMC::OnAbilitySystemInitialized()
{
}

void ACBACharacterCMC::OnAbilitySystemUninitialized()
{
}

UAbilitySystemComponent* ACBACharacterCMC::GetAbilitySystemComponent() const
{
	return PawnExtensionComponent ? PawnExtensionComponent->GetAbilitySystemComponent() : nullptr;
}

ACBAPlayerState* ACBACharacterCMC::GetCBAPlayerState() const
{
	return Cast<ACBAPlayerState>(GetPlayerState());
}

ACBAPlayerController* ACBACharacterCMC::GetCBAPlayerController() const
{
	return Cast<ACBAPlayerController>(GetController());
}

void ACBACharacterCMC::GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const
{
	if (const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent())
	{
		AbilitySystemComponent->GetOwnedGameplayTags(TagContainer);
	}
}

bool ACBACharacterCMC::HasMatchingGameplayTag(FGameplayTag TagToCheck) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasMatchingGameplayTag(TagToCheck) : false;
}

bool ACBACharacterCMC::HasAllMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasAllMatchingGameplayTags(TagContainer) : false;
}

bool ACBACharacterCMC::HasAnyMatchingGameplayTags(const FGameplayTagContainer& TagContainer) const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	return AbilitySystemComponent ? AbilitySystemComponent->HasAnyMatchingGameplayTags(TagContainer) : false;
}
