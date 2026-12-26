#pragma once

#include "Engine/DataAsset.h"
#include "ExperienceDefinition.generated.h"

class UExperienceActionSet;
class UExperiencePawnData;
class UGameFeatureAction;

UCLASS(BlueprintType, Const)
class EXPERIENCEFRAMEWORKRUNTIME_API UExperienceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UExperienceDefinition();

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

#if WITH_EDITORONLY_DATA
	virtual void UpdateAssetBundleData() override;
#endif

	UPROPERTY(EditDefaultsOnly, Category = "Gameplay")
	TArray<FString> GameFeaturesToEnable;

	/**
	 * 默认 PawnData。
	 *
	 * **软引用**（与 Lyra 一致）：PawnData 可能位于尚未激活的 GameFeature 里，
	 * 硬引用会在 Experience 加载时就把 GameFeature 资产拉起来，破坏隔离。
	 * 使用方需显式 `LoadSynchronous()`（授予时）或 `.Get()`（已加载过的兜底路径）。
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Gameplay")
	TSoftObjectPtr<const UExperiencePawnData> DefaultPawnData;

	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Actions")
	TArray<TObjectPtr<UGameFeatureAction>> Actions;

	UPROPERTY(EditDefaultsOnly, Category = "Gameplay")
	TArray<TObjectPtr<UExperienceActionSet>> ActionSets;
};
