// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

/**
 * cba_gameEditor —— 编辑器专属模块。
 *
 * 只放不进游戏包的工具：Animation Modifier、MCP Toolset、资产管线脚本。
 * Runtime 模块（cba_game）不得依赖本模块，反向依赖是允许的且必须显式声明。
 */
public class cba_gameEditor : ModuleRules
{
	public cba_gameEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			// 工具需要访问项目运行时类型（UAnimInstance 基类、Pawn 等）
			"cba_game",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			// Animation Modifier 基础设施；AnimationModifier.h 内部 include AnimationBlueprintLibrary.h
			"AnimationModifiers",
			"AnimationBlueprintLibrary",
			// MCP / AI Toolset 注册（UToolsetDefinition）
			"ToolsetRegistry",
			"AssetRegistry",
			"UnrealEd",
			// 创建/填充 PoseSearch 资产（UPoseSearchSchema / UPoseSearchDatabase）
			"PoseSearch",
			// IK Retargeter 批量重定向（UIKRetargetBatchOperation 在 IKRigEditor）
			"IKRig",
			"IKRigEditor",
			// IKRigController.h 间接引入 SWidget / FSlateAttributeDescriptor
			"Slate",
			"SlateCore",
			// ImportFbxViaInterchange：走 Interchange 默认 pipeline 导 FBX，
			// 绕开 FbxFactory 把骨架/网格拆成两套坐标系的问题。
			// InterchangePipelines 提供 UInterchangeGenericAssetsPipeline 及各子 pipeline，
			// 参数通过反射枚举暴露，不在代码里写死。
			"InterchangeCore",
			"InterchangeEngine",
			"InterchangePipelines",
		});
	}
}
