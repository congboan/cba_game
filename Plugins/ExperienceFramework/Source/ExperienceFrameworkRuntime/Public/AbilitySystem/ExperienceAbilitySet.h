#pragma once

#include "ActiveGameplayEffectHandle.h"
#include "AttributeSet.h"
#include "Engine/DataAsset.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "ExperienceAbilitySet.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct FExperienceAbilitySet_GameplayAbility
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Ability")
	TSubclassOf<UGameplayAbility> Ability;

	UPROPERTY(EditDefaultsOnly, Category = "Ability")
	int32 AbilityLevel = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Ability", meta = (Categories = "InputTag"))
	FGameplayTag InputTag;
};

USTRUCT(BlueprintType)
struct FExperienceAbilitySet_GameplayEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Effect")
	TSubclassOf<UGameplayEffect> GameplayEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Effect")
	float EffectLevel = 1.0f;
};

USTRUCT(BlueprintType)
struct FExperienceAbilitySet_AttributeSet
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Attribute")
	TSubclassOf<UAttributeSet> AttributeSet;
};

USTRUCT(BlueprintType)
struct EXPERIENCEFRAMEWORKRUNTIME_API FExperienceAbilitySet_GrantedHandles
{
	GENERATED_BODY()

public:
	// 这些方法在插件模块外也会被调用（如项目侧 UCBAAbilitySet 重写授予逻辑），
	// 必须导出，否则跨模块链接报 LNK2019。
	void AddAbilitySpecHandle(const FGameplayAbilitySpecHandle& Handle);
	void AddGameplayEffectHandle(const FActiveGameplayEffectHandle& Handle);
	void AddAttributeSet(UAttributeSet* Set);
	void TakeFromAbilitySystem(UAbilitySystemComponent* AbilitySystemComponent);

protected:
	UPROPERTY()
	TArray<FGameplayAbilitySpecHandle> AbilitySpecHandles;

	UPROPERTY()
	TArray<FActiveGameplayEffectHandle> GameplayEffectHandles;

	UPROPERTY()
	TArray<TObjectPtr<UAttributeSet>> GrantedAttributeSets;
};

UCLASS(BlueprintType, Const)
class EXPERIENCEFRAMEWORKRUNTIME_API UExperienceAbilitySet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UExperienceAbilitySet(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/**
	 * 授予本 Set 内的属性集 / 能力 / 效果。
	 *
	 * 三段逻辑各自 virtual，子类只需重写关心的那一段（例如 `UCBAAbilitySet` 只重写
	 * `GiveGameplayAbilities`，把 InputTag 绑到 DynamicAbilityTriggers 而不是 DynamicSpecSourceTags）。
	 * 调用方按 `UExperiencePawnData::AbilitySets` 遍历即可，无需向下转型。
	 */
	virtual void GiveToAbilitySystem(UAbilitySystemComponent* AbilitySystemComponent, FExperienceAbilitySet_GrantedHandles* OutGrantedHandles, UObject* SourceObject = nullptr) const;

protected:
	/** 授予 AttributeSet。默认实现：逐个 NewObject + AddAttributeSetSubobject */
	virtual void GiveAttributeSets(UAbilitySystemComponent* AbilitySystemComponent, FExperienceAbilitySet_GrantedHandles* OutGrantedHandles) const;

	/**
	 * 授予 GameplayAbility。
	 * 默认实现：把 InputTag 写进 `DynamicSpecSourceTags`，由 AbilityInputTagPressed 触发（dynamic tag 语义）。
	 */
	virtual void GiveGameplayAbilities(UAbilitySystemComponent* AbilitySystemComponent, FExperienceAbilitySet_GrantedHandles* OutGrantedHandles, UObject* SourceObject) const;

	/** 授予 GameplayEffect。默认实现：ApplyGameplayEffectToSelf */
	virtual void GiveGameplayEffects(UAbilitySystemComponent* AbilitySystemComponent, FExperienceAbilitySet_GrantedHandles* OutGrantedHandles) const;

	UPROPERTY(EditDefaultsOnly, Category = "Gameplay Abilities", meta = (TitleProperty = "Ability"))
	TArray<FExperienceAbilitySet_GameplayAbility> GrantedGameplayAbilities;

	UPROPERTY(EditDefaultsOnly, Category = "Gameplay Effects", meta = (TitleProperty = "GameplayEffect"))
	TArray<FExperienceAbilitySet_GameplayEffect> GrantedGameplayEffects;

	UPROPERTY(EditDefaultsOnly, Category = "Attribute Sets", meta = (TitleProperty = "AttributeSet"))
	TArray<FExperienceAbilitySet_AttributeSet> GrantedAttributes;
};
