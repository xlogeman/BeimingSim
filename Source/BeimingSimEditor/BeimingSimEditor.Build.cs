// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BeimingSimEditor : ModuleRules
{
	public BeimingSimEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });

		// 编辑器工具依赖（混合空间生成器等 editor-only 代码曾用，保留备用）
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetTools", "EditorScriptingUtilities" });
	}
}
