// Copyright Epic Games, Inc. All Rights Reserved.

#include "CBAAnimModifier_BakePhaseCurve.h"

#include "Animation/AnimData/CurveIdentifier.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimSequence.h"

DEFINE_LOG_CATEGORY_STATIC(LogCBAPhaseCurve, Log, All);

namespace CBAPhaseCurvePrivate
{
	/** 一个脚步事件：落地时刻 + 左右归属 */
	struct FFootstepEvent
	{
		float Time = 0.0f;
		bool bIsLeft = false;
		bool bHasLabel = false;
	};

	/**
	 * 从 NotifyName（缺失时退回 Notify 类名）判断这只脚是左还是右。
	 *
	 * 约定后缀 _L / _R —— 与本项目的 AN_FootStep_L / AN_FootStep_R 一致。
	 * 为什么要判断左右：同一只脚在极短时间内连续触发，几乎必然是误检
	 * （脚掌滚动导致速度二次触底）。拿到左右归属才能把这种情况识别出来并报错，
	 * 否则会写出一条相位错乱的曲线。
	 */
	static void ResolveFootLabel(const FAnimNotifyEvent& NotifyEvent, FFootstepEvent& OutEvent)
	{
		FString Label = NotifyEvent.NotifyName.ToString();

		if (Label.IsEmpty() && NotifyEvent.Notify != nullptr)
		{
			Label = NotifyEvent.Notify->GetClass()->GetName();
		}

		if (Label.IsEmpty() && NotifyEvent.NotifyStateClass != nullptr)
		{
			Label = NotifyEvent.NotifyStateClass->GetName();
		}

		if (Label.EndsWith(TEXT("_L"), ESearchCase::IgnoreCase))
		{
			OutEvent.bIsLeft = true;
			OutEvent.bHasLabel = true;
		}
		else if (Label.EndsWith(TEXT("_R"), ESearchCase::IgnoreCase))
		{
			OutEvent.bIsLeft = false;
			OutEvent.bHasLabel = true;
		}
	}
}

