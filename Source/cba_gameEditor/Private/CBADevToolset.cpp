// Copyright Epic Games, Inc. All Rights Reserved.

#include "CBADevToolset.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimCurveTypes.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "Engine/SkeletalMesh.h"
#include "RetargetEditor/IKRetargetBatchOperation.h"
#include "Retargeter/IKRetargeter.h"
#include "Rig/IKRigDefinition.h"
#include "RigEditor/IKRigController.h"
#include "RetargetEditor/IKRetargeterController.h"
#include "AnimPose.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "RigEditor/IKRigDefinitionFactory.h"
#include "RetargetEditor/IKRetargetFactory.h"
#include "RigEditor/IKRigAutoCharacterizer.h"
#include "RigEditor/IKRigAutoFBIK.h"
#include "Retargeter/RetargetOps/PelvisMotionOp.h"
#include "Retargeter/RetargetOps/FKChainsOp.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/PackageName.h"
#include "CBAAnimModifier_BakePhaseCurve.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "InterchangeManager.h"
#include "InterchangeSourceData.h"
#include "InterchangeGenericAssetsPipeline.h"
// ImportAnimationOnly 直接读写子 pipeline 的具体属性，需要完整类型。
// ImportFbxViaInterchange 走的是 ResolveInterchangeSection 的反射路径，不需要这些。
#include "InterchangeGenericAssetsPipelineSharedSettings.h"
#include "InterchangeGenericMeshPipeline.h"
#include "InterchangeGenericAnimationPipeline.h"
#include "InterchangeGenericMaterialPipeline.h"
#include "InterchangeGenericTexturePipeline.h"
#include "Animation/Skeleton.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	/** Section 别名 -> AssetsPipeline 上的 UPROPERTY 成员名；Root 指 pipeline 自身。 */
	struct FInterchangeSectionEntry
	{
		const TCHAR* Alias;
		const TCHAR* Member;
	};

	const FInterchangeSectionEntry GInterchangeSections[] =
	{
		{ TEXT("Root"),           nullptr },
		{ TEXT("CommonMeshes"),   TEXT("CommonMeshesProperties") },
		{ TEXT("CommonSkeletal"), TEXT("CommonSkeletalMeshesAndAnimationsProperties") },
		{ TEXT("Mesh"),           TEXT("MeshPipeline") },
		{ TEXT("Animation"),      TEXT("AnimationPipeline") },
		{ TEXT("Material"),       TEXT("MaterialPipeline") },
		{ TEXT("Groom"),          TEXT("GroomPipeline") },
	};

	/**
	 * 解析 Section 别名到实际的 pipeline 子对象。
	 * 走反射而不是包含每个子 pipeline 的头文件 —— 引擎以后加 section 也不用改这里。
	 */
	UObject* ResolveInterchangeSection(UInterchangeGenericAssetsPipeline* Pipeline, const FString& Alias)
	{
		for (const FInterchangeSectionEntry& Entry : GInterchangeSections)
		{
			if (!Alias.Equals(Entry.Alias, ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (Entry.Member == nullptr)
			{
				return Pipeline;
			}
			const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(
				Pipeline->GetClass(), FName(Entry.Member));
			return Property ? Property->GetObjectPropertyValue_InContainer(Pipeline) : nullptr;
		}
		return nullptr;
	}
}

FString UCBADevToolset::ImportFbxViaInterchange(
	const FString& FolderPath,
	const FString& AssetName,
	const FString& SourceFile,
	bool bReplaceExisting,
	const TArray<FString>& PipelineOverrides)
{
	if (SourceFile.IsEmpty() || !FPaths::FileExists(SourceFile))
	{
		return FString::Printf(TEXT("FAIL_源文件不存在: %s"), *SourceFile);
	}
	if (FolderPath.IsEmpty() || AssetName.IsEmpty())
	{
		return TEXT("FAIL_FolderPath 与 AssetName 不能为空");
	}

	const FString FullAssetPath = FPaths::Combine(FolderPath, AssetName);
	if (!bReplaceExisting && LoadObject<UObject>(nullptr, *FullAssetPath) != nullptr)
	{
		return FString::Printf(
			TEXT("FAIL_资产已存在，传 bReplaceExisting=true 覆盖: %s"), *FullAssetPath);
	}

	// 只有真的给了覆盖项才落一个 pipeline 资产：OverridePipelines 只接受
	// SoftObjectPath，内存里的 pipeline 实例无法传进去。没有覆盖项就走默认
	// pipeline，等价于编辑器里的手动 Import。
	TArray<FString> Notes;
	bool bOverridesOk = true;
	FImportAssetParameters Params;
	Params.bIsAutomated = true;
	Params.bReplaceExisting = true;
	Params.DestinationName = AssetName;

	if (PipelineOverrides.Num() > 0)
	{
		const FString PipelineFolder = FPaths::Combine(FolderPath, TEXT("Pipelines"));
		const FString PipelineName = AssetName + TEXT("_InterchangePipeline");
		const FString PipelinePackageName = FPaths::Combine(PipelineFolder, PipelineName);

		UPackage* Package = CreatePackage(*PipelinePackageName);
		UInterchangeGenericAssetsPipeline* Pipeline = Package
			? NewObject<UInterchangeGenericAssetsPipeline>(
				Package, FName(*PipelineName), RF_Public | RF_Standalone)
			: nullptr;
		if (Pipeline == nullptr)
		{
			return FString::Printf(
				TEXT("FAIL_无法创建 pipeline 资产: %s"), *PipelinePackageName);
		}

		for (const FString& Override : PipelineOverrides)
		{
			FString Key;
			FString Value;
			if (!Override.Split(TEXT("="), &Key, &Value))
			{
				Notes.Add(FString::Printf(TEXT("SKIP_缺少 '='：%s"), *Override));
				continue;
			}
			FString SectionAlias;
			FString PropertyName;
			if (!Key.Split(TEXT("."), &SectionAlias, &PropertyName))
			{
				Notes.Add(FString::Printf(TEXT("SKIP_缺少 'Section.Property' 形式：%s"), *Override));
				continue;
			}
			UObject* Section = ResolveInterchangeSection(Pipeline, SectionAlias);
			if (Section == nullptr)
			{
				Notes.Add(FString::Printf(TEXT("SKIP_未知 section：%s"), *SectionAlias));
				continue;
			}
			FProperty* Property = FindFProperty<FProperty>(
				Section->GetClass(), FName(*PropertyName));
			if (Property == nullptr)
			{
				Notes.Add(FString::Printf(TEXT("SKIP_未知属性：%s"), *Key));
				continue;
			}
			if (Property->ImportText_InContainer(*Value, Section, nullptr, PPF_None) == nullptr)
			{
				bOverridesOk = false;
				Notes.Add(FString::Printf(TEXT("FAIL_赋值失败：%s = %s（类型 %s）"),
					*Key, *Value, *Property->GetCPPType()));
				continue;
			}
			Notes.Add(FString::Printf(TEXT("set %s = %s"), *Key, *Value));
		}

		FAssetRegistryModule::AssetCreated(Pipeline);
		Package->MarkPackageDirty();
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const FString PackageFilename = FPackageName::LongPackageNameToFilename(
			PipelinePackageName, FPackageName::GetAssetPackageExtension());
		if (!UPackage::SavePackage(Package, Pipeline, *PackageFilename, SaveArgs))
		{
			Notes.Add(FString::Printf(TEXT("WARN_pipeline 资产保存失败: %s"), *PackageFilename));
		}
		Params.OverridePipelines.Add(FSoftObjectPath(Pipeline->GetPathName()));
		Notes.Add(FString::Printf(TEXT("pipeline=%s"), *Pipeline->GetPathName()));
	}
	else
	{
		// 不指定 OverridePipelines：用默认 pipeline。
		// 这一步是整个函数存在的理由 —— 走 FbxFactory 会把骨架和网格拆成两套坐标系。
		Notes.Add(TEXT("pipeline=<default>"));
	}

	if (!bOverridesOk)
	{
		return FString::Printf(
			TEXT("FAIL_有覆盖项赋值失败，未执行导入（先用 ListInterchangeOptions 确认属性名与类型）\n%s"),
			*FString::Join(Notes, TEXT("\n")));
	}

	UInterchangeSourceData* SourceData = NewObject<UInterchangeSourceData>(GetTransientPackage());
	if (SourceData == nullptr || !SourceData->SetFilename(SourceFile))
	{
		return FString::Printf(TEXT("FAIL_无法构造 InterchangeSourceData: %s"), *SourceFile);
	}

	TArray<UObject*> ImportedObjects;
	UInterchangeManager& Manager = UInterchangeManager::GetInterchangeManager();
	const bool bImported = Manager.ImportAsset(FolderPath, SourceData, Params, ImportedObjects);

	if (!bImported || ImportedObjects.Num() == 0)
	{
		return FString::Printf(TEXT("FAIL_Interchange 导入未产出任何资产: %s"), *SourceFile);
	}

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("OK  目标=%s"), *FullAssetPath));
	Lines.Add(FString::Printf(TEXT("source=%s"), *SourceFile));
	Lines.Add(FString::Printf(TEXT("produced=%d"), ImportedObjects.Num()));
	Lines.Append(Notes);
	for (UObject* Object : ImportedObjects)
	{
		if (Object == nullptr)
		{
			continue;
		}
		// 骨骼数是最快的真伪判据：Mannequin 重构版是 91 核心 + 布料骨，
		// DMC5 原生骨骼是 647/829。导错源文件时这里立刻能看出来。
		if (const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object))
		{
			Lines.Add(FString::Printf(TEXT("  %s  [%s]  bones=%d"),
				*Object->GetPathName(), *Object->GetClass()->GetName(),
				Mesh->GetRefSkeleton().GetNum()));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("  %s  [%s]"),
				*Object->GetPathName(), *Object->GetClass()->GetName()));
		}
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UCBADevToolset::ImportAnimationOnly(
	const FString& FolderPath,
	const FString& AssetName,
	const FString& SourceFile,
	const FString& SkeletonPath,
	bool bReplaceExisting)
{
	if (SourceFile.IsEmpty() || !FPaths::FileExists(SourceFile))
	{
		return FString::Printf(TEXT("FAIL_源文件不存在: %s"), *SourceFile);
	}
	if (FolderPath.IsEmpty() || AssetName.IsEmpty())
	{
		return TEXT("FAIL_FolderPath 与 AssetName 不能为空");
	}
	if (SkeletonPath.IsEmpty())
	{
		// 不是可选参数：bImportOnlyAnimations 为真而骨架无效时，
		// UInterchangeGenericCommonSkeletalMeshesAndAnimationsProperties::IsSettingsAreValid
		// 会直接让 pipeline 校验失败，导入根本不会开始。
		return TEXT("FAIL_SkeletonPath 必填：只导动画时 Interchange 要求有效骨架");
	}

	USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, *SkeletonPath);
	if (Skeleton == nullptr)
	{
		return FString::Printf(TEXT("FAIL_骨架加载失败: %s"), *SkeletonPath);
	}

	TArray<FString> Notes;

	// 内存 pipeline：不改项目设置、不落盘。
	// UInterchangePipelineStackOverride 是 Transient 的，AddPipeline 收内存实例，
	// 所以这里不像 ImportFbxViaInterchange 那样需要先保存一个 pipeline 资产。
	UInterchangeGenericAssetsPipeline* Pipeline =
		NewObject<UInterchangeGenericAssetsPipeline>(GetTransientPackage());
	if (Pipeline == nullptr)
	{
		return TEXT("FAIL_无法创建 InterchangeGenericAssetsPipeline");
	}

	UInterchangeGenericCommonSkeletalMeshesAndAnimationsProperties* Common =
		Pipeline->CommonSkeletalMeshesAndAnimationsProperties;
	if (Common == nullptr)
	{
		return TEXT("FAIL_pipeline 缺少 CommonSkeletalMeshesAndAnimationsProperties");
	}
	Common->bImportOnlyAnimations = true;
	Common->Skeleton = Skeleton;
	// 自动选骨架会用目标目录里已存在的骨架覆盖显式传入的这一个。
	Common->bTryAutoSelectSkeleton = false;
	Notes.Add(TEXT("common.bImportOnlyAnimations=true"));

	if (Pipeline->MeshPipeline)
	{
		Pipeline->MeshPipeline->bImportSkeletalMeshes = false;
		Pipeline->MeshPipeline->bImportStaticMeshes = false;
		Notes.Add(TEXT("mesh=off"));
	}
	else
	{
		Notes.Add(TEXT("WARN_MeshPipeline 缺失，网格开关未显式关闭"));
	}

	if (Pipeline->AnimationPipeline)
	{
		Pipeline->AnimationPipeline->bImportAnimations = true;
		Notes.Add(TEXT("animation=on"));
	}
	else
	{
		return TEXT("FAIL_pipeline 缺少 AnimationPipeline，无法导动画");
	}

	if (Pipeline->MaterialPipeline)
	{
		Pipeline->MaterialPipeline->bImportMaterials = false;
		if (Pipeline->MaterialPipeline->TexturePipeline)
		{
			Pipeline->MaterialPipeline->TexturePipeline->bImportTextures = false;
		}
		Notes.Add(TEXT("material=off"));
	}

	UInterchangePipelineStackOverride* StackOverride =
		NewObject<UInterchangePipelineStackOverride>(GetTransientPackage());
	if (StackOverride == nullptr)
	{
		return TEXT("FAIL_无法创建 InterchangePipelineStackOverride");
	}
	StackOverride->AddPipeline(Pipeline);

	FImportAssetParameters Params;
	Params.bIsAutomated = true;
	Params.bReplaceExisting = bReplaceExisting;
	Params.DestinationName = AssetName;
	Params.OverridePipelines = StackOverride->OverridePipelines;

	UInterchangeSourceData* SourceData =
		NewObject<UInterchangeSourceData>(GetTransientPackage());
	if (SourceData == nullptr || !SourceData->SetFilename(SourceFile))
	{
		return FString::Printf(TEXT("FAIL_无法构造 InterchangeSourceData: %s"), *SourceFile);
	}

	TArray<UObject*> ImportedObjects;
	UInterchangeManager& Manager = UInterchangeManager::GetInterchangeManager();
	const bool bImported = Manager.ImportAsset(FolderPath, SourceData, Params, ImportedObjects);

	if (!bImported || ImportedObjects.Num() == 0)
	{
		return FString::Printf(
			TEXT("FAIL_Interchange 未产出任何资产\nsource=%s\nskeleton=%s"),
			*SourceFile, *Skeleton->GetPathName());
	}

	TArray<FString> Lines;
	Lines.Add(TEXT("OK"));
	Lines.Add(FString::Printf(TEXT("folder=%s"), *FolderPath));
	Lines.Add(FString::Printf(TEXT("source=%s"), *SourceFile));
	Lines.Add(FString::Printf(TEXT("skeleton=%s"), *Skeleton->GetPathName()));
	Lines.Add(FString::Printf(TEXT("produced=%d"), ImportedObjects.Num()));
	Lines.Append(Notes);
	for (UObject* Object : ImportedObjects)
	{
		if (Object == nullptr)
		{
			continue;
		}
		// 只导动画时出现 SkeletalMesh = bImportOnlyAnimations 没生效，
		// 直接标出来，避免调用方以为省掉网格了。
		if (const UAnimSequence* Anim = Cast<UAnimSequence>(Object))
		{
			Lines.Add(FString::Printf(TEXT("  %s  [%s]  length=%.3fs"),
				*Object->GetPathName(), *Object->GetClass()->GetName(),
				Anim->GetPlayLength()));
		}
		else if (Cast<USkeletalMesh>(Object) != nullptr)
		{
			Lines.Add(FString::Printf(TEXT("  %s  [%s]  UNEXPECTED_MESH"),
				*Object->GetPathName(), *Object->GetClass()->GetName()));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("  %s  [%s]"),
				*Object->GetPathName(), *Object->GetClass()->GetName()));
		}
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UCBADevToolset::ListInterchangeOptions(const FString& SectionFilter)
{
	// 用临时实例反射枚举，不维护手写清单：引擎新增的 pipeline 属性会自动出现。
	UInterchangeGenericAssetsPipeline* Pipeline =
		NewObject<UInterchangeGenericAssetsPipeline>(GetTransientPackage());
	if (Pipeline == nullptr)
	{
		return TEXT("FAIL_无法创建 InterchangeGenericAssetsPipeline 实例");
	}

	TArray<FString> Lines;
	Lines.Add(TEXT("用法：把需要的项按 \"Section.Property=Value\" 传进 ImportFbxViaInterchange 的 PipelineOverrides"));
	Lines.Add(TEXT(""));

	for (const FInterchangeSectionEntry& Entry : GInterchangeSections)
	{
		const FString Alias(Entry.Alias);
		if (!SectionFilter.IsEmpty() && !Alias.Equals(SectionFilter, ESearchCase::IgnoreCase))
		{
			continue;
		}
		UObject* Section = ResolveInterchangeSection(Pipeline, Alias);
		if (Section == nullptr)
		{
			Lines.Add(FString::Printf(TEXT("[%s]  <未实例化>"), *Alias));
			continue;
		}

		TArray<FString> Body;
		for (TFieldIterator<FProperty> It(Section->GetClass()); It; ++It)
		{
			FProperty* Property = *It;
			if (!Property->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible))
			{
				continue;
			}
			// 子 pipeline 指针本身是容器，不是可配置标量，列出来只会误导
			if (Property->IsA<FObjectPropertyBase>())
			{
				continue;
			}
			FString CurrentValue;
			Property->ExportText_InContainer(0, CurrentValue, Section, nullptr, Section, PPF_None);
			Body.Add(FString::Printf(TEXT("  %s.%s (%s) = %s"),
				*Alias, *Property->GetName(), *Property->GetCPPType(), *CurrentValue));
		}

		if (Body.Num() > 0)
		{
			Lines.Add(FString::Printf(TEXT("[%s]  %s  (%d 项)"),
				*Alias, *Section->GetClass()->GetName(), Body.Num()));
			Lines.Append(Body);
			Lines.Add(TEXT(""));
		}
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UCBADevToolset::DiagnoseRigScale(const FString& SkeletalMeshPath)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *SkeletalMeshPath);
	if (Mesh == nullptr)
	{
		return FString::Printf(TEXT("FAIL_无法加载 SkeletalMesh: %s"), *SkeletalMeshPath);
	}

	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	const int32 NumBones = RefSkeleton.GetNum();
	if (NumBones == 0)
	{
		return FString::Printf(TEXT("FAIL_骨架为空: %s"), *SkeletalMeshPath);
	}

	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	const FVector Extent = Bounds.BoxExtent;
	const double MeshHeight = Extent.Z * 2.0;

	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("mesh=%s"), *SkeletalMeshPath));
	Lines.Add(FString::Printf(TEXT("bones=%d"), NumBones));
	Lines.Add(FString::Printf(TEXT("mesh bounds: origin=(%.3f, %.3f, %.3f) extent=(%.3f, %.3f, %.3f) height=%.3f"),
		Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z,
		Extent.X, Extent.Y, Extent.Z, MeshHeight));

	// 根骨位移与骨盆高度是判断"骨架是否和网格同一单位"最快的两个数。
	const TArray<FTransform>& RefPose = RefSkeleton.GetRefBonePose();
	Lines.Add(FString::Printf(TEXT("root ref-pose translation = (%.4f, %.4f, %.4f)"),
		RefPose[0].GetTranslation().X,
		RefPose[0].GetTranslation().Y,
		RefPose[0].GetTranslation().Z));

	const int32 PelvisIndex = RefSkeleton.FindBoneIndex(FName(TEXT("pelvis")));
	if (PelvisIndex != INDEX_NONE)
	{
		const FVector Pelvis = RefPose[PelvisIndex].GetTranslation();
		const double PelvisHeight = Pelvis.Z;
		Lines.Add(FString::Printf(TEXT("pelvis ref-pose translation = (%.4f, %.4f, %.4f)"),
			Pelvis.X, Pelvis.Y, Pelvis.Z));
		if (MeshHeight > KINDA_SMALL_NUMBER && PelvisHeight > KINDA_SMALL_NUMBER)
		{
			Lines.Add(FString::Printf(TEXT("mesh_height / pelvis_height = %.4f  (同一单位时应约 1.8)"),
				MeshHeight / PelvisHeight));
		}
		Lines.Add(FString::Printf(TEXT("VERDICT: %s"),
			(PelvisHeight > 10.0)
				? TEXT("骨架是厘米制，与网格一致")
				: TEXT("骨架是米制而网格是厘米制 —— 单位被拆开了，重导")));
	}
	else
	{
		Lines.Add(TEXT("pelvis: 未找到同名骨骼，无法比对"));
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString UCBADevToolset::BakePhaseCurveForAssets(const TArray<FString>& AssetPaths, const FString& CurveName, const FString& NotifyTrackName)
{
	if (AssetPaths.Num() == 0)
	{
		return TEXT("AssetPaths 为空，没有可处理的动画。");
	}

	const FName Curve(*CurveName);
	const FName Track = NotifyTrackName.IsEmpty() ? NAME_None : FName(*NotifyTrackName);

	TArray<FString> Lines;
	int32 Succeeded = 0;
	int32 Skipped = 0;

	for (const FString& AssetPath : AssetPaths)
	{
		UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
		if (Sequence == nullptr)
		{
			Lines.Add(FString::Printf(TEXT("LOAD_FAIL  %s"), *AssetPath));
			++Skipped;
			continue;
		}

		FString Message;
		if (UCBABakePhaseCurveModifier::BakeForSequence(Sequence, Curve, Track, Message))
		{
			++Succeeded;
			Lines.Add(FString::Printf(TEXT("OK      %s: %s"), *Sequence->GetName(), *Message));
		}
		else
		{
			++Skipped;
			Lines.Add(FString::Printf(TEXT("SKIP    %s: %s"), *Sequence->GetName(), *Message));
		}
	}

	return FString::Printf(
		TEXT("完成：成功 %d / 跳过 %d（曲线 %s，轨道 %s）\n%s"),
		Succeeded, Skipped, *CurveName,
		Track.IsNone() ? TEXT("<全部>") : *Track.ToString(),
		*FString::Join(Lines, TEXT("\n")));
}

TArray<FString> UCBADevToolset::ListBones(const FString& SkeletalMeshPath, const FString& NameFilter)
{
	TArray<FString> Result;

	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *SkeletalMeshPath);
	if (Mesh == nullptr)
	{
		return Result;
	}

	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	const int32 NumBones = RefSkeleton.GetNum();

	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		const FString BoneName = RefSkeleton.GetBoneName(BoneIndex).ToString();
		if (NameFilter.IsEmpty() || BoneName.Contains(NameFilter, ESearchCase::IgnoreCase))
		{
			Result.Add(BoneName);
		}
	}

	return Result;
}

