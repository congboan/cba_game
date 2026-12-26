#pragma once

#include "GameFramework/WorldSettings.h"
#include "ExperienceWorldSettings.generated.h"

class UExperienceDefinition;

UCLASS()
class EXPERIENCEFRAMEWORKRUNTIME_API AExperienceWorldSettings : public AWorldSettings
{
	GENERATED_BODY()

public:
	AExperienceWorldSettings(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	FPrimaryAssetId GetDefaultGameplayExperience() const;

protected:
	/**
	 * 本关卡默认的 Experience。
	 *
	 * **类引用**（与 Lyra `LyraWorldSettings.h:35` 一致）：指向 **DataAsset 蓝图** 的
	 * `_C` 类（例如 `B_ShooterGame_Elimination_C`），而不是 DataAsset 实例。
	 * `UPrimaryDataAsset` 自带 `Blueprintable`，所以 `UExperienceDefinition` 可以直接派生蓝图。
	 *
	 * `GetDefaultGameplayExperience()` 用 `ToSoftObjectPath()` 取类路径，
	 * `GetPrimaryAssetIdForPath` 会归到蓝图资产的 `Blueprint:` 类型上。
	 *
	 * 属性可见性用 `EditAnywhere` 而非 Lyra 的 `EditDefaultsOnly`：WorldSettings 是每关卡
	 * 一个实例，`EditDefaultsOnly` 会被 `CPF_DisableEditOnInstance` 挡住，导致脚本无法写入。
	 */
	UPROPERTY(EditAnywhere, Category = "GameMode")
	TSoftClassPtr<UExperienceDefinition> DefaultGameplayExperience;

public:
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditDefaultsOnly, Category = "PIE")
	bool bForceStandaloneNetMode = false;
#endif
};