bool UCBABakePhaseCurveModifier::BakeForSequence(
	UAnimSequence* AnimationSequence,
	FName InCurveName,
	FName InNotifyTrackName,
	FString& OutMessage)
{
	if (AnimationSequence == nullptr)
	{
		OutMessage = TEXT("AnimationSequence 为空");
		return false;
	}

	const FString AssetName = GetNameSafe(AnimationSequence);

	const float PlayLength = AnimationSequence->GetPlayLength();
	if (PlayLength <= 0.0f)
	{
		OutMessage = FString::Printf(TEXT("[%s] 播放长度为 0"), *AssetName);
		return false;
	}

	// 收集脚步事件。UAnimSequenceBase::Notifies 本身按时间升序
	// （AnimSequenceBase.h:41 注释），仍显式排序一次，防外部写入顺序不可靠。
	TArray<CBAPhaseCurvePrivate::FFootstepEvent> Events;
	for (const FAnimNotifyEvent& NotifyEvent : AnimationSequence->Notifies)
	{
		// 轨道过滤：FAnimNotifyEvent 自己不带轨道名，只带 TrackIndex，
		// 名字要去 AnimNotifyTracks 里按索引查（AnimTypes.h:356 / :546）。
		if (!InNotifyTrackName.IsNone())
		{
			const int32 TrackIndex = NotifyEvent.TrackIndex;
			if (!AnimationSequence->AnimNotifyTracks.IsValidIndex(TrackIndex)
				|| AnimationSequence->AnimNotifyTracks[TrackIndex].TrackName != InNotifyTrackName)
			{
				continue;
			}
		}

		const float TriggerTime = NotifyEvent.GetTriggerTime();
		if (TriggerTime < 0.0f || TriggerTime > PlayLength)
		{
			continue;
		}

		CBAPhaseCurvePrivate::FFootstepEvent NewEvent;
		NewEvent.Time = TriggerTime;
		CBAPhaseCurvePrivate::ResolveFootLabel(NotifyEvent, NewEvent);
		Events.Add(NewEvent);
	}

	Events.Sort([](const CBAPhaseCurvePrivate::FFootstepEvent& Lhs, const CBAPhaseCurvePrivate::FFootstepEvent& Rhs)
	{
		return Lhs.Time < Rhs.Time;
	});

	if (Events.Num() < 2)
	{
		OutMessage = FString::Printf(
			TEXT("[%s] 轨道 %s 上只有 %d 个事件（至少需要左右各一次）。先跑 UFootstepAnimEventsModifier。"),
			*AssetName, *InNotifyTrackName.ToString(), Events.Num());
		return false;
	}

	int32 NumLeft = 0;
	int32 NumRight = 0;
	bool bAllLabeled = true;
	for (const CBAPhaseCurvePrivate::FFootstepEvent& Event : Events)
	{
		if (Event.bHasLabel)
		{
			(Event.bIsLeft ? NumLeft : NumRight) += 1;
		}
		else
		{
			bAllLabeled = false;
		}
	}

	// 全部带左右标记时校验严格交替：同一只脚连续落地说明 Notify 检测有误检，
	// 此时写出的相位曲线是错的，宁可失败也不要污染资产。
	if (bAllLabeled)
	{
		for (int32 Index = 1; Index < Events.Num(); ++Index)
		{
			if (Events[Index].bIsLeft == Events[Index - 1].bIsLeft)
			{
				OutMessage = FString::Printf(
					TEXT("[%s] %s脚在 %.3fs 与 %.3fs 连续落地，疑似误检。缩短 SpeedThreshold 后重跑 Notify 生成。"),
					*AssetName,
					Events[Index].bIsLeft ? TEXT("左") : TEXT("右"),
					Events[Index - 1].Time,
					Events[Index].Time);
				return false;
			}
		}
	}

	// ±1 交替三角波：偶数索引 +1，奇数索引 -1。
	// 从哪个符号开始无所谓，只要相邻翻转 —— 曲线表达的是「距离上一个落地事件多远」，
	// 绝对值本身不带语义。
	const int32 NumEvents = Events.Num();
	const float FirstInterval = Events[1].Time - Events[0].Time;
	const float LastInterval = Events[NumEvents - 1].Time - Events[NumEvents - 2].Time;

	TArray<FRichCurveKey> CurveKeys;
	CurveKeys.Reserve(NumEvents + 2);

	// 前置边界：外推一个完整间隔，取值继续交替（索引 -1 → -1）。
	// 不这么做的话动画开头会落在常量外插区，相位信息丢失。
	CurveKeys.Emplace(Events[0].Time - FirstInterval, -1.0f);

	for (int32 Index = 0; Index < NumEvents; ++Index)
	{
		CurveKeys.Emplace(Events[Index].Time, (Index % 2 == 0) ? 1.0f : -1.0f);
	}

	// 后置边界：同样外推一个间隔
	CurveKeys.Emplace(
		Events[NumEvents - 1].Time + LastInterval,
		(NumEvents % 2 == 0) ? 1.0f : -1.0f);

	IAnimationDataController& Controller = AnimationSequence->GetController();
	Controller.OpenBracket(NSLOCTEXT("CBAPhaseCurve", "BakePhaseCurve", "Bake Phase Curve"), /*bShouldTransact*/ false);

	const FAnimationCurveIdentifier CurveId(InCurveName, ERawCurveTrackTypes::RCT_Float);
	Controller.RemoveCurve(CurveId, /*bShouldTransact*/ false);
	// 0x4 == AACF_Editable，让曲线在编辑器里可见可编辑
	Controller.AddCurve(CurveId, /*CurveFlags*/ 0x00000004, /*bShouldTransact*/ false);

	const bool bApplied = Controller.SetCurveKeys(CurveId, CurveKeys, /*bShouldTransact*/ false);
	Controller.CloseBracket(/*bShouldTransact*/ false);

	OutMessage = FString::Printf(
		TEXT("%d 个事件（左 %d / 右 %d），首 %.3fs 尾 %.3fs，写入 %d 个 key"),
		NumEvents, NumLeft, NumRight, Events[0].Time, Events[NumEvents - 1].Time, CurveKeys.Num());

	if (!bApplied)
	{
		OutMessage = FString::Printf(TEXT("[%s] 写入曲线失败：%s"), *AssetName, *OutMessage);
		UE_LOG(LogCBAPhaseCurve, Error, TEXT("%s"), *OutMessage);
	}

	return bApplied;
}

void UCBABakePhaseCurveModifier::OnApply_Implementation(UAnimSequence* AnimationSequence)
{
	FString Message;
	const bool bApplied = BakeForSequence(AnimationSequence, CurveName, NotifyTrackName, Message);

	if (bApplied)
	{
		UE_LOG(LogCBAPhaseCurve, Log, TEXT("[%s] Phase 曲线已生成：%s"), *GetNameSafe(AnimationSequence), *Message);
	}
	else
	{
		// 失败统一按 Warning 输出；批量场景由调用方（Toolset）汇总
		UE_LOG(LogCBAPhaseCurve, Warning, TEXT("[%s] %s"), *GetNameSafe(AnimationSequence), *Message);
	}
}

void UCBABakePhaseCurveModifier::OnRevert_Implementation(UAnimSequence* AnimationSequence)
{
	if (AnimationSequence == nullptr)
	{
		return;
	}

	IAnimationDataController& Controller = AnimationSequence->GetController();
	const FAnimationCurveIdentifier CurveId(CurveName, ERawCurveTrackTypes::RCT_Float);

	Controller.OpenBracket(NSLOCTEXT("CBAPhaseCurve", "RevertPhaseCurve", "Revert Phase Curve"), /*bShouldTransact*/ false);
	Controller.RemoveCurve(CurveId, /*bShouldTransact*/ false);
	Controller.CloseBracket(/*bShouldTransact*/ false);
}