FString UCBADevToolset::HasCurveOnAssets(const TArray<FString>& AssetPaths, const FString& CurveName)
{
	if (AssetPaths.Num() == 0)
	{
		return TEXT("AssetPaths 为空。");
	}

	TArray<FString> Lines;
	int32 WithCurve = 0;

	for (const FString& AssetPath : AssetPaths)
	{
		UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
		if (Sequence == nullptr)
		{
			Lines.Add(FString::Printf(TEXT("LOAD_FAIL  %s"), *AssetPath));
			continue;
		}

		const IAnimationDataModel* DataModel = Sequence->GetDataModel();
		bool bHasCurve = false;

		if (DataModel != nullptr)
		{
			const FAnimationCurveData& CurveData = DataModel->GetCurveData();
			for (const FFloatCurve& FloatCurve : CurveData.FloatCurves)
			{
				if (FloatCurve.GetName().ToString().Equals(CurveName, ESearchCase::IgnoreCase))
				{
					bHasCurve = true;
					break;
				}
			}
		}

		if (bHasCurve)
		{
			++WithCurve;
		}

		Lines.Add(FString::Printf(TEXT("%-8s %s"), bHasCurve ? TEXT("HAS") : TEXT("MISSING"), *Sequence->GetName()));
	}

	return FString::Printf(
		TEXT("%d / %d 个动画带曲线 %s\n%s"),
		WithCurve, AssetPaths.Num(), *CurveName,
		*FString::Join(Lines, TEXT("\n")));
}

