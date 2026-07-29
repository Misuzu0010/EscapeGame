#if WITH_DEV_AUTOMATION_TESTS

#include "ResourceImportToolLibrary.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace ResourceImportToolLibraryTest
{
	const TCHAR* ConfigSection = TEXT("ResourceImporter");
	const TCHAR* UITextureDestinationPathKey = TEXT("UITextureDestinationPath");
	const TCHAR* ItemStaticMeshDestinationPathKey = TEXT("ItemStaticMeshDestinationPath");

	FString CreateFixtureDirectory()
	{
		const FString Directory = FPaths::Combine(
			FPaths::ProjectIntermediateDir(),
			TEXT("ResourceImportToolLibraryTests"),
			FGuid::NewGuid().ToString());
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	bool WriteFixtureFile(const FString& Filename)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		return FFileHelper::SaveStringToFile(TEXT("Fixture"), *Filename);
	}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportBuildAssetNameTest,
	"ResourceImporter.Editor.ResourceImport.BuildAssetName",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportBuildAssetNameTest::RunTest(const FString& Parameters)
{
	FResourceImportSettings Settings;
	Settings.ResourceType = EResourceImportType::UITexture;
	Settings.NamingRule = EResourceImportNamingRule::KeepSourceName;

	TestEqual(
		TEXT("Keep source name leaves the source base name unchanged"),
		UResourceImportToolLibrary::BuildAssetName(TEXT("D:/Source/Quest_Background.png"), Settings),
		FString(TEXT("Quest_Background")));

	Settings.NamingRule = EResourceImportNamingRule::TypePrefix;
	TestEqual(
		TEXT("UI texture type prefix uses T"),
		UResourceImportToolLibrary::BuildAssetName(TEXT("D:/Source/Quest_Background.png"), Settings),
		FString(TEXT("T_Quest_Background")));

	Settings.ResourceType = EResourceImportType::ItemStaticMesh;
	TestEqual(
		TEXT("Static mesh type prefix uses SM"),
		UResourceImportToolLibrary::BuildAssetName(TEXT("D:/Source/Rusty_Key.fbx"), Settings),
		FString(TEXT("SM_Rusty_Key")));

	Settings.NamingRule = EResourceImportNamingRule::CustomPrefix;
	Settings.CustomPrefix = TEXT("Item");
	TestEqual(
		TEXT("Custom prefix is placed before the source base name"),
		UResourceImportToolLibrary::BuildAssetName(TEXT("D:/Source/Rusty_Key.fbx"), Settings),
		FString(TEXT("Item_Rusty_Key")));

	Settings.NamingRule = EResourceImportNamingRule::TypeAndCustomPrefix;
	TestEqual(
		TEXT("Type and custom prefixes are combined"),
		UResourceImportToolLibrary::BuildAssetName(TEXT("D:/Source/Rusty_Key.fbx"), Settings),
		FString(TEXT("SM_Item_Rusty_Key")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportInvalidDestinationTest,
	"ResourceImporter.Editor.ResourceImport.RejectsInvalidDestination",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportInvalidDestinationTest::RunTest(const FString& Parameters)
{
	FResourceImportSettings Settings;
	Settings.DestinationPath = TEXT("Content/UI/Quest");
	TArray<FString> SourceFiles;
	SourceFiles.Add(TEXT("D:/Source/Quest_Background.png"));

	const FResourceImportBatchResult Result = UResourceImportToolLibrary::ImportResources(
		SourceFiles,
		Settings);

	TestFalse(TEXT("Destination paths outside /Game are rejected"), Result.bSucceeded);
	TestTrue(TEXT("Invalid destination returns a diagnostic message"), Result.Messages.Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportEmptyCustomPrefixTest,
	"ResourceImporter.Editor.ResourceImport.RejectsEmptyCustomPrefix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportEmptyCustomPrefixTest::RunTest(const FString& Parameters)
{
	FResourceImportSettings Settings;
	Settings.DestinationPath = TEXT("/Game/UI");
	Settings.NamingRule = EResourceImportNamingRule::CustomPrefix;
	Settings.CustomPrefix.Empty();
	TArray<FString> SourceFiles;
	SourceFiles.Add(TEXT("D:/Source/Quest_Background.png"));

	const FResourceImportBatchResult Result = UResourceImportToolLibrary::ImportResources(
		SourceFiles,
		Settings);

	TestFalse(TEXT("Custom prefix naming requires a prefix"), Result.bSucceeded);
	TestTrue(TEXT("Empty custom prefix returns a diagnostic message"), Result.Messages.Num() > 0);
	TestTrue(
		TEXT("Empty custom prefix returns the custom prefix diagnostic"),
		Result.Messages.ContainsByPredicate([](const FString& Message)
		{
			return Message.Contains(TEXT("Custom prefix"));
		}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportRecursiveFileCollectionTest,
	"ResourceImporter.Editor.ResourceImport.CollectFilesRecursively",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportRecursiveFileCollectionTest::RunTest(const FString& Parameters)
{
	const FString FixtureDirectory = ResourceImportToolLibraryTest::CreateFixtureDirectory();
	ON_SCOPE_EXIT
	{
		TestTrue(
			TEXT("Deletes the recursive file collection fixture"),
			IFileManager::Get().DeleteDirectory(*FixtureDirectory, false, true));
	};
	TestTrue(
		TEXT("Creates the recursive file collection fixture directory"),
		IFileManager::Get().DirectoryExists(*FixtureDirectory));

	const FString TopLevelPNG = FPaths::Combine(FixtureDirectory, TEXT("TopLevel.png"));
	const FString NestedPNG = FPaths::Combine(FixtureDirectory, TEXT("Nested"), TEXT("Deep.PNG"));
	const FString NestedFBX = FPaths::Combine(FixtureDirectory, TEXT("Nested"), TEXT("Ignored.fBX"));
	const FString NoMatchDirectory = FPaths::Combine(FixtureDirectory, TEXT("NoMatchingPNG"));
	const FString NoMatchFBX = FPaths::Combine(NoMatchDirectory, TEXT("OnlyMesh.fbx"));

	const bool bFixtureCreated =
		ResourceImportToolLibraryTest::WriteFixtureFile(TopLevelPNG)
		&& ResourceImportToolLibraryTest::WriteFixtureFile(NestedPNG)
		&& ResourceImportToolLibraryTest::WriteFixtureFile(NestedFBX)
		&& ResourceImportToolLibraryTest::WriteFixtureFile(NoMatchFBX);
	TestTrue(TEXT("Creates the recursive file collection fixture"), bFixtureCreated);

	TArray<FString> PNGFiles;
	FString Error;
	const bool bCollectedPNGFiles = UResourceImportToolLibrary::CollectFilesRecursively(
		FixtureDirectory,
		EResourceImportType::UITexture,
		PNGFiles,
		Error);
	TestTrue(TEXT("Recursively collects PNG files"), bCollectedPNGFiles);
	TestEqual(TEXT("Collects both lowercase and uppercase PNG extensions"), PNGFiles.Num(), 2);
	TestTrue(
		TEXT("Returns recursive files in a stable sorted order"),
		PNGFiles.Num() < 2 || PNGFiles[0].Compare(PNGFiles[1], ESearchCase::IgnoreCase) <= 0);
	TestTrue(TEXT("Includes the top-level PNG"), PNGFiles.Contains(TopLevelPNG));
	TestTrue(TEXT("Includes the nested uppercase PNG"), PNGFiles.Contains(NestedPNG));
	TestFalse(TEXT("Excludes FBX files from a PNG collection"), PNGFiles.Contains(NestedFBX));

	TArray<FString> MissingDirectoryFiles;
	Error.Empty();
	TestFalse(
		TEXT("Rejects a missing source directory"),
		UResourceImportToolLibrary::CollectFilesRecursively(
			FPaths::Combine(FixtureDirectory, TEXT("Missing")),
			EResourceImportType::UITexture,
			MissingDirectoryFiles,
			Error));
	TestFalse(TEXT("Missing source directory returns an error"), Error.IsEmpty());

	TArray<FString> NoMatchFiles;
	Error.Empty();
	TestFalse(
		TEXT("Rejects a directory with no matching files"),
		UResourceImportToolLibrary::CollectFilesRecursively(
			NoMatchDirectory,
			EResourceImportType::UITexture,
			NoMatchFiles,
			Error));
	TestFalse(TEXT("No matching files returns an error"), Error.IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportDestinationPathTest,
	"ResourceImporter.Editor.ResourceImport.BuildDestinationPathForSource",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportDestinationPathTest::RunTest(const FString& Parameters)
{
	FResourceImportSettings Settings;
	Settings.DestinationPath = TEXT("/Game/UI");

	FString DestinationPath;
	FString Error;
	TestTrue(
		TEXT("Manual file selection retains the configured destination path"),
		UResourceImportToolLibrary::BuildDestinationPathForSource(
			TEXT("D:/Source/Quest.png"),
			Settings,
			DestinationPath,
			Error));
	TestEqual(TEXT("Manual mode does not append source folders"), DestinationPath, FString(TEXT("/Game/UI")));

	Settings.SourceRootDirectory = TEXT("D:/Source");
	Error.Empty();
	TestTrue(
		TEXT("Folder selection maps relative source folders to the destination"),
		UResourceImportToolLibrary::BuildDestinationPathForSource(
			TEXT("D:/Source/HUD/Icons/Quest.png"),
			Settings,
			DestinationPath,
			Error));
	TestEqual(TEXT("Folder mode preserves nested relative directories"), DestinationPath, FString(TEXT("/Game/UI/HUD/Icons")));

	FString SanitizedDestinationPath;
	Error.Empty();
	const bool bMappedSanitizedDirectory = UResourceImportToolLibrary::BuildDestinationPathForSource(
		TEXT("D:/Source/Panel:Variant/Quest.png"),
		Settings,
		SanitizedDestinationPath,
		Error);
	TestTrue(
		TEXT("Folder mode maps a source directory segment that requires sanitization"),
		bMappedSanitizedDirectory);
	TestTrue(
		TEXT("Sanitized source directories produce a valid long package path"),
		FPackageName::IsValidLongPackageName(SanitizedDestinationPath));
	TestTrue(
		TEXT("Sanitized source directories retain a destination subfolder"),
		SanitizedDestinationPath != Settings.DestinationPath);

	Error.Empty();
	TestFalse(
		TEXT("Folder mode rejects files outside the selected source root"),
		UResourceImportToolLibrary::BuildDestinationPathForSource(
			TEXT("D:/OtherSource/Quest.png"),
			Settings,
			DestinationPath,
			Error));
	TestFalse(TEXT("Outside-source-root failure returns an error"), Error.IsEmpty());

	Error.Empty();
	TestFalse(
		TEXT("Folder mode rejects a source filename that escapes the root with dot-dot"),
		UResourceImportToolLibrary::BuildDestinationPathForSource(
			Settings.SourceRootDirectory + TEXT("/../Outside/Bad.png"),
			Settings,
			DestinationPath,
			Error));
	TestFalse(TEXT("Dot-dot escape failure returns an error"), Error.IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImportRememberedDestinationPathTest,
	"ResourceImporter.Editor.ResourceImport.RememberedDestinationPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImportRememberedDestinationPathTest::RunTest(const FString& Parameters)
{
	FString PreviousUIPath;
	FString PreviousStaticMeshPath;
	const bool bHadUIKey = GConfig->GetString(
		ResourceImportToolLibraryTest::ConfigSection,
		ResourceImportToolLibraryTest::UITextureDestinationPathKey,
		PreviousUIPath,
		GEditorPerProjectIni);
	const bool bHadMeshKey = GConfig->GetString(
		ResourceImportToolLibraryTest::ConfigSection,
		ResourceImportToolLibraryTest::ItemStaticMeshDestinationPathKey,
		PreviousStaticMeshPath,
		GEditorPerProjectIni);
	ON_SCOPE_EXIT
	{
		if (bHadUIKey)
		{
			GConfig->SetString(
				ResourceImportToolLibraryTest::ConfigSection,
				ResourceImportToolLibraryTest::UITextureDestinationPathKey,
				*PreviousUIPath,
				GEditorPerProjectIni);
		}
		else
		{
			GConfig->RemoveKey(
				ResourceImportToolLibraryTest::ConfigSection,
				ResourceImportToolLibraryTest::UITextureDestinationPathKey,
				GEditorPerProjectIni);
		}

		if (bHadMeshKey)
		{
			GConfig->SetString(
				ResourceImportToolLibraryTest::ConfigSection,
				ResourceImportToolLibraryTest::ItemStaticMeshDestinationPathKey,
				*PreviousStaticMeshPath,
				GEditorPerProjectIni);
		}
		else
		{
			GConfig->RemoveKey(
				ResourceImportToolLibraryTest::ConfigSection,
				ResourceImportToolLibraryTest::ItemStaticMeshDestinationPathKey,
				GEditorPerProjectIni);
		}

		GConfig->Flush(false, GEditorPerProjectIni);
	};

	GConfig->SetString(
		ResourceImportToolLibraryTest::ConfigSection,
		ResourceImportToolLibraryTest::UITextureDestinationPathKey,
		TEXT("D:/External/Source"),
		GEditorPerProjectIni);
	GConfig->Flush(false, GEditorPerProjectIni);
	TestTrue(
		TEXT("An invalid remembered destination is ignored"),
		UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::UITexture).IsEmpty());

	UResourceImportToolLibrary::SaveRememberedDestinationPath(
		EResourceImportType::UITexture,
		TEXT("D:/External/Replacement"));
	TestTrue(
		TEXT("Saving an invalid destination does not replace the existing config value"),
		UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::UITexture).IsEmpty());

	UResourceImportToolLibrary::SaveRememberedDestinationPath(
		EResourceImportType::UITexture,
		TEXT("/Game/UI/Remembered"));
	UResourceImportToolLibrary::SaveRememberedDestinationPath(
		EResourceImportType::ItemStaticMesh,
		TEXT("/Game/Items/Remembered"));

	TestEqual(
		TEXT("UI texture destination is stored under its own config key"),
		UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::UITexture),
		FString(TEXT("/Game/UI/Remembered")));
	TestEqual(
		TEXT("Static mesh destination is stored under its own config key"),
		UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::ItemStaticMesh),
		FString(TEXT("/Game/Items/Remembered")));

	UResourceImportToolLibrary::SaveRememberedDestinationPath(
		EResourceImportType::UITexture,
		TEXT("/Game/UI/Replaced"));
	TestEqual(
		TEXT("Saving the UI texture destination does not change the static mesh destination"),
		UResourceImportToolLibrary::LoadRememberedDestinationPath(EResourceImportType::ItemStaticMesh),
		FString(TEXT("/Game/Items/Remembered")));

	return true;
}

#endif
