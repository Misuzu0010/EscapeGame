// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class EscapeGame : ModuleRules
{
	public EscapeGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"EngineCameras",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"UMG",
			"SlateCore",
			"Slate",
			"Niagara",
			"NiagaraCore",
			"NiagaraShader",
			"VectorVM",
			"GameplayTags",
			"GameplayAbilities",
			"GameplayTasks",
			"Json",
			"JsonUtilities"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"RenderCore",
			"RHI",
			"Projects",
			"AnimGraphRuntime"
		});

		if (Target.bBuildEditor == true)
		{
			PrivateDependencyModuleNames.AddRange(new string[] {
				"Blutility",
				"EditorScriptingUtilities",
				"NiagaraEditor",
				"UnrealEd",
				"AssetTools",
				"AssetRegistry",
				"ContentBrowser",
				"DesktopPlatform",
				"UMGEditor"
			});
		}

		PublicIncludePaths.AddRange(new string[] {
			"EscapeGame",
			"EscapeGame/AI",
			"EscapeGame/Character",
			"EscapeGame/Character/Animation",
			"EscapeGame/Character/Components",
			"EscapeGame/Combat",
			"EscapeGame/Core",
			"EscapeGame/Dialogue",
			"EscapeGame/EditorTools",
			"EscapeGame/Interaction",
			"EscapeGame/Interfaces",
			"EscapeGame/Inventory",
			"EscapeGame/Inventory/Items",
			"EscapeGame/Inventory/UI",
			"EscapeGame/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
