// Copyright PGX Framework. All Rights Reserved.

using UnrealBuildTool;

public class PGXSpawnEditor : ModuleRules
{
	public PGXSpawnEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"PGXSpawnRuntime",
			"PGXCoreRuntime",
			"PGXCoreEditor"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});
	}
}
