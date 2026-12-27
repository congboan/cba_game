// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/CBAPlayerState.h"

#include "AbilitySystem/CBAAbilitySystemComponent.h"
#include "AbilitySystem/ExperienceAbilitySet.h"
#include "Experience/ExperienceDefinition.h"
#include "Experience/ExperienceManagerComponent.h"
#include "Experience/ExperiencePawnData.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

ACBAPlayerState::ACBAPlayerState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UCBAAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);

	// ASC 是玩家状态复制的主要载体，需要较高更新频率（Lyra 同款）
	SetNetUpdateFrequency(100.0f);
}

UAbilitySystemComponent* ACBAPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ACBAPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 与 Lyra 一致（LyraPlayerState.cpp:167-172）：ASC 的 InitializeComponent 会把 avatar 默认为
	// Owner（PlayerState 自己）——那会让首次绑定 Pawn 时 PawnExtensionComponent::InitializeAbilitySystem
	// 撞 ensure(!ExistingAvatar->HasAuthority())（ExistingAvatar=PlayerState）。这里显式把 avatar
	// 置为当前 Pawn（此时通常为 null），等 PawnExtension 再 InitAbilityActorInfo(PlayerState, Pawn)。
	check(AbilitySystemComponent);
	AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn());

	// 与 Lyra 一致：Experience 加载完成后才把 DefaultPawnData 落到 PlayerState。
	// 注意这里可能晚于 GameMode 首次 spawn（此时 GetPawnDataForController 会回退到
	// Experience 的 DefaultPawnData），所以两条路径都要保留。
	if (UWorld* World = GetWorld())
	{
		if (AGameStateBase* GameState = World->GetGameState<AGameStateBase>())
		{
			if (UExperienceManagerComponent* ExperienceComponent = GameState->FindComponentByClass<UExperienceManagerComponent>())
			{
				ExperienceComponent->CallOrRegister_OnExperienceLoaded(
					FOnExperienceLoaded::FDelegate::CreateUObject(this, &ThisClass::OnExperienceLoaded));
			}
		}
	}
}

void ACBAPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, PawnData);
}

void ACBAPlayerState::SetPawnData(const UExperiencePawnData* InPawnData)
{
	check(InPawnData);

	if (GetLocalRole() != ROLE_Authority)
	{
		return;
	}

	if (PawnData != nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("Trying to set PawnData [%s] on player state [%s] that already has valid PawnData [%s]."),
			*GetNameSafe(InPawnData), *GetNameSafe(this), *GetNameSafe(PawnData));
		return;
	}

	PawnData = InPawnData;

	// 与 Lyra 一致（LyraPlayerState.cpp:203-209）：PawnData 落地时授予能力集。
	// ASC 活在 PlayerState 上，所以授予也归这里；Pawn 只是 Avatar。
	// GiveToAbilitySystem 是 virtual —— UCBAAbilitySet 会走自己的 DynamicAbilityTriggers 路由，
	// 这里不需要知道 AbilitySet 的具体类型。
	if (AbilitySystemComponent != nullptr)
	{
		for (const UExperienceAbilitySet* AbilitySet : PawnData->AbilitySets)
		{
			if (AbilitySet != nullptr)
			{
				AbilitySet->GiveToAbilitySystem(AbilitySystemComponent, nullptr);
			}
		}
	}

	ForceNetUpdate();

	OnRep_PawnData();
}

void ACBAPlayerState::OnRep_PawnData()
{
	// 客户端拿到 PawnData 后无需额外动作：PawnExtensionComponent 在 spawn 时会读它。
	// 保留此钩子供未来（比如 UI 显示角色名）扩展。
}

void ACBAPlayerState::OnExperienceLoaded(const UExperienceDefinition* Experience)
{
	if (!IsValid(Experience))
	{
		return;
	}

	// DefaultPawnData 是软引用：PawnData 可能位于刚激活的 GameFeature 里，
	// 这里显式加载（此时 GameFeature 已由 ExperienceManager 激活完毕）。
	if (const UExperiencePawnData* LoadedPawnData = Experience->DefaultPawnData.LoadSynchronous())
	{
		SetPawnData(LoadedPawnData);
	}
}
