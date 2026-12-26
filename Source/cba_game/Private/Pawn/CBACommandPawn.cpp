// Copyright Epic Games, Inc. All Rights Reserved.

#include "Pawn/CBACommandPawn.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"
#include "AbilitySystem/ExperienceAbilitySet.h"
#include "Components/CapsuleComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "GameFramework/GameplayCameraComponent.h"
#include "Pawn/CBAPawnComponent_Hero.h"
#include "System/ExperienceGameplayTags.h"

ACBACommandPawn::ACBACommandPawn(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UCBAAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);

	// 与 Lyra 的自持 ASC 变体一致：Mixed
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	HeroComponent = CreateDefaultSubobject<UCBAPawnComponent_Hero>(TEXT("HeroComponent"));

	CameraComponent = CreateDefaultSubobject<UGameplayCameraComponent>(TEXT("GameplayCameraComponent"));
	CameraComponent->SetupAttachment(CapsuleComponent);
}

UAbilitySystemComponent* ACBACommandPawn::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ACBACommandPawn::CanChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) const
{
	check(Manager);

	if (!CurrentState.IsValid() && DesiredState == ExperienceGameplayTags::InitState_Spawned)
	{
		return true;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_Spawned && DesiredState == ExperienceGameplayTags::InitState_DataAvailable)
	{
		// 与基类一致：被控制器接管才继续（本地玩家或 AI 控制器都算）
		return GetController() != nullptr;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable && DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 自持 ASC：不要求 PlayerState / PawnExtension 就绪
		return AbilitySystemComponent != nullptr;
	}

	if (CurrentState == ExperienceGameplayTags::InitState_DataInitialized && DesiredState == ExperienceGameplayTags::InitState_GameplayReady)
	{
		return true;
	}

	return false;
}

void ACBACommandPawn::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState)
{
	if (CurrentState == ExperienceGameplayTags::InitState_DataAvailable
		&& DesiredState == ExperienceGameplayTags::InitState_DataInitialized)
	{
		// 自持 ASC：Owner 与 Avatar 都是自己；经 PawnExtension 初始化以广播 OnAbilitySystemInitialized
		// （HeroComponent 的输入绑定等 Pawn 到 DataInitialized 之后才发生）
		PawnExtensionComponent->InitializeAbilitySystem(AbilitySystemComponent, this);
	}
}

void ACBACommandPawn::OnAbilitySystemInitialized()
{
	Super::OnAbilitySystemInitialized();

	if (!HasAuthority() || AbilitySystemComponent == nullptr)
	{
		return;
	}

	// 与 PlayerState 的 SetPawnData 同型：在 ASC 就绪的权威路径上授予本对象的能力集
	for (const UExperienceAbilitySet* AbilitySet : AbilitySets)
	{
		if (AbilitySet != nullptr)
		{
			AbilitySet->GiveToAbilitySystem(AbilitySystemComponent, nullptr);
		}
	}
}
