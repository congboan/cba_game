// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"
#include "CBADevToolset.generated.h"

/**
 * 项目 MCP Toolset —— 把编辑器侧的工具操作暴露给 AI。
 *
 * 注册机制：UToolsetDefinition 的子类，其 UFUNCTION 只要带 meta=(AICallable)
 * 就会被 ToolsetRegistry 收进 MCP（ToolsetDefinition.h:14-16 的约定）。
 *
 * 有了它，批量烘焙 Phase 曲线这类操作不需要人点右键 —— AI 直接调。
 * 本类属于编辑器模块 cba_gameEditor，不进游戏包。
 */
UCLASS()
class CBA_GAMEEDITOR_API UCBADevToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * 批量为动画烘焙 Phase 曲线（步态相位，±1 交替三角波）。
	 *
	 * 数据来源是动画上的脚步 Notify（由引擎 UFootstepAnimEventsModifier 生成，
	 * 默认落在 "FootAnimEvents" 轨道），不再采样骨骼找最低点。
	 * 详细算法与「为什么不用 0→1 单调」见 CBAAnimModifier_BakePhaseCurve.h。
	 *
	 * 注意：UToolsetDefinition 的工具函数**必须是 static**，
	 * 否则 ToolsetRegistry 会报 "is not static and will not be added as a Tool"
	 * 并整体拒绝注册（2026-10-29 实测）。
	 *
	 * @param AssetPaths       动画资产路径列表（如 /DMC_V_Assets/Retargeted/Nero/Animations/Move/AS_Nero_Walk_loop）
	 * @param CurveName        曲线名，需与 Schema 的 Curve 通道一致（默认 Phase）
	 * @param NotifyTrackName  脚步 Notify 所在的轨道名；空串表示不过滤轨道
	 * @return 逐资产的结果汇总
	 */
	UFUNCTION(meta = (AICallable))
	static FString BakePhaseCurveForAssets(const TArray<FString>& AssetPaths, const FString& CurveName, const FString& NotifyTrackName);

	/**
	 * 列出某个 SkeletalMesh 的骨骼名，可按子串过滤。
	 * 用途：确认脚骨命名（不同来源的骨架命名差异很大）。
	 */
	UFUNCTION(meta = (AICallable))
	static TArray<FString> ListBones(const FString& SkeletalMeshPath, const FString& NameFilter);

	/**
	 * 检查一批动画是否已带指定曲线（用于确认烘焙结果）。
	 */
	UFUNCTION(meta = (AICallable))
	static FString HasCurveOnAssets(const TArray<FString>& AssetPaths, const FString& CurveName);

	/**
	 * 列出某个 AnimSequence 的骨骼轨道名，可按子串过滤。
	 * 用途：确认动画到底给哪些骨骼存了轨道（DMC5 的动画可能剔除未变化骨骼）。
	 */
	UFUNCTION(meta = (AICallable))
	static TArray<FString> ListAnimationTracks(const FString& AssetPath, const FString& NameFilter);

	/**
	 * 向 PoseSearchDatabase 批量添加动画条目。
	 *
	 * 为什么需要这个函数：`DatabaseAnimationAssets` 是 USTRUCT 数组，
	 * MCP 的 set_properties 无法写入（实测报 could not be set），
	 * 必须走 `UPoseSearchDatabase::AddAnimationAsset()`（PoseSearchDatabase.h:656）。
	 *
	 * @param DatabasePath   目标 Database 资产路径
	 * @param AnimationPaths 要添加的 AnimSequence 路径
	 * @param bDisableReselection 循环动画建议 true，避免同一循环内跳帧
	 */
	UFUNCTION(meta = (AICallable))
	static FString PopulatePoseSearchDatabase(const FString& DatabasePath, const TArray<FString>& AnimationPaths, bool bDisableReselection);

	/**
	 * 批量重定向动画（IK Retargeter）。
	 *
	 * 为什么需要这个函数：`UIKRetargetBatchOperation::RunBatchRetarget` 虽然是
	 * BlueprintCallable（IKRetargetBatchOperation.h:193），但 MCP 只能调 toolset 注册的函数，
	 * 所以在这里包一层。
	 *
	 * @param AssetPaths        源动画资产路径
	 * @param SourceMeshPath    源 SkeletalMesh（如 SKM_UEFN_Mannequin）
	 * @param TargetMeshPath    目标 SkeletalMesh（如 nero__pl0000_nero）
	 * @param RetargeterPath    IK Retargeter 资产
	 * @param TargetFolder      输出目录（如 /DMC_V_Assets/Characters/Nero/Animations/Retargeted）
	 * @param Suffix            输出文件名后缀（便于区分来源）
	 */
	UFUNCTION(meta = (AICallable))
	static FString BatchRetargetAnimations(
		const TArray<FString>& AssetPaths,
		const FString& SourceMeshPath,
		const FString& TargetMeshPath,
		const FString& RetargeterPath,
		const FString& TargetFolder,
		const FString& Suffix);

	/**
	 * 列出 IK Rig 的 Retarget Chains（链名 + 起止骨）。
	 *
	 * 用途：IK Retargeter 靠**链名**配对，源/目标两侧链名不一致时重定向会静默产出
	 * 无运动的动画（"成功"但脚不动）。用这个函数直接比对两侧链名。
	 * 依据：`UIKRigDefinition::GetRetargetChains()`（IKRigDefinition.h:228，public）。
	 */
	UFUNCTION(meta = (AICallable))
	static TArray<FString> ListRetargetChains(const FString& IKRigPath);

	/**
	 * 给 IK Rig 批量添加 Retarget Chain。
	 *
	 * 关键点：`UIKRigController::AddRetargetChain` **没有 UFUNCTION 标记**
	 * （IKRigController.h:310），所以 Python / 蓝图都调不到，但它是 public `UE_API`，
	 * **C++ 可以直接调用** —— 这正是本函数存在的理由。
	 *
	 * @param IKRigPath  目标 IK Rig 资产路径
	 * @param ChainSpecs 每条链一条字符串，格式 "链名|起始骨|结束骨"
	 *                   （如 "LeftLeg|L_Thigh|L_Foot"）
	 */
	UFUNCTION(meta = (AICallable))
	static FString AddRetargetChains(const FString& IKRigPath, const TArray<FString>& ChainSpecs);

	/**
	 * 列出 IK Retargeter 的 Op 栈。
	 *
	 * 背景：Retargeter 的 `RetargetOps` 为空时，批量重定向会「成功」但不复制任何骨骼，
	 * 产出 A-pose（骨架对、长度对、但脚不动）。这是链配对之外的第二个静默失败点。
	 */
	UFUNCTION(meta = (AICallable))
	static TArray<FString> ListRetargetOps(const FString& RetargeterPath);

	/**
	 * 向 IK Retargeter 添加 Op。
	 *
	 * @param OpTypes UScriptStruct 完整路径，如 "/Script/IKRig.FIKRetargetPoseOp"、
	 *                "/Script/IKRig.FIKRetargetFKChainsOp"
	 *                （内部走 FindObject<UScriptStruct>，见 IKRetargeterController.cpp:199）
	 */
	UFUNCTION(meta = (AICallable))
	static FString AddRetargetOps(const FString& RetargeterPath, const TArray<FString>& OpTypes);

	/**
	 * 采样某根骨骼在一段动画里的运动范围（位置 min/max + 旋转最大偏移角）。
	 *
	 * 用途：定量诊断重定向质量。例如
	 *   - 骨盆是否真的在动（位置范围接近 0 就是被固定了）
	 *   - 手臂幅度是否与源一致（旋转范围差太多说明 retarget pose 有问题）
	 *
	 * @param SampleFPS 采样率，30 足够
	 */
	UFUNCTION(meta = (AICallable))
	static FString SampleBoneMotion(const FString& AssetPath, const FString& BoneName, float SampleFPS);

	/**
	 * 创建 IK Rig 资产并绑定 SkeletalMesh。
	 *
	 * `IKRigDefinition` 不是 DataAsset，`DataAssetTools.create` 建不了；
	 * 但 `UIKRigDefinitionFactory` 存在（IKRigDefinitionFactory.h），
	 * 用 `IAssetTools::CreateAsset` 可以创建。
	 *
	 * @param AssetPath        新资产路径（不含扩展名），如 /DMC_V_Assets/Characters/Dante/Rigs/IK_Dante
	 * @param SkeletalMeshPath 绑定的 SkeletalMesh（决定 Preview Mesh 与骨架）
	 */
	UFUNCTION(meta = (AICallable))
	static FString CreateIKRig(const FString& AssetPath, const FString& SkeletalMeshPath);

	/**
	 * 创建 IK Retargeter 资产并绑定 Source / Target IK Rig。
	 *
	 * 依据：`UIKRetargetFactory`（RetargetEditor/IKRetargetFactory.h）
	 * + `UIKRetargeterController::SetIKRig`。
	 */
	UFUNCTION(meta = (AICallable))
	static FString CreateIKRetargeter(const FString& AssetPath, const FString& SourceIKRigPath, const FString& TargetIKRigPath);

	/**
	 * 配置 Retargeter 里 PelvisMotionOp 的源/目标骨盆骨。
	 *
	 * 为什么必须设：`PelvisMotionOp` 的 SourcePelvisBone / TargetPelvisBone 默认为空
	 * （PelvisMotionOp.h:21-26）。为空时该 op 不做任何事，重定向结果里骨盆完全静止、
	 * 旋转 0 度 —— 表现为"骨盆被钉住，身体在错误基座上扭"。
	 *
	 * @param SourceBone DMC 侧的骨盆骨名（如 Hip）
	 * @param TargetBone GASP 侧的骨盆骨名（如 pelvis）
	 */
	UFUNCTION(meta = (AICallable))
	static FString SetPelvisMotionBones(const FString& RetargeterPath, const FString& SourceBone, const FString& TargetBone);

	/**
	 * 用 UE 的 Auto Characterizer 自动生成 Retarget Chains（等价于编辑器里的
	 * "Auto Generate Retarget Chains" 按钮）。
	 *
	 * 为什么需要：手工配的链虽然名字能对上，但缺模板里的轴系修正和比例参数，
	 * 重定向后会出现骨盆塌陷、部件错位。Auto Generate 会匹配内置模板
	 * （Reallusion CC4 / Fortnite Humanoid / Mixamo 等），结果明显更准。
	 *
	 * 依据：`UIKRigController::ApplyAutoGeneratedRetargetDefinition()`
	 * （IKRigController.cpp:470，内部调 AutoCharacterizer + SetRetargetDefinition，
	 * **会覆盖** IK Rig 现有的 Retarget Definition）。
	 */
	UFUNCTION(meta = (AICallable))
	static FString AutoGenerateRetargetChains(const FString& IKRigPath);

	/**
	 * 删除 IK Rig 里指定名字的 Retarget Chain。
	 *
	 * 用途：`AutoGenerateRetargetChains` 生成的链可能和手工链冲突（同名链会被自动加
	 * `_0` 后缀变成两条），需要清掉其中一组。
	 * 依据：`UIKRigController::RemoveRetargetChain(FName)`（IKRigController.h:314）。
	 */
	UFUNCTION(meta = (AICallable))
	static FString RemoveRetargetChains(const FString& IKRigPath, const TArray<FString>& ChainNames);

	/**
	 * 批量重定向，但**自动生成 Retargeter**（等价于 Retarget Animations 窗口里的
	 * "Auto Generate Retargeter" 复选框）。
	 *
	 * 为什么需要：磁盘上的 IK Rig 链如果和骨架模板对不上（DMC 的 RE Engine 命名
	 * 不在 CC4/Fortnite 模板识别范围内），手工链和 auto 链都不理想。
	 * 而 UI 的 auto 流程是 **在内存里按骨架模板现造 IK Rig + Retargeter**
	 * （`FProceduralRetargetAssets`，SRetargetAnimAssetsWindow.h:162），
	 * 完全绕开磁盘资产，效果明显更好。
	 *
	 * 依据：`SRetargetAnimAssetsWindow.cpp:1374-1381` 的 auto generate 分支。
	 */
	UFUNCTION(meta = (AICallable))
	static FString BatchRetargetWithAutoGenerate(
		const TArray<FString>& AssetPaths,
		const FString& SourceMeshPath,
		const FString& TargetMeshPath,
		const FString& TargetFolder,
		const FString& Suffix);

	/**
	 * 优化手指链：把 GASP 的掌骨（metacarpal）纳入手指链，并删掉独立的掌骨链。
	 *
	 * 背景：GASP 的手是 hand → metacarpal → _01 → _02 → _03（4 级），
	 * DMC 是 Hand → F1 → F2 → F3（3 级），没有掌骨。
	 * 原来的目标链 LeftIndex(index_01 → index_03) 把掌骨甩在链外，
	 * 掌骨保持 reference pose，导致指节承担了多余旋转（视觉上过度弯曲）。
	 *
	 * 优化后：LeftIndex(metacarpal → index_03)，4 骨对源 3 骨，
	 * 用 Interpolated 按比例分配，掌骨承担一部分旋转。
	 *
	 * 注意：必须**先删掌骨链再改手指链 Start**，否则同一根骨会出现在两条链里。
	 * 依据：`UIKRigController::SetRetargetChainStartBone`（IKRigController.h:322）、
	 * `RemoveRetargetChain`（:314）。
	 */
	UFUNCTION(meta = (AICallable))
	static FString OptimizeFingerChains(const FString& IKRigPath);

	/**
	 * 按目录批量重定向：递归找出源目录下所有 AnimSequence，**按子目录分组**分别重定向，
	 * 输出保持与源一致的分类结构。
	 *
	 * 为什么需要：一个角色有 20+ 个动画目录、几百段动画，逐个拼路径调用不现实。
	 * 本函数一次处理整个角色目录。
	 *
	 * 依据：`IAssetRegistry::GetAssetsByPath` + `UIKRetargetBatchOperation::RunBatchRetarget`。
	 *
	 * @param SourceFolderPath 源根目录（如 /DMC_V_Assets/Characters/Dante/Animations）
	 * @param TargetRootFolder 输出根目录（如 /Game/Characters/UEFN_Mannequin/Animations/RetargetedFromDMC）
	 *                         子目录结构会按源相对路径自动重建
	 */
	UFUNCTION(meta = (AICallable))
	static FString BatchRetargetFolder(
		const FString& SourceFolderPath,
		const FString& SourceMeshPath,
		const FString& TargetMeshPath,
		const FString& RetargeterPath,
		const FString& TargetRootFolder,
		const FString& Suffix);

	/**
	 * 读取骨骼在 reference pose 里的**局部变换**（相对父骨）。
	 *
	 * 用途：诊断跨骨架重定向的轴向不匹配。IK Retargeter 复制的是
	 * 「相对于 retarget pose 的 delta 旋转」，如果两边骨骼的局部轴
	 * （尤其 roll）差 90°，同一角度会弯到完全不同的方向——
	 * 表现为手指「横向弯曲」而不是向前弯。
	 *
	 * 返回 Loc / Rot(Pitch,Yaw,Roll) / Scale，便于两边逐骨对比。
	 */
	UFUNCTION(meta = (AICallable))
	static FString GetBoneRefTransform(const FString& SkeletalMeshPath, const FString& BoneName);

	/**
	 * 自动对齐手指的 Retarget Pose 旋转偏移。
	 *
	 * 背景：DMC 的 `L_Hand` 在 ref pose 里 Roll=50.59°，GASP 的 `index_metacarpal_l`
	 * 只有 1.78°，差约 50°；再叠加 `L_IndexF1`(Roll 10.88) 与 `index_01_l`(Roll -1.02)，
	 * 累计约 60°。该基准差异沿手指链放大，导致源用 Pitch 弯、目标变成 Yaw 弯
	 * ——即重定向后手指「横向弯曲」而非向前弯。
	 *
	 * 做法：对每对源/目标指骨计算
	 *   Offset = TargetRefLocalRot * SourceRefLocalRot.Inverse()
	 * 写进源侧 retarget pose 的旋转偏移，使两边在 retarget pose 下局部朝向一致。
	 *
	 * 依据：`UIKRetargeterController::SetRotationOffsetForRetargetPoseBone`
	 * （IKRetargeterController.h:414）。
	 *
	 * @param BonePairs 每项 "源骨名|目标骨名"，如 "L_IndexF1|index_01_l"
	 * @param bInvertOffset true 时改用 Source * Target.Inverse()，用于方向试错
	 * @param bTargetSide true 写目标侧（IK_UEFN_Mannequin）的 retarget pose，
	 *        false 写源侧（IK_Nero）。改目标侧可保持源 A-pose 基准不变。
	 */
	UFUNCTION(meta = (AICallable))
	static FString AlignFingerRetargetPose(
		const FString& RetargeterPath,
		const TArray<FString>& BonePairs,
		bool bInvertOffset,
		bool bTargetSide,
		float BlendAlpha);

	/** 读取某根骨在当前 retarget pose 里的旋转偏移，用于验证对齐结果。 */
	UFUNCTION(meta = (AICallable))
	static FString GetRetargetPoseBoneOffset(
		const FString& RetargeterPath,
		const FString& BoneName,
		bool bSourceSide);

	/**
	 * 读取某根骨在动画某一帧的**局部旋转**（Pitch/Yaw/Roll）。
	 *
	 * 为什么需要：`SampleBoneMotion` 只统计「旋转最大偏移」这个角度，
	 * 而四元数 A⁻¹B 与 BA⁻¹ 的旋转角相同（只有轴不同），
	 * 所以它**无法区分"向前弯"和"向侧弯"**。诊断手指弯曲方向必须看三轴分量。
	 */
	UFUNCTION(meta = (AICallable))
	static FString GetBonePoseAtFrame(
		const FString& AnimPath,
		const FString& BoneName,
		float Time);

	/**
	 * 按索引删除 Retargeter 的一个 op。
	 *
	 * 主要用途：删掉 `IKRetargetRootMotionOp`。它的 `SourceRoot`/`TargetRoot`
	 * 是空 FBoneReference，空引用时会把 root 变换写成无效值污染整个骨架
	 * （骨盆掉地面、四肢错位）。MM 场景动画本就该 in-place，不需要它。
	 *
	 * 依据：`UIKRetargeterController::RemoveRetargetOp(int32)`（:116）。
	 */
	UFUNCTION(meta = (AICallable))
	static FString RemoveRetargetOpByIndex(const FString& RetargeterPath, int32 OpIndex);

	/**
	 * 用 Interchange 导入 FBX —— 等价于编辑器里的 File > Import。
	 *
	 * 为什么需要这个函数：引擎自带的
	 * `editor_toolset.toolsets.skeletal_mesh.SkeletalMeshTools.import_file`
	 * 在 `EditorToolset/Content/Python/editor_toolset/toolsets/skeletal_mesh.py:64`
	 * 硬编码了 `factory=unreal.FbxFactory()`，强制走老 FBX 工厂。实测该路径对
	 * **同一份 FBX** 的骨架与网格应用了不同的单位/轴向转换：
	 *   Skeleton 的 pelvis = (0, -1.07, 0)  米制 Y-up
	 *   Mesh bounds 高度   = 194.317        厘米制 Z-up
	 * 蒙皮后网格被压到 1/100。`UInterchangeManager::ImportAsset` 不指定
	 * OverridePipelines 时走默认 pipeline，与手动 Import 一致。
	 *
	 * 可配置项**全部**通过反射暴露，不在代码里写死任何默认值：
	 * 先调 `ListInterchangeOptions` 拿到完整的 `Section.Property (类型) = 当前值` 清单，
	 * 再把要改的项按 `"Section.Property=Value"` 填进 `PipelineOverrides`。
	 * 只有 `PipelineOverrides` 非空时才会落一个 pipeline 资产
	 * （`OverridePipelines` 只接受 SoftObjectPath，不能传内存实例）。
	 *
	 * Section 取值：Root / CommonMeshes / CommonSkeletal / Mesh / Animation / Material / Groom
	 * 例：`CommonSkeletal.bImportOnlyAnimations=true`、`Common.ImportOffsetUniformScale=100`
	 *
	 * 依据：`UInterchangeManager::ImportAsset`（InterchangeManager.h:648）、
	 * `FImportAssetParameters::DestinationName / bReplaceExisting`（:437/:441）。
	 *
	 * @param FolderPath      目标内容目录，如 /Game/Characters/Nero/Mesh
	 * @param AssetName       资产基名
	 * @param SourceFile      FBX 绝对路径
	 * @param bReplaceExisting 覆盖同名资产
	 * @param PipelineOverrides 形如 "Section.Property=Value" 的覆盖项，空则用默认 pipeline
	 * @return 逐资产的结果文本，失败时以 FAIL_ 开头
	 */
	UFUNCTION(meta = (AICallable))
	static FString ImportFbxViaInterchange(
		const FString& FolderPath,
		const FString& AssetName,
		const FString& SourceFile,
		bool bReplaceExisting,
		const TArray<FString>& PipelineOverrides);

	/**
	 * 列出 Interchange 默认 pipeline 上**所有可配置属性**（反射枚举，不写死清单）。
	 *
	 * 每个 section 输出 `Section.Property (类型) = 当前值`，可直接把需要的项
	 * 改写成 `"Section.Property=Value"` 交给 `ImportFbxViaInterchange`。
	 * 引擎以后新增 pipeline 属性会自动出现在这里。
	 *
	 * @param SectionFilter 只列某个 section（空 = 全部）
	 */
	UFUNCTION(meta = (AICallable))
	static FString ListInterchangeOptions(const FString& SectionFilter);

	/**
	 * 读出一个 SkeletalMesh 的 reference pose 尺度，判断骨架与网格是否同一单位。
	 *
	 * 一次输出 mesh bounds 与 pelvis 参考姿势位移；`mesh_height / pelvis_height`
	 * 约 1.8 说明同一单位，差两个数量级说明导入路径把两者拆成了两套坐标系。
	 */
	UFUNCTION(meta = (AICallable))
	static FString DiagnoseRigScale(const FString& SkeletalMeshPath);

	/**
	 * 只导入源文件里的动画：不建网格、不建骨架。
	 *
	 * 为什么需要这个函数：官方 `SkeletalMeshToolset::ImportFile` 把
	 * `bImportOnlyAnimations` 硬编码成 false（SkeletalMeshToolset.cpp:39），只靠
	 * `AdjustSettingsForContext` 的自动检测兜底 —— 那个检测的条件是
	 * "有动画轨但数据里没有 skinned mesh"（InterchangeGenericAnimationPipeline.cpp:223-237），
	 * 一旦源文件同时带网格和动画就不成立。批量导 1777 段动画时，每段还会顺带多建
	 * 一个 SkeletalMesh。
	 *
	 * 与 `ImportFbxViaInterchange` 的区别：那条路必须先把 pipeline 落成资产
	 * （`OverridePipelines` 只收 `FSoftObjectPath`），磁盘上会留 pipeline。本函数用
	 * `UInterchangePipelineStackOverride::AddPipeline`（InterchangeManager.h:403）
	 * 直接塞内存实例，不产生任何额外资产。
	 *
	 * 依据：
	 *   `bImportOnlyAnimations`（InterchangeGenericAssetsPipelineSharedSettings.h:197-199，
	 *    注释原文 "If enabled, only animations are imported from the source.
	 *    You must also set a valid skeleton."）
	 *   `IsSettingsAreValid` 同文件 :246-254 —— only-animations 且骨架无效时
	 *    pipeline 校验直接失败，所以 SkeletonPath 是硬性必填。
	 *   `bTryAutoSelectSkeleton` 必须显式关掉，否则目标目录里已有的骨架会覆盖传入的那个。
	 *
	 * 注意：资产实际落点可能被项目 pipeline 的 `bSceneNameSubFolder` /
	 * `bAssetTypeSubFolders` 加子目录，断言路径请用返回值，不要拿 FolderPath 拼。
	 *
	 * @param FolderPath       目标内容目录
	 * @param AssetName        资产基名
	 * @param SourceFile       源文件绝对路径
	 * @param SkeletonPath     目标骨架的资产路径，必填
	 * @param bReplaceExisting 覆盖同名资产
	 * @return 逐资产结果文本，失败时以 FAIL_ 开头
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"))
	static FString ImportAnimationOnly(
		const FString& FolderPath,
		const FString& AssetName,
		const FString& SourceFile,
		const FString& SkeletonPath,
		bool bReplaceExisting);
};