TArray<FString> UCBADevToolset::ListAnimationTracks(const FString& AssetPath, const FString& NameFilter)
{
	TArray<FString> Result;

	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
	if (Sequence == nullptr)
	{
		return Result;
	}

	const IAnimationDataModel* DataModel = Sequence->GetDataModel();
	if (DataModel == nullptr)
	{
		return Result;
	}

	const int32 NumTracks = DataModel->GetNumBoneTracks();
	for (int32 TrackIndex = 0; TrackIndex < NumTracks; ++TrackIndex)
	{
		const FBoneAnimationTrack& Track = DataModel->GetBoneTrackByIndex(TrackIndex);
		const FString TrackName = Track.Name.ToString();
		if (NameFilter.IsEmpty() || TrackName.Contains(NameFilter, ESearchCase::IgnoreCase))
		{
			Result.Add(FString::Printf(TEXT("%s  (%d keys)"), *TrackName, Track.InternalTrackData.PosKeys.Num()));
		}
	}

	return Result;
}

FString UCBADevToolset::PopulatePoseSearchDatabase(const FString& DatabasePath, const TArray<FString>& AnimationPaths, bool bDisableReselection)
{
	UPoseSearchDatabase* Database = LoadObject<UPoseSearchDatabase>(nullptr, *DatabasePath);
	if (Database == nullptr)
	{
		return FString::Printf(TEXT("加载 Database 失败：%s"), *DatabasePath);
	}

	if (AnimationPaths.Num() == 0)
	{
		return TEXT("AnimationPaths 为空。");
	}

	int32 Added = 0;
	TArray<FString> Failures;

	for (const FString& AnimationPath : AnimationPaths)
	{
		UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AnimationPath);
		if (Sequence == nullptr)
		{
			Failures.Add(AnimationPath);
			continue;
		}

		FPoseSearchDatabaseAnimationAsset Entry;
		Entry.AnimAsset = Sequence;
		Entry.bDisableReselection = bDisableReselection;

		Database->AddAnimationAsset(Entry);
		++Added;
	}

	Database->MarkPackageDirty();

	FString Message = FString::Printf(
		TEXT("已向 %s 添加 %d 个动画（失败 %d）"),
		*Database->GetName(), Added, Failures.Num());

	if (Failures.Num() > 0)
	{
		Message += TEXT("\n加载失败：\n") + FString::Join(Failures, TEXT("\n"));
	}

	return Message;
}

