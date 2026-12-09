// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

using UnrealBuildTool;

public class PGXScaffoldEditor : ModuleRules
{
	public PGXScaffoldEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"Json"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			// EN: Editor and runtime internals — only used by .cpp files
			// ES: Internos de editor y runtime — solo usados por archivos .cpp
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"InputCore",
			"UnrealEd",
			"PGXCoreRuntime",
			"PGXCoreEditor",
			"AssetTools",
			"AssetRegistry",
			"WorkspaceMenuStructure",
			"Projects",
			"SourceControl"
		});
	}
}
