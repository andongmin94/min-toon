using UnrealBuildTool;

public class MinToonEditor : ModuleRules
{
    public MinToonEditor(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "AssetTools", "AssetRegistry", "ImageCore", "UnrealEd", "MaterialEditor", "ToolMenus", "Slate", "SlateCore"
        });
    }
}