FString UCBADevToolset::BatchRetargetAnimations(
	const TArray<FString>& AssetPaths,
	const FString& SourceMeshPath,
	const FString& TargetMeshPath,
	const FString& RetargeterPath,
	const FString& TargetFolder,
	const FString& Suffix)
{
	if (AssetPaths.Num() == 0)
	{
		return TEXT("AssetPaths 为空。");
	}

	USkeletalMesh* SourceMesh = LoadObject<USkeletalMesh>(nullptr, *SourceMeshPath);
	USkeletalMesh* TargetMesh = LoadObject<USkeletalMesh>(nullptr, *TargetMeshPath);
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);

	if (SourceMesh == nullptr) { return FString::Printf(TEXT("加载 SourceMesh 失败：%s"), *SourceMeshPath); }
	if (TargetMesh == nullptr) { return FString::Printf(TEXT("加载 TargetMesh 失败：%s"), *TargetMeshPath); }
	if (Retargeter == nullptr) { return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath); }

	FIKRetargetBatchOperationInputs Inputs;
	Inputs.SourceMesh = SourceMesh;
	Inputs.TargetMesh = TargetMesh;
	Inputs.IKRetargetAsset = Retargeter;
	Inputs.TargetPath = TargetFolder;
	Inputs.Suffix = Suffix;
	Inputs.bIncludeReferencedAssets = false;   // 只处理显式传入的资产
	Inputs.bOverwriteExistingFiles = true;     // 重跑时覆盖，便于迭代
	Inputs.bRetainAdditiveFlags = true;

	int32 Missing = 0;
	for (const FString& AssetPath : AssetPaths)
	{
		UObject* Asset = LoadObject<UObject>(nullptr, *AssetPath);
		if (Asset != nullptr)
		{
			Inputs.AssetsToRetarget.Add(FAssetData(Asset));
		}
		else
		{
			++Missing;
		}
	}

	if (Inputs.AssetsToRetarget.Num() == 0)
	{
		return FString::Printf(TEXT("没有可重定向的动画（加载失败 %d 个）"), Missing);
	}

	const TArray<FAssetData> Results = UIKRetargetBatchOperation::RunBatchRetarget(Inputs);

	return FString::Printf(
		TEXT("重定向完成：输入 %d，输出 %d，加载失败 %d，目标目录 %s，后缀 %s"),
		Inputs.AssetsToRetarget.Num(), Results.Num(), Missing, *TargetFolder, *Suffix);
}

TArray<FString> UCBADevToolset::ListRetargetChains(const FString& IKRigPath)
{
	TArray<FString> Out;

	UIKRigDefinition* Rig = LoadObject<UIKRigDefinition>(nullptr, *IKRigPath);
	if (Rig == nullptr)
	{
		Out.Add(FString::Printf(TEXT("加载失败：%s"), *IKRigPath));
		return Out;
	}

	const TArray<FBoneChain>& Chains = Rig->GetRetargetChains();
	Out.Reserve(Chains.Num());
	for (const FBoneChain& Chain : Chains)
	{
		Out.Add(FString::Printf(
			TEXT("%s: %s -> %s"),
			*Chain.ChainName.ToString(),
			*Chain.StartBone.BoneName.ToString(),
			*Chain.EndBone.BoneName.ToString()));
	}

	return Out;
}

FString UCBADevToolset::AddRetargetChains(const FString& IKRigPath, const TArray<FString>& ChainSpecs)
{
	UIKRigDefinition* Rig = LoadObject<UIKRigDefinition>(nullptr, *IKRigPath);
	if (Rig == nullptr)
	{
		return FString::Printf(TEXT("加载 IK Rig 失败：%s"), *IKRigPath);
	}

	UIKRigController* Controller = UIKRigController::GetController(Rig);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("获取 IKRigController 失败：%s"), *IKRigPath);
	}

	int32 Added = 0;
	TArray<FString> Failures;

	for (const FString& Spec : ChainSpecs)
	{
		TArray<FString> Parts;
		Spec.ParseIntoArray(Parts, TEXT("|"), /*bCullEmpty*/ true);
		if (Parts.Num() < 3)
		{
			Failures.Add(FString::Printf(TEXT("格式错误（需 链名|起始骨|结束骨）：%s"), *Spec));
			continue;
		}

		const FName Result = Controller->AddRetargetChain(
			FName(*Parts[0]), FName(*Parts[1]), FName(*Parts[2]), NAME_None);

		if (Result.IsNone())
		{
			Failures.Add(FString::Printf(TEXT("添加失败：%s"), *Spec));
		}
		else
		{
			++Added;
		}
	}

	Rig->MarkPackageDirty();

	FString Message = FString::Printf(TEXT("已向 %s 添加 %d 条链（失败 %d）"), *Rig->GetName(), Added, Failures.Num());
	if (Failures.Num() > 0)
	{
		Message += TEXT("\n") + FString::Join(Failures, TEXT("\n"));
	}

	return Message;
}

TArray<FString> UCBADevToolset::ListRetargetOps(const FString& RetargeterPath)
{
	TArray<FString> Out;

	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		Out.Add(FString::Printf(TEXT("加载失败：%s"), *RetargeterPath));
		return Out;
	}

	const TArray<FInstancedStruct>& Ops = Retargeter->GetRetargetOps();
	Out.Reserve(Ops.Num() + 1);
	Out.Add(FString::Printf(TEXT("Op 数量：%d"), Ops.Num()));

	for (int32 Index = 0; Index < Ops.Num(); ++Index)
	{
		const FInstancedStruct& Op = Ops[Index];
		const UScriptStruct* ScriptStruct = Op.GetScriptStruct();
		Out.Add(FString::Printf(TEXT("[%d] %s"),
			Index,
			ScriptStruct != nullptr ? *ScriptStruct->GetPathName() : TEXT("<null>")));
	}

	return Out;
}

FString UCBADevToolset::AddRetargetOps(const FString& RetargeterPath, const TArray<FString>& OpTypes)
{
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath);
	}

	UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("获取 RetargeterController 失败：%s"), *RetargeterPath);
	}

	int32 Added = 0;
	TArray<FString> Failures;

	for (const FString& OpType : OpTypes)
	{
		// AddRetargetOp 内部用 FindObject<UScriptStruct>(nullptr, *Path)（IKRetargeterController.cpp:199），
		// 该 struct 所在的脚本包若尚未加载，FindObject 会返回 null 并报「类型未找到」。
		// 这里先 LoadObject 强制加载包，再让 AddRetargetOp 去 Find。
		LoadObject<UScriptStruct>(nullptr, *OpType);

		const int32 Index = Controller->AddRetargetOp(OpType);
		if (Index == INDEX_NONE)
		{
			Failures.Add(FString::Printf(TEXT("添加失败（类型未找到）：%s"), *OpType));
		}
		else
		{
			++Added;
		}
	}

	Retargeter->MarkPackageDirty();

	FString Message = FString::Printf(TEXT("已向 %s 添加 %d 个 Op（失败 %d）"), *Retargeter->GetName(), Added, Failures.Num());
	if (Failures.Num() > 0)
	{
		Message += TEXT("\n") + FString::Join(Failures, TEXT("\n"));
	}

	return Message;
}

FString UCBADevToolset::SampleBoneMotion(const FString& AssetPath, const FString& BoneName, float SampleFPS)
{
	UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
	if (Sequence == nullptr)
	{
		return FString::Printf(TEXT("加载动画失败：%s"), *AssetPath);
	}

	const double PlayLength = Sequence->GetPlayLength();
	if (PlayLength <= 0.0)
	{
		return TEXT("播放长度为 0");
	}

	const int32 NumSamples = FMath::Max(2, FMath::RoundToInt(PlayLength * FMath::Max(1.0f, SampleFPS)));
	const FName Bone(*BoneName);

	FVector MinLoc(TNumericLimits<float>::Max());
	FVector MaxLoc(TNumericLimits<float>::Lowest());
	FQuat FirstRot = FQuat::Identity;
	float MaxRotDeg = 0.0f;
	bool bFirst = true;
	int32 ValidSamples = 0;

	for (int32 Index = 0; Index <= NumSamples; ++Index)
	{
		const float Time = static_cast<float>(PlayLength * static_cast<double>(Index) / static_cast<double>(NumSamples));

		FAnimPoseEvaluationOptions Options;
		FAnimPose AnimPose;
		UAnimPoseExtensions::GetAnimPoseAtTime(Sequence, Time, Options, AnimPose);

		const FTransform BoneTransform = UAnimPoseExtensions::GetBonePose(AnimPose, Bone, EAnimPoseSpaces::World);
		const FVector Loc = BoneTransform.GetLocation();
		const FQuat Rot = BoneTransform.GetRotation();

		if (Loc.ContainsNaN())
		{
			continue;
		}

		MinLoc = MinLoc.ComponentMin(Loc);
		MaxLoc = MaxLoc.ComponentMax(Loc);
		++ValidSamples;

		if (bFirst)
		{
			FirstRot = Rot;
			bFirst = false;
		}
		else
		{
			const float Dot = FMath::Clamp(FMath::Abs(static_cast<float>(FirstRot | Rot)), 0.0f, 1.0f);
			MaxRotDeg = FMath::Max(MaxRotDeg, FMath::RadiansToDegrees(2.0f * FMath::Acos(Dot)));
		}
	}

	if (ValidSamples == 0)
	{
		return FString::Printf(TEXT("%s 在 %s 上没有有效采样"), *BoneName, *Sequence->GetName());
	}

	const FVector Range = MaxLoc - MinLoc;

	return FString::Printf(
		TEXT("%s | %s\n  位置范围 X=%.2f Y=%.2f Z=%.2f cm\n  位置 Min=(%.2f, %.2f, %.2f) Max=(%.2f, %.2f, %.2f)\n  旋转最大偏移 %.2f 度\n  采样 %d 帧"),
		*Sequence->GetName(), *BoneName,
		Range.X, Range.Y, Range.Z,
		MinLoc.X, MinLoc.Y, MinLoc.Z,
		MaxLoc.X, MaxLoc.Y, MaxLoc.Z,
		MaxRotDeg, ValidSamples);
}

