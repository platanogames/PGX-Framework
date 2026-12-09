// Copyright PGX Framework. All Rights Reserved.

using UnrealBuildTool;

public class PGXInventoryEditor : ModuleRules
{
	public PGXInventoryEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Engine",
			"Slate",
			"SlateCore",
			"PGXCoreRuntime",
			"PGXCoreEditor",
			"PGXInventoryRuntime",
			"AssetRegistry",
			"WorkspaceMenuStructure",
			"Json"
		});
	}
}
