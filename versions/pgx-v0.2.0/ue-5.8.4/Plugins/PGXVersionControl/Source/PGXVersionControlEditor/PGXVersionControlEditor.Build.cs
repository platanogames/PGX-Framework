// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

using UnrealBuildTool;

public class PGXVersionControlEditor : ModuleRules
{
    public PGXVersionControlEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "Slate",
            "SlateCore",
            "DeveloperSettings",
            "EditorSubsystem",
            "PGXCoreRuntime"
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "UnrealEd",
            "InputCore",
            "PGXCoreEditor",

            // EN: Source control API — used only by subsystem and inspector .cpp
            // ES: API de source control — usada solo por .cpp del subsystem e inspector
            "SourceControl",

            // EN: JSON serialization for changelist persistence and settings schema
            // ES: Serializacion JSON para persistencia de changelists y schema de settings
            "Json",

            // EN: Dynamic plugin discovery via IPluginManager for commit auto-tagging
            // ES: Descubrimiento dinamico de plugins via IPluginManager para auto-tagging
            "Projects",

            // EN: ISettingsModule for "Open Settings" in inspector
            // ES: ISettingsModule para "Open Settings" en inspector
            "Settings",

            // EN: FPlatformApplicationMisc::ClipboardCopy implementation
            // ES: Implementacion de FPlatformApplicationMisc::ClipboardCopy
            "ApplicationCore"
        });
    }
}