FString UCBADevToolset::CreateIKRig(const FString& AssetPath, const FString& SkeletalMeshPath)
{
	if (LoadObject<UIKRigDefinition>(nullptr, *AssetPath) != nullptr)
	{
		return FString::Printf(TEXT("IK Rig 已存在，跳过：%s"), *AssetPath);
	}

	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *SkeletalMeshPath);
	if (Mesh == nullptr)
	{
		return FString::Printf(TEXT("加载 SkeletalMesh 失败：%s"), *SkeletalMeshPath);
	}

	const FString PackagePath = FPackageName::GetLongPackagePath(AssetPath);
	const FString AssetName = FPackageName::GetShortName(AssetPath);

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UIKRigDefinitionFactory* Factory = NewObject<UIKRigDefinitionFactory>();
	UObject* NewAsset = AssetTools.CreateAsset(AssetName, PackagePath, UIKRigDefinition::StaticClass(), Factory);

	UIKRigDefinition* Rig = Cast<UIKRigDefinition>(NewAsset);
	if (Rig == nullptr)
	{
		return FString::Printf(TEXT("创建 IK Rig 失败：%s"), *AssetPath);
	}

	UIKRigController* Controller = UIKRigController::GetController(Rig);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("IK Rig 已创建，但获取 Controller 失败：%s"), *AssetPath);
	}

	Controller->SetSkeletalMesh(Mesh);
	Rig->MarkPackageDirty();

	return FString::Printf(TEXT("已创建 IK Rig：%s（PreviewMesh=%s）"), *AssetPath, *Mesh->GetName());
}

FString UCBADevToolset::CreateIKRetargeter(const FString& AssetPath, const FString& SourceIKRigPath, const FString& TargetIKRigPath)
{
	if (LoadObject<UIKRetargeter>(nullptr, *AssetPath) != nullptr)
	{
		return FString::Printf(TEXT("Retargeter 已存在，跳过：%s"), *AssetPath);
	}

	UIKRigDefinition* SourceRig = LoadObject<UIKRigDefinition>(nullptr, *SourceIKRigPath);
	UIKRigDefinition* TargetRig = LoadObject<UIKRigDefinition>(nullptr, *TargetIKRigPath);
	if (SourceRig == nullptr) { return FString::Printf(TEXT("加载 Source IK Rig 失败：%s"), *SourceIKRigPath); }
	if (TargetRig == nullptr) { return FString::Printf(TEXT("加载 Target IK Rig 失败：%s"), *TargetIKRigPath); }

	const FString PackagePath = FPackageName::GetLongPackagePath(AssetPath);
	const FString AssetName = FPackageName::GetShortName(AssetPath);

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UIKRetargetFactory* Factory = NewObject<UIKRetargetFactory>();
	UObject* NewAsset = AssetTools.CreateAsset(AssetName, PackagePath, UIKRetargeter::StaticClass(), Factory);

	UIKRetargeter* Retargeter = Cast<UIKRetargeter>(NewAsset);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("创建 Retargeter 失败：%s"), *AssetPath);
	}

	UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("Retargeter 已创建，但获取 Controller 失败：%s"), *AssetPath);
	}

	Controller->SetIKRig(ERetargetSourceOrTarget::Source, SourceRig);
	Controller->SetIKRig(ERetargetSourceOrTarget::Target, TargetRig);
	Retargeter->MarkPackageDirty();

	return FString::Printf(TEXT("已创建 Retargeter：%s（Source=%s, Target=%s）"),
		*AssetPath, *SourceRig->GetName(), *TargetRig->GetName());
}

FString UCBADevToolset::SetPelvisMotionBones(const FString& RetargeterPath, const FString& SourceBone, const FString& TargetBone)
{
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath);
	}

	TArray<FIKRetargetPelvisMotionOp*> Ops = Retargeter->GetAllRetargetOpsOfType<FIKRetargetPelvisMotionOp>();
	if (Ops.Num() == 0)
	{
		return FString::Printf(TEXT("%s 里没有 PelvisMotionOp（先加 op）"), *Retargeter->GetName());
	}

	// 关键：FBoneReference 光设 BoneName 不够，必须 Initialize(Skeleton) 才会解析 BoneIndex。
	// 未初始化的引用在 Run() 时拿到 INDEX_NONE，等效于「骨盆骨未指定」。
	USkeleton* SourceSkeletonTemp = nullptr;
	USkeleton* TargetSkeletonTemp = nullptr;

	if (const UIKRigDefinition* SourceRig = Retargeter->GetIKRig(ERetargetSourceOrTarget::Source))
	{
		if (const USkeletalMesh* Mesh = SourceRig->GetPreviewMesh())
		{
			SourceSkeletonTemp = const_cast<USkeleton*>(Mesh->GetSkeleton());
		}
	}
	if (const UIKRigDefinition* TargetRig = Retargeter->GetIKRig(ERetargetSourceOrTarget::Target))
	{
		if (const USkeletalMesh* Mesh = TargetRig->GetPreviewMesh())
		{
			TargetSkeletonTemp = const_cast<USkeleton*>(Mesh->GetSkeleton());
		}
	}

	const USkeleton* SourceSkeleton = SourceSkeletonTemp;
	const USkeleton* TargetSkeleton = TargetSkeletonTemp;

	if (SourceSkeleton == nullptr || TargetSkeleton == nullptr)
	{
		return FString::Printf(TEXT("%s：拿不到源/目标骨架（Source=%s, Target=%s）"),
			*Retargeter->GetName(),
			SourceSkeleton ? TEXT("ok") : TEXT("null"),
			TargetSkeleton ? TEXT("ok") : TEXT("null"));
	}

	int32 Configured = 0;
	for (FIKRetargetPelvisMotionOp* Op : Ops)
	{
		if (Op == nullptr)
		{
			continue;
		}

		FIKRetargetPelvisMotionOpSettings* Settings =
			static_cast<FIKRetargetPelvisMotionOpSettings*>(Op->GetSettings());
		if (Settings == nullptr)
		{
			continue;
		}

		Settings->SourcePelvisBone.BoneName = FName(*SourceBone);
		Settings->SourcePelvisBone.Initialize(SourceSkeleton);

		Settings->TargetPelvisBone.BoneName = FName(*TargetBone);
		Settings->TargetPelvisBone.Initialize(TargetSkeleton);

		++Configured;
	}

	Retargeter->MarkPackageDirty();

	return FString::Printf(TEXT("已配置 %s 的 %d 个 PelvisMotionOp（Source=%s, Target=%s）"),
		*Retargeter->GetName(), Configured, *SourceBone, *TargetBone);
}

FString UCBADevToolset::AutoGenerateRetargetChains(const FString& IKRigPath)
{
	UIKRigDefinition* Rig = LoadObject<UIKRigDefinition>(nullptr, *IKRigPath);
	if (Rig == nullptr)
	{
		return FString::Printf(TEXT("加载 IK Rig 失败：%s"), *IKRigPath);
	}

	UIKRigController* Controller = UIKRigController::GetController(Rig);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("获取 IKRigController 失败：%s"), *IKRigPath);
	}

	const bool bApplied = Controller->ApplyAutoGeneratedRetargetDefinition();
	if (!bApplied)
	{
		return FString::Printf(
			TEXT("%s：自动生成失败（骨架未匹配到内置模板，可能是骨骼命名不符合 CC4/Fortnite/Mixamo 规范）"),
			*Rig->GetName());
	}

	Rig->MarkPackageDirty();

	const int32 ChainCount = Rig->GetRetargetChains().Num();
	return FString::Printf(TEXT("%s：自动生成成功，现有 %d 条链（会覆盖原有配置）"),
		*Rig->GetName(), ChainCount);
}

FString UCBADevToolset::RemoveRetargetChains(const FString& IKRigPath, const TArray<FString>& ChainNames)
{
	UIKRigDefinition* Rig = LoadObject<UIKRigDefinition>(nullptr, *IKRigPath);
	if (Rig == nullptr)
	{
		return FString::Printf(TEXT("加载 IK Rig 失败：%s"), *IKRigPath);
	}

	UIKRigController* Controller = UIKRigController::GetController(Rig);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("获取 IKRigController 失败：%s"), *IKRigPath);
	}

	int32 Removed = 0;
	TArray<FString> Failures;

	for (const FString& ChainName : ChainNames)
	{
		if (Controller->RemoveRetargetChain(FName(*ChainName)))
		{
			++Removed;
		}
		else
		{
			Failures.Add(ChainName);
		}
	}

	Rig->MarkPackageDirty();

	FString Message = FString::Printf(TEXT("%s：删除 %d 条链，剩余 %d 条"),
		*Rig->GetName(), Removed, Rig->GetRetargetChains().Num());

	if (Failures.Num() > 0)
	{
		Message += FString::Printf(TEXT("\n未找到：%s"), *FString::Join(Failures, TEXT(", ")));
	}

	return Message;
}

