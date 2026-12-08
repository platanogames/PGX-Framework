// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

using UnrealBuildTool;

public class PGXTutorialsEditor : ModuleRules
{
	public PGXTutorialsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"CoreUObject",
			"Slate",
			"SlateCore",
			"Engine",
			"UnrealEd",
			"InputCore",
			"WorkspaceMenuStructure",
			"PGXCoreEditor",
			"PGXCoreRuntime",
			"AssetTools",
			"ContentBrowser",
			"EditorScriptingUtilities"
		});
	}
}
