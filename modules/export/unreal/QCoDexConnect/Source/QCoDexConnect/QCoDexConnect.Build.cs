using UnrealBuildTool;

public class QCoDexConnect : ModuleRules
{
    public QCoDexConnect(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "AssetRegistry", "Json", "ImageCore",
            "MaterialEditor", "AnimationCore", "MeshDescription", "StaticMeshDescription",
            "SkeletalMeshDescription", "ToolMenus", "Slate", "SlateCore", "DesktopPlatform",
            "ContentBrowser", "ContentBrowserData"
        });
        PublicSystemLibraries.Add("bcrypt.lib");
    }
}