FString UCBADevToolset::BatchRetargetWithAutoGenerate(
	const TArray<FString>& AssetPaths,
	const FString& SourceMeshPath,
	const FString& TargetMeshPath,
	const FString& TargetFolder,
	const FString& Suffix)
{
	if (AssetPaths.Num() == 0)
	{
		return TEXT("AssetPaths 为空。");
	}

	USkeletalMesh* SourceMesh = LoadObject<USkeletalMesh>(nullptr, *SourceMeshPath);
	USkeletalMesh* TargetMesh = LoadObject<USkeletalMesh>(nullptr, *TargetMeshPath);
	if (SourceMesh == nullptr) { return FString::Printf(TEXT("加载 SourceMesh 失败：%s"), *SourceMeshPath); }
	if (TargetMesh == nullptr) { return FString::Printf(TEXT("加载 TargetMesh 失败：%s"), *TargetMeshPath); }

	// 复现 FProceduralRetargetAssets::AutoGenerateIKRigAsset 的流程
	// （那个类的三个方法没有导出宏，链接不到，所以在这里内联同样的步骤）
	// 关键点：用 AutoGenerateRetargetDefinition（启发式），而不是
	// ApplyAutoGeneratedRetargetDefinition（强制要求模板匹配，DMC 骨架匹配不上）
	auto MakeTempRig = [](USkeletalMesh* Mesh, const TCHAR* BaseName, FAutoCharacterizeResults& OutResults, int32& OutChains) -> UIKRigDefinition*
	{
		const FName UniqueName = MakeUniqueObjectName(
			GetTransientPackage(), UIKRigDefinition::StaticClass(), FName(BaseName),
			EUniqueObjectNameOptions::GloballyUnique);

		UIKRigDefinition* Rig = NewObject<UIKRigDefinition>(
			GetTransientPackage(), UniqueName, RF_Public | RF_Standalone);
		if (Rig == nullptr)
		{
			return nullptr;
		}

		UIKRigController* Controller = UIKRigController::GetController(Rig);
		if (Controller == nullptr)
		{
			return nullptr;
		}

		Controller->SetSkeletalMesh(Mesh);
		Controller->AutoGenerateRetargetDefinition(OutResults);
		Controller->SetRetargetDefinition(OutResults.AutoRetargetDefinition.RetargetDefinition);

		FAutoFBIKResults IKResults;
		Controller->AutoGenerateFBIK(IKResults);

		OutChains = Rig->GetRetargetChains().Num();
		return Rig;
	};

	FAutoCharacterizeResults SourceResults;
	FAutoCharacterizeResults TargetResults;
	int32 SourceChains = 0;
	int32 TargetChains = 0;

	UIKRigDefinition* SourceRig = MakeTempRig(SourceMesh, TEXT("AutoGenSourceIKRig"), SourceResults, SourceChains);
	UIKRigDefinition* TargetRig = MakeTempRig(TargetMesh, TEXT("AutoGenTargetIKRig"), TargetResults, TargetChains);

	if (SourceRig == nullptr || TargetRig == nullptr)
	{
		return TEXT("自动生成 IK Rig 失败");
	}

	// auto 只生成 8 条链（Spine 单骨、仅拇指），手指全缺。
	// 在 auto 的基础上给源侧补手指链，拿到「骨盆正确 + 手指能动」的组合。
	static const TCHAR* FingerChainSpecs[] =
	{
		TEXT("LeftIndex|L_IndexF1|L_IndexF3"),
		TEXT("LeftMiddle|L_MiddleF1|L_MiddleF3"),
		TEXT("LeftRing|L_RingF1|L_RingF3"),
		TEXT("LeftPinky|L_PinkyF1|L_PinkyF3"),
		TEXT("RightIndex|R_IndexF1|R_IndexF3"),
		TEXT("RightMiddle|R_MiddleF1|R_MiddleF3"),
		TEXT("RightRing|R_RingF1|R_RingF3"),
		TEXT("RightPinky|R_PinkyF1|R_PinkyF3"),
	};

	UIKRigController* SourceRigController = UIKRigController::GetController(SourceRig);
	int32 FingerChainsAdded = 0;
	if (SourceRigController != nullptr)
	{
		for (const TCHAR* Spec : FingerChainSpecs)
		{
			TArray<FString> Parts;
			FString(Spec).ParseIntoArray(Parts, TEXT("|"), true);
			if (Parts.Num() < 3)
			{
				continue;
			}

			const FName Result = SourceRigController->AddRetargetChain(
				FName(*Parts[0]), FName(*Parts[1]), FName(*Parts[2]), NAME_None);
			if (!Result.IsNone())
			{
				++FingerChainsAdded;
			}
		}
	}

	SourceChains = SourceRig->GetRetargetChains().Num();

	// 临时 Retargeter
	const FName RetargeterName = MakeUniqueObjectName(
		GetTransientPackage(), UIKRetargeter::StaticClass(), FName(TEXT("AutoGenRetargeter")),
		EUniqueObjectNameOptions::GloballyUnique);
	UIKRetargeter* Retargeter = NewObject<UIKRetargeter>(
		GetTransientPackage(), RetargeterName, RF_Public | RF_Standalone);

	UIKRetargeterController* RetargetController = UIKRetargeterController::GetController(Retargeter);
	if (RetargetController == nullptr)
	{
		return TEXT("创建临时 Retargeter 失败");
	}

	RetargetController->SetIKRig(ERetargetSourceOrTarget::Source, SourceRig);
	RetargetController->SetIKRig(ERetargetSourceOrTarget::Target, TargetRig);

	// 加默认 op 栈。
	// 注意：**故意不加 IKRetargetRootMotionOp** —— 它的 SourceRoot/TargetRoot 是
	// FBoneReference 且默认为空，空引用时会把 root 的变换写到无效值，污染整个骨架
	// （表现为骨盆/四肢位置错乱）。而且 MM 场景动画本就该 in-place，位移由 Mover 驱动，
	// 不需要把源动画的 800cm 根位移带过来。
	static const TCHAR* DefaultOps[] =
	{
		TEXT("/Script/IKRig.IKRetargetPelvisMotionOp"),
		TEXT("/Script/IKRig.IKRetargetFKChainsOp"),
		TEXT("/Script/IKRig.IKRetargetRunIKRigOp"),
		TEXT("/Script/IKRig.IKRetargetCurveRemapOp"),
	};
	int32 OpsAdded = 0;
	for (const TCHAR* OpType : DefaultOps)
	{
		// AddRetargetOp 内部走 FindObject，先 LoadObject 保证脚本包已加载
		LoadObject<UScriptStruct>(nullptr, OpType);
		if (RetargetController->AddRetargetOp(OpType) != INDEX_NONE)
		{
			++OpsAdded;
		}
	}

	// 把 FK 链的旋转模式从默认的 Interpolated 改成 OneToOne。
	// Interpolated 按链长比例分配旋转，源/目标链长度比不同时会产生扭曲；
	// 我们的链两边骨数一致（UpperArm→Forearm→Hand 各 3 根），1:1 复制才是正确的。
	int32 ChainsSwitchedToOneToOne = 0;
	{
		TArray<FIKRetargetFKChainsOp*> FKOps = Retargeter->GetAllRetargetOpsOfType<FIKRetargetFKChainsOp>();
		for (FIKRetargetFKChainsOp* FKOp : FKOps)
		{
			if (FKOp == nullptr)
			{
				continue;
			}

			FIKRetargetFKChainsOpSettings* FKSettings =
				static_cast<FIKRetargetFKChainsOpSettings*>(FKOp->GetSettings());
			if (FKSettings == nullptr)
			{
				continue;
			}

			for (FRetargetFKChainSettings& ChainSettings : FKSettings->ChainsToRetarget)
			{
				ChainSettings.RotationMode = EFKChainRotationMode::OneToOne;
				++ChainsSwitchedToOneToOne;
			}
		}
	}

	FIKRetargetBatchOperationInputs Inputs;
	Inputs.SourceMesh = SourceMesh;
	Inputs.TargetMesh = TargetMesh;
	Inputs.IKRetargetAsset = Retargeter;
	Inputs.TargetPath = TargetFolder;
	Inputs.Suffix = Suffix;
	Inputs.bIncludeReferencedAssets = false;
	Inputs.bOverwriteExistingFiles = true;

	int32 Missing = 0;
	for (const FString& AssetPath : AssetPaths)
	{
		UObject* Asset = LoadObject<UObject>(nullptr, *AssetPath);
		if (Asset != nullptr)
		{
			Inputs.AssetsToRetarget.Add(FAssetData(Asset));
		}
		else
		{
			++Missing;
		}
	}

	if (Inputs.AssetsToRetarget.Num() == 0)
	{
		return FString::Printf(TEXT("没有可重定向的动画（加载失败 %d 个）"), Missing);
	}

	const TArray<FAssetData> Results = UIKRetargetBatchOperation::RunBatchRetarget(Inputs);

	// 输出两侧自动生成链的详情，便于和手工链对比
	auto FormatChains = [](const UIKRigDefinition* Rig) -> FString
	{
		if (Rig == nullptr)
		{
			return TEXT("<null>");
		}

		TArray<FString> Lines;
		for (const FBoneChain& Chain : Rig->GetRetargetChains())
		{
			Lines.Add(FString::Printf(TEXT("%s(%s->%s)"),
				*Chain.ChainName.ToString(),
				*Chain.StartBone.BoneName.ToString(),
				*Chain.EndBone.BoneName.ToString()));
		}

		return FString::Join(Lines, TEXT(", "));
	};

	return FString::Printf(
		TEXT("AutoGenerate 重定向完成：输入 %d，输出 %d，加载失败 %d\n  源链 %d 条：%s\n  目标链 %d 条：%s\n  默认 Op 添加 %d/5\n  输出目录 %s"),
		Inputs.AssetsToRetarget.Num(), Results.Num(), Missing,
		SourceChains, *FormatChains(SourceRig),
		TargetChains, *FormatChains(TargetRig),
		OpsAdded, *TargetFolder);
}

