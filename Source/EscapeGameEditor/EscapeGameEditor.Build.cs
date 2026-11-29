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
			"GameplayAbilities",
			"InputCore", // 数值编辑控件的键盘处理需要链接 EKeys。
			"PythonScriptPlugin",
			"PropertyEditor",
			"Settings",
			"Slate",
			"UnrealEd",
			"UMGEditor"
		});
	}
}
