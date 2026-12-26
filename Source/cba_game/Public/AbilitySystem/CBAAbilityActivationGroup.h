// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CBAAbilityActivationGroup.generated.h"

/**
 * 激活组：同组能力的互斥关系。
 *
 * 与 AAF 的 EAssemblyAbilityActivationPolicy 是不同维度：
 *   - ActivationPolicy 决定「何时激活」
 *   - ActivationGroup 决定「激活后能否与其它能力共存」
 *
 * 之所以放在 ASC 层而不是 AAF：AAF 的 specs/aaf-named-slots.md 明确把激活组列为暂缓项
 * （当时的判断是 CancelAbilitiesWithTags 已覆盖粒度）。放到 ASC 层后，
 * AAF 的数据驱动 GA 与手写 GA 都能用，不需改插件。
 */
UENUM(BlueprintType)
enum class ECBAAbilityActivationGroup : uint8
{
	/** 永不阻塞，也不取消别人 */
	Independent,

	/** 独占，但可被同组其它能力替换 */
	Exclusive_Replaceable,

	/** 独占，且阻塞同组能力进入 */
	Exclusive_Blocking,

	MAX UMETA(Hidden)
};
