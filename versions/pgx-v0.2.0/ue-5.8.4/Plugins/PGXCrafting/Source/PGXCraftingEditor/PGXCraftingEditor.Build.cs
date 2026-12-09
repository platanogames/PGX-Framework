// Copyright PGX Framework. All Rights Reserved.

using UnrealBuildTool;

public class PGXCraftingEditor : ModuleRules
{
	public PGXCraftingEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"PGXCraftingRuntime",
			"PGXCoreRuntime",
			"PGXCoreEditor"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});
	}
}
