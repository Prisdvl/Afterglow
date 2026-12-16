using UnrealBuildTool;
using System.Collections.Generic;

public class AfterglowTarget : TargetRules
{
    public AfterglowTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Afterglow");
    }
}
