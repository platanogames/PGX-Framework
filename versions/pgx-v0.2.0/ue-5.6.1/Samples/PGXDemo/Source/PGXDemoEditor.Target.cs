// SPDX-License-Identifier: Apache-2.0
using UnrealBuildTool;
public class PGXDemoEditorTarget : TargetRules
{
    public PGXDemoEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.AddRange(new[] { "PGXDemo", "PGXDemoEditor" });
    }
}
