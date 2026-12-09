// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

using UnrealBuildTool;

public class PGXAbilityEditor : ModuleRules
{
	public PGXAbilityEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"PGXAbilityRuntime",
			"PGXCoreRuntime",
			"PGXCoreEditor",
			"Slate",
			"WorkspaceMenuStructure",
			"GameplayTags"
		});
	}
}
