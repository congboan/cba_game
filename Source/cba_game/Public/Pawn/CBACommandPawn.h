// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Pawn/CBAPawnBase.h"
#include "CBACommandPawn.generated.h"

class UCBAPawnComponent_Hero;
class UCBASelectionComponent;
class UGameplayCameraComponent;

/**
 * 受控对象外壳（CommandPawn）。
 *
 * 玩家侧「选中单位 → 下指令」的不可见指挥壳，本身不是局内单位，也不含任何具体玩法：
 *  - ASC 走 Lyra 模型：ASC 在 PlayerState 上，本类**不覆写** ASC / init state
 *    （继承 ACBAPawnBase 路径：PlayerState ASC → PawnExtensionComponent->InitializeAbilitySystem）；
 *    控制能力集 AS_Control 经 PawnData->AbilitySets 授予 PlayerState ASC；
 *  - HeroComponent（输入绑定）、GameplayCameraComponent（相机组件挂在对象上）；
 *  - SelectionComponent（选中名单，纯客户端本地状态、不复制；GA_Select_AS 与后续 UI / 技能 GA 共享读写）。
 *
 * 命令下发不在本类：走 GA_ContextCommand_AS（LocalPredicted，基类 UCBAGameplayAbility_Command）+ IssueCommand
 * （GAS TargetData RPC / 权威端即时分发）。本类不提供命令对象 / 队列 / 派发器。
 *
 * 不带移动组件：推屏由 GA_CameraEdgeScroll 直接改本 Actor 位置（bReplicateMovement=false，纯本地）。
 * 会走的局内单位是独立 Actor，自己带移动组件（`UCharacterMoverComponent` +
 * `UCBAMoverInputComponent`）；命令移动由单位 StateTree 任务写 `SetMoveTarget`。
 *
 * 相机：GameplayCameras 是数据驱动资产（CameraAsset → CameraDirector → CameraRig）；
 * 本类只挂组件。朝向固定由 CameraRig 的 SetRotationCameraNode 决定；缩放由 GA 写相机变量
 * （UVector3dCameraVariable，当前 CV_BoomOffset）完成，不写相机 C++。
 */
UCLASS(Abstract, Blueprintable)
class CBA_GAME_API ACBACommandPawn : public ACBAPawnBase
{
	GENERATED_BODY()

public:
	ACBACommandPawn(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UGameplayCameraComponent* GetGameplayCameraComponent() const { return CameraComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UCBAPawnComponent_Hero* GetHeroComponent() const { return HeroComponent; }

	UFUNCTION(BlueprintPure, Category = "CBA|Command")
	UCBASelectionComponent* GetSelectionComponent() const { return SelectionComponent; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Input")
	TObjectPtr<UCBAPawnComponent_Hero> HeroComponent;

	/** 选中名单（本地状态、不复制；GA_Select_AS 写入，UI / 后续技能目标 GA 读取） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Selection")
	TObjectPtr<UCBASelectionComponent> SelectionComponent;

	/** 相机组件挂在对象上；镜头行为全部由 CameraAsset / CameraRig 与 GA 写的相机变量决定 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CBA|Command|Camera")
	TObjectPtr<UGameplayCameraComponent> CameraComponent;
};
