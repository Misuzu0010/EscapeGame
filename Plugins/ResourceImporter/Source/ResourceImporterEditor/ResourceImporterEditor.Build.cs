using UnrealBuildTool;

public class ResourceImporterEditor : ModuleRules
{
	public ResourceImporterEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"SlateCore",
			"Blutility"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"AssetTools",
			"DesktopPlatform",
			"UnrealEd",
			"UMGEditor"
		});
	}
}