FString UCBADevToolset::OptimizeFingerChains(const FString& IKRigPath)
{
	UIKRigDefinition* Rig = LoadObject<UIKRigDefinition>(nullptr, *IKRigPath);
	if (Rig == nullptr)
	{
		return FString::Printf(TEXT("加载 IK Rig 失败：%s"), *IKRigPath);
	}

	UIKRigController* Controller = UIKRigController::GetController(Rig);
	if (Controller == nullptr)
	{
		return FString::Printf(TEXT("获取 IKRigController 失败：%s"), *IKRigPath);
	}

	// 1) 先删掉 8 条独立掌骨链（左右各 4，拇指没有掌骨）
	static const TCHAR* MetacarpalChains[] =
	{
		TEXT("LeftIndexMetacarpal"),
		TEXT("LeftMiddleMetacarpal"),
		TEXT("LeftRingMetacarpal"),
		TEXT("LeftPinkyMetacarpal"),
		TEXT("RightIndexMetacarpal"),
		TEXT("RightMiddleMetacarpal"),
		TEXT("RightRingMetacarpal"),
		TEXT("RightPinkyMetacarpal"),
	};

	int32 RemovedChains = 0;
	for (const TCHAR* ChainName : MetacarpalChains)
	{
		if (Controller->RemoveRetargetChain(FName(ChainName)))
		{
			++RemovedChains;
		}
	}

	// 2) 把手指链的 Start 前移到掌骨，让链包含掌骨那一级
	struct FFingerChainFix
	{
		const TCHAR* ChainName;
		const TCHAR* NewStartBone;
	};
	static const FFingerChainFix FingerFixes[] =
	{
		{ TEXT("LeftIndex"),  TEXT("index_metacarpal_l") },
		{ TEXT("LeftMiddle"), TEXT("middle_metacarpal_l") },
		{ TEXT("LeftRing"),   TEXT("ring_metacarpal_l") },
		{ TEXT("LeftPinky"),  TEXT("pinky_metacarpal_l") },
		{ TEXT("RightIndex"), TEXT("index_metacarpal_r") },
		{ TEXT("RightMiddle"),TEXT("middle_metacarpal_r") },
		{ TEXT("RightRing"),  TEXT("ring_metacarpal_r") },
		{ TEXT("RightPinky"), TEXT("pinky_metacarpal_r") },
	};

	int32 FixedChains = 0;
	TArray<FString> Failures;
	for (const FFingerChainFix& Fix : FingerFixes)
	{
		if (Controller->SetRetargetChainStartBone(FName(Fix.ChainName), FName(Fix.NewStartBone)))
		{
			++FixedChains;
		}
		else
		{
			Failures.Add(FString::Printf(TEXT("%s -> %s"), Fix.ChainName, Fix.NewStartBone));
		}
	}

	Rig->MarkPackageDirty();

	FString Message = FString::Printf(
		TEXT("%s：删除掌骨链 %d/8，手指链 Start 前移 %d/8，现有链 %d 条"),
		*Rig->GetName(), RemovedChains, FixedChains, Rig->GetRetargetChains().Num());

	if (Failures.Num() > 0)
	{
		Message += TEXT("\n失败：") + FString::Join(Failures, TEXT(", "));
	}

	return Message;
}

FString UCBADevToolset::GetBoneRefTransform(const FString& SkeletalMeshPath, const FString& BoneName)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *SkeletalMeshPath);
	if (Mesh == nullptr)
	{
		return FString::Printf(TEXT("加载 SkeletalMesh 失败：%s"), *SkeletalMeshPath);
	}

	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	const int32 BoneIndex = RefSkeleton.FindBoneIndex(FName(*BoneName));
	if (BoneIndex == INDEX_NONE)
	{
		return FString::Printf(TEXT("%s 里没有骨骼 %s"), *Mesh->GetName(), *BoneName);
	}

	const FTransform& Local = RefSkeleton.GetRefBonePose()[BoneIndex];
	const FVector Loc = Local.GetLocation();
	const FRotator Rot = Local.GetRotation().Rotator();
	const FVector Scale = Local.GetScale3D();
	const FName ParentName = (RefSkeleton.GetParentIndex(BoneIndex) != INDEX_NONE)
		? RefSkeleton.GetBoneName(RefSkeleton.GetParentIndex(BoneIndex))
		: NAME_None;

	return FString::Printf(
		TEXT("%s (父=%s)\n  Loc=(%.2f, %.2f, %.2f)\n  Rot=(Pitch=%.2f, Yaw=%.2f, Roll=%.2f)\n  Scale=(%.3f, %.3f, %.3f)"),
		*BoneName, *ParentName.ToString(),
		Loc.X, Loc.Y, Loc.Z,
		Rot.Pitch, Rot.Yaw, Rot.Roll,
		Scale.X, Scale.Y, Scale.Z);
}

FString UCBADevToolset::AlignFingerRetargetPose(
	const FString& RetargeterPath,
	const TArray<FString>& BonePairs,
	bool bInvertOffset,
	bool bTargetSide,
	float BlendAlpha)
{
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath);
	}

	UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (Controller == nullptr)
	{
		return TEXT("获取 IKRetargeterController 失败");
	}

	const UIKRigDefinition* SourceRig = Retargeter->GetIKRig(ERetargetSourceOrTarget::Source);
	const UIKRigDefinition* TargetRig = Retargeter->GetIKRig(ERetargetSourceOrTarget::Target);
	if (SourceRig == nullptr || TargetRig == nullptr)
	{
		return TEXT("Retargeter 缺少 Source 或 Target IK Rig");
	}

	const USkeletalMesh* SourceMesh = SourceRig->GetPreviewMesh();
	const USkeletalMesh* TargetMesh = TargetRig->GetPreviewMesh();
	if (SourceMesh == nullptr || TargetMesh == nullptr)
	{
		return TEXT("Source 或 Target IK Rig 没有 preview mesh");
	}

	const FReferenceSkeleton& SrcRef = SourceMesh->GetRefSkeleton();
	const FReferenceSkeleton& TgtRef = TargetMesh->GetRefSkeleton();

	int32 Applied = 0;
	TArray<FString> Failures;

	for (const FString& Pair : BonePairs)
	{
		TArray<FString> Parts;
		Pair.ParseIntoArray(Parts, TEXT("|"), true);
		if (Parts.Num() < 2)
		{
			continue;
		}

		const int32 SrcIdx = SrcRef.FindBoneIndex(FName(*Parts[0]));
		const int32 TgtIdx = TgtRef.FindBoneIndex(FName(*Parts[1]));
		if (SrcIdx == INDEX_NONE || TgtIdx == INDEX_NONE)
		{
			Failures.Add(FString::Printf(TEXT("%s(源%d/目标%d)"), *Pair, SrcIdx, TgtIdx));
			continue;
		}

		const FQuat SrcRefRot = SrcRef.GetRefBonePose()[SrcIdx].GetRotation();
		const FQuat TgtRefRot = TgtRef.GetRefBonePose()[TgtIdx].GetRotation();

		// 目标骨可能在 ref pose 里比源骨多一级（GASP 的手指有独立掌骨，DMC 没有）。
		// 该中间骨不参与重定向、保持 ref pose，所以要把它的旋转除掉，
		// 才能让手指的**世界朝向**与源一致：
		//   LocalPose = RefPose(self) * Delta = ParentRefPose.Inverse() * SourceRef
		// 推导依据：IKRetargetProcessor.cpp:77 `LocalBoneRotation = RefPoseLocal * BoneDelta`
		FQuat ParentRefRot = FQuat::Identity;
		const int32 ParentIdx = TgtRef.GetParentIndex(TgtIdx);
		if (ParentIdx != INDEX_NONE)
		{
			ParentRefRot = TgtRef.GetRefBonePose()[ParentIdx].GetRotation();
		}

		const FQuat FullOffset = bInvertOffset
			? (ParentRefRot * TgtRefRot * SrcRefRot.Inverse())
			: (TgtRefRot.Inverse() * ParentRefRot.Inverse() * SrcRefRot);

		// BlendAlpha 从 identity 插值到完整补偿，用于控制收拢强度
		const FQuat Offset = FMath::IsNearlyEqual(BlendAlpha, 1.0f)
			? FullOffset
			: FQuat::Slerp(FQuat::Identity, FullOffset, FMath::Clamp(BlendAlpha, 0.0f, 1.0f));

		// 按调用方要求写源侧或目标侧
		const FName BoneToOffset = bTargetSide ? FName(*Parts[1]) : FName(*Parts[0]);
		const ERetargetSourceOrTarget SideToWrite = bTargetSide
			? ERetargetSourceOrTarget::Target
			: ERetargetSourceOrTarget::Source;

		Controller->SetRotationOffsetForRetargetPoseBone(BoneToOffset, Offset, SideToWrite);
		++Applied;
	}

	Retargeter->MarkPackageDirty();

	FString Message = FString::Printf(TEXT("%s：对齐 %d/%d 根手指骨（%s侧, bInvert=%d, Alpha=%.2f）"),
		*Retargeter->GetName(), Applied, BonePairs.Num(),
		bTargetSide ? TEXT("Target") : TEXT("Source"),
		bInvertOffset ? 1 : 0, BlendAlpha);

	if (Failures.Num() > 0)
	{
		Message += TEXT("\n未找到：") + FString::Join(Failures, TEXT(", "));
	}

	return Message;
}

