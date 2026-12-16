using UnrealBuildTool;
using System.Collections.Generic;

public class AfterglowEditorTarget : TargetRules
{
    public AfterglowEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Afterglow");
    }
}
