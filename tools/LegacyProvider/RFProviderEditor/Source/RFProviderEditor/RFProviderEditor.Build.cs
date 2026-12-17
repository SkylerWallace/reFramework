using UnrealBuildTool;

public class RFProviderEditor : ModuleRules
{
    public RFProviderEditor(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.NoPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "AssetRegistry",
            "Kismet", "KismetCompiler", "BlueprintGraph", "Slate", "SlateCore",
            "UMG", "EditorStyle", "InputCore"
        });
    }
}