FString UCBADevToolset::GetRetargetPoseBoneOffset(
	const FString& RetargeterPath,
	const FString& BoneName,
	bool bSourceSide)
{
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath);
	}

	UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (Controller == nullptr)
	{
		return TEXT("获取 IKRetargeterController 失败");
	}

	const ERetargetSourceOrTarget Side = bSourceSide
		? ERetargetSourceOrTarget::Source
		: ERetargetSourceOrTarget::Target;

	const FQuat Offset = Controller->GetRotationOffsetForRetargetPoseBone(FName(*BoneName), Side);
	const FRotator Rot = Offset.Rotator();

	return FString::Printf(TEXT("%s (%s) 偏移：Pitch=%.2f Yaw=%.2f Roll=%.2f"),
		*BoneName, bSourceSide ? TEXT("Source") : TEXT("Target"),
		Rot.Pitch, Rot.Yaw, Rot.Roll);
}

FString UCBADevToolset::GetBonePoseAtFrame(
	const FString& AnimPath,
	const FString& BoneName,
	float Time)
{
	UAnimSequence* Anim = LoadObject<UAnimSequence>(nullptr, *AnimPath);
	if (Anim == nullptr)
	{
		return FString::Printf(TEXT("加载动画失败：%s"), *AnimPath);
	}

	const IAnimationDataModel* DataModel = Anim->GetDataModel();
	if (DataModel == nullptr)
	{
		return FString::Printf(TEXT("%s 没有 DataModel"), *Anim->GetName());
	}

	const FName Bone = FName(*BoneName);
	if (!DataModel->IsValidBoneTrackName(Bone))
	{
		return FString::Printf(TEXT("%s 里没有骨骼 %s"), *Anim->GetName(), *BoneName);
	}

	// EvaluateBoneTrackTransform 需要帧号（FFrameTime），不是秒
	const double SamplingRate = Anim->GetSamplingFrameRate().AsDecimal();
	const FFrameTime FrameTime = FFrameTime::FromDecimal(Time * SamplingRate);
	const FTransform Local = DataModel->EvaluateBoneTrackTransform(
		Bone, FrameTime, EAnimInterpolationType::Linear);
	const FRotator Rot = Local.GetRotation().Rotator();
	const FVector Loc = Local.GetLocation();

	return FString::Printf(
		TEXT("%s | %s @ %.3fs\n  Rot=(Pitch=%.2f, Yaw=%.2f, Roll=%.2f)\n  Loc=(%.2f, %.2f, %.2f)"),
		*Anim->GetName(), *BoneName, Time,
		Rot.Pitch, Rot.Yaw, Rot.Roll,
		Loc.X, Loc.Y, Loc.Z);
}

FString UCBADevToolset::RemoveRetargetOpByIndex(const FString& RetargeterPath, int32 OpIndex)
{
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (Retargeter == nullptr)
	{
		return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath);
	}

	UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (Controller == nullptr)
	{
		return TEXT("获取 IKRetargeterController 失败");
	}

	const int32 OpCountBefore = Controller->GetNumRetargetOps();
	if (!Controller->RemoveRetargetOp(OpIndex))
	{
		return FString::Printf(TEXT("%s：删除索引 %d 的 op 失败（当前共 %d 个）"),
			*Retargeter->GetName(), OpIndex, OpCountBefore);
	}

	Retargeter->MarkPackageDirty();

	return FString::Printf(TEXT("%s：已删除索引 %d 的 op（%d -> %d 个）"),
		*Retargeter->GetName(), OpIndex, OpCountBefore, Controller->GetNumRetargetOps());
}

FString UCBADevToolset::BatchRetargetFolder(
	const FString& SourceFolderPath,
	const FString& SourceMeshPath,
	const FString& TargetMeshPath,
	const FString& RetargeterPath,
	const FString& TargetRootFolder,
	const FString& Suffix)
{
	USkeletalMesh* SourceMesh = LoadObject<USkeletalMesh>(nullptr, *SourceMeshPath);
	USkeletalMesh* TargetMesh = LoadObject<USkeletalMesh>(nullptr, *TargetMeshPath);
	UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, *RetargeterPath);
	if (SourceMesh == nullptr) { return FString::Printf(TEXT("加载 SourceMesh 失败：%s"), *SourceMeshPath); }
	if (TargetMesh == nullptr) { return FString::Printf(TEXT("加载 TargetMesh 失败：%s"), *TargetMeshPath); }
	if (Retargeter == nullptr) { return FString::Printf(TEXT("加载 Retargeter 失败：%s"), *RetargeterPath); }

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();

	TArray<FAssetData> AllAssets;
	Registry.GetAssetsByPath(FName(*SourceFolderPath), AllAssets, /*bRecursive*/ true);

	// 按所在目录分组（保持源分类结构）
	TMap<FString, TArray<FAssetData>> AssetsByFolder;
	for (const FAssetData& Asset : AllAssets)
	{
		const UClass* AssetClass = Asset.GetClass();
		if (AssetClass == nullptr || !AssetClass->IsChildOf(UAnimSequence::StaticClass()))
		{
			continue;
		}

		AssetsByFolder.FindOrAdd(Asset.PackagePath.ToString()).Add(Asset);
	}

	if (AssetsByFolder.Num() == 0)
	{
		return FString::Printf(TEXT("%s 下没有 AnimSequence"), *SourceFolderPath);
	}

	int32 TotalInput = 0;
	int32 TotalOutput = 0;
	TArray<FString> FolderSummary;

	for (const TPair<FString, TArray<FAssetData>>& Pair : AssetsByFolder)
	{
		FString RelativePath = Pair.Key;
		RelativePath.RemoveFromStart(SourceFolderPath);
		RelativePath.RemoveFromStart(TEXT("/"));

		const FString TargetPath = RelativePath.IsEmpty()
			? TargetRootFolder
			: TargetRootFolder + TEXT("/") + RelativePath;

		FIKRetargetBatchOperationInputs Inputs;
		Inputs.SourceMesh = SourceMesh;
		Inputs.TargetMesh = TargetMesh;
		Inputs.IKRetargetAsset = Retargeter;
		Inputs.TargetPath = TargetPath;
		Inputs.Suffix = Suffix;
		Inputs.bIncludeReferencedAssets = false;
		Inputs.bOverwriteExistingFiles = true;

		// 必须逐个触发加载再塞进 AssetsToRetarget。
		// AssetRegistry 的 FAssetData 只有磁盘元数据，UObject 未加载；
		// 直接交给 RunBatchRetarget 拿不到动画数据，会**静默复制资产而不重定向**。
		Inputs.AssetsToRetarget.Reserve(Pair.Value.Num());
		for (const FAssetData& AssetData : Pair.Value)
		{
			AssetData.GetAsset();
			Inputs.AssetsToRetarget.Add(AssetData);
		}

		if (Inputs.AssetsToRetarget.Num() == 0)
		{
			continue;
		}

		const TArray<FAssetData> Results = UIKRetargetBatchOperation::RunBatchRetarget(Inputs);
		TotalInput += Pair.Value.Num();
		TotalOutput += Results.Num();

		FolderSummary.Add(FString::Printf(TEXT("%s: %d -> %d"),
			RelativePath.IsEmpty() ? TEXT("<root>") : *RelativePath,
			Pair.Value.Num(), Results.Num()));
	}

	return FString::Printf(
		TEXT("按目录重定向完成：%s\n  目录 %d 个，输入 %d 段，输出 %d 段\n  输出根目录 %s\n%s"),
		*SourceFolderPath, AssetsByFolder.Num(), TotalInput, TotalOutput, *TargetRootFolder,
		*FString::Join(FolderSummary, TEXT("\n")));
}
