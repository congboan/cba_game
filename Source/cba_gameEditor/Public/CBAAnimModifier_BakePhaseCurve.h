// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AnimationModifier.h"
#include "CBAAnimModifier_BakePhaseCurve.generated.h"

class UAnimSequence;

/**
 * 从脚步 Notify 生成 Phase 曲线（步态相位，±1 交替三角波）。
 *
 * 数据来源：动画上由 UFootstepAnimEventsModifier（引擎 AnimationModifierLibrary 插件）
 * 生成的脚步 Notify，默认落在 "FootAnimEvents" 轨道。不再自己采样骨骼找最低点 ——
 * 引擎的 FootBoneSpeed 判据比「全局最低 Z」更接近真实接触时刻，且能识别多次落地。
 *
 * 曲线形状（与 GASP 一致，**不是** 0→1 单调上升）：
 *   每个 Notify 时刻插一个 key，值在 +1 / -1 之间交替，相邻 key 之间线性插值成三角波。
 *
 * 为什么不用 0→1 单调：
 *   单调曲线在循环末尾必须回到 0，要求「动画长度 == 整数个步态周期」才闭合。实测
 *   AS_Nero_Walk_loop 差 2 帧、AS_Nero_Jog_loop 差 3 帧，归一化后首尾仍差 0.069。
 *   三角波不追求首尾数值相等，而是保证「任意时刻的取值正确反映所处步态位置」，
 *   位置信息编码在「值 + 斜率方向」里，与循环闭合无关。
 *
 * 为什么首尾各外推一个 key：
 *   UE 曲线在第一个 key 之前是常量外插。若第一个 key 放在首个 Notify 时刻，动画
 *   开头那段会退化成常量、丢失位置信息。外推一个完整间隔后，[0, PlayLength]
 *   全程都落在斜坡上（GASP 的 Phase 同样在 -0.394 / 4.0265 处留了边界 key）。
 *
 * 与 Schema 的配套：PSS_Default_Mover 有两个 Phase 通道，sampleTimeOffset 分别
 * 是 0 和 -1/30s。三角波在同一个数值上对应两个位置（上升沿 / 下降沿），单标量
 * 区分不了，靠相隔一帧的第二次采样从斜率方向判断分支。因此本曲线必须保持
 * ±1 交替，不能改成单调。
 *
 * 本类属于编辑器模块 cba_gameEditor，不进游戏包。
 */
UCLASS(meta = (DisplayName = "CBA: Bake Phase Curve From Footstep Notifies"))
class CBA_GAMEEDITOR_API UCBABakePhaseCurveModifier : public UAnimationModifier
{
	GENERATED_BODY()

public:
	//~ Begin UAnimationModifier
	virtual void OnApply_Implementation(UAnimSequence* AnimationSequence) override;
	virtual void OnRevert_Implementation(UAnimSequence* AnimationSequence) override;
	//~ End UAnimationModifier

	/**
	 * 核心实现：读脚步 Notify 并写入 Phase 三角波。
	 * OnApply 与 MCP Toolset 共用此函数，避免两套逻辑。
	 *
	 * @param InNotifyTrackName 只处理该轨道上的 Notify；传 NAME_None 表示不过滤
	 * @param OutMessage        人类可读的结果说明（成功或跳过的原因）
	 * @return 是否写入了曲线
	 */
	static bool BakeForSequence(
		UAnimSequence* AnimationSequence,
		FName InCurveName,
		FName InNotifyTrackName,
		FString& OutMessage);

protected:
	/** 生成的曲线名；必须与 Schema 里 Curve 通道的 CurveName 一致 */
	UPROPERTY(EditAnywhere, Category = "CBA|Phase")
	FName CurveName = TEXT("Phase");

	/** 脚步 Notify 所在的轨道名（UFootstepAnimEventsModifier 的默认输出轨道） */
	UPROPERTY(EditAnywhere, Category = "CBA|Phase")
	FName NotifyTrackName = TEXT("FootAnimEvents");
};
