using UnrealBuildTool;

public class EscapeGameEditor : ModuleRules
{
	public EscapeGameEditor(ReadOnlyTargetRules Target) : base(Target)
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
			"EscapeGame",
			"PythonScriptPlugin",
			"UnrealEd",
			"UMGEditor"
		});
	}
}
