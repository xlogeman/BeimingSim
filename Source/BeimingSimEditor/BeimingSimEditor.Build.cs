// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BeimingSimEditor : ModuleRules
{
	public BeimingSimEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });

		// SciFi Beast 混合空间资产生成（AddSample/ResampleData 是 editor-only API）
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetTools", "EditorScriptingUtilities" });
	}
}
