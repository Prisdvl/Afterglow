using UnrealBuildTool;

public class Afterglow : ModuleRules
{
    public Afterglow(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core", "CoreUObject", "Engine", "InputCore", "ApplicationCore",
            "Slate", "SlateCore", "UMG", "Niagara"
        });
    }
}
