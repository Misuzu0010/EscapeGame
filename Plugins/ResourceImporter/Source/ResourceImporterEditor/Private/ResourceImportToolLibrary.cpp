#include "ResourceImportToolLibrary.h"

#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_EDITOR
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "DesktopPlatformModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "IAssetTools.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#endif

namespace ResourceImportTool
{
	const TCHAR* ResourceImporterConfigSection = TEXT("ResourceImporter");

#if PLATFORM_WINDOWS
	constexpr ESearchCase::Type PathComparisonCase = ESearchCase::IgnoreCase;
#else
	constexpr ESearchCase::Type PathComparisonCase = ESearchCase::CaseSensitive;
#endif

	FString GetExpectedExtension(const EResourceImportType ResourceType)
	{
		return ResourceType == EResourceImportType::UITexture ? TEXT("png") : TEXT("fbx");
	}

	FString GetTypePrefix(const EResourceImportType ResourceType)
	{
		return ResourceType == EResourceImportType::UITexture ? TEXT("T") : TEXT("SM");
	}

	FString SanitizeAssetName(const FString& AssetName)
	{
#if WITH_EDITOR
		return ObjectTools::SanitizeObjectName(AssetName);
#else
		return AssetName;
#endif
	}

	bool IsValidGameDestinationPath(const FString& DestinationPath)
	{
		return DestinationPath.StartsWith(TEXT("/Game/"))
			&& FPackageName::IsValidLongPackageName(DestinationPath);
	}

	const TCHAR* GetRememberedDestinationPathConfigKey(const EResourceImportType ResourceType)
	{
		return ResourceType == EResourceImportType::UITexture
			? TEXT("UITextureDestinationPath")
			: TEXT("ItemStaticMeshDestinationPath");
	}

	FString GetNormalizedFullPath(const FString& Path, const bool bDirectory)
	{
		FString NormalizedPath = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(NormalizedPath);
		FPaths::CollapseRelativeDirectories(NormalizedPath);
		if (bDirectory && !NormalizedPath.EndsWith(TEXT("/")))
		{
			NormalizedPath += TEXT("/");
		}

		return NormalizedPath;
	}

	bool RequiresCustomPrefix(const EResourceImportNamingRule NamingRule)
	{
		return NamingRule == EResourceImportNamingRule::CustomPrefix
			|| NamingRule == EResourceImportNamingRule::TypeAndCustomPrefix;
	}

	bool ValidateSettings(const FResourceImportSettings& Settings, FResourceImportBatchResult& Result)
	{
		if (!IsValidGameDestinationPath(Settings.DestinationPath))
		{
			Result.AddMessage(FString::Printf(
				TEXT("Destination path must be a valid /Game/... package path: %s"),
				*Settings.DestinationPath));
			return false;
		}

		if (RequiresCustomPrefix(Settings.NamingRule)
			&& SanitizeAssetName(Settings.CustomPrefix).IsEmpty())
		{
			Result.AddMessage(TEXT("Custom prefix naming requires a non-empty custom prefix."));
			return false;
		}

		return true;
	}

	bool IsExpectedSourceFile(const FString& SourceFilename, const EResourceImportType ResourceType)
	{
		return FPaths::GetExtension(SourceFilename, false).Equals(
			GetExpectedExtension(ResourceType),
			ESearchCase::IgnoreCase);
	}

	FString BuildAssetNameInternal(const FString& SourceFilename, const FResourceImportSettings& Settings)
	{
		const FString SourceBaseName = SanitizeAssetName(FPaths::GetBaseFilename(SourceFilename));
		const FString TypePrefix = GetTypePrefix(Settings.ResourceType);
		const FString CustomPrefix = SanitizeAssetName(Settings.CustomPrefix);

		switch (Settings.NamingRule)
		{
		case EResourceImportNamingRule::KeepSourceName:
			return SourceBaseName;
		case EResourceImportNamingRule::TypePrefix:
			return FString::Printf(TEXT("%s_%s"), *TypePrefix, *SourceBaseName);
		case EResourceImportNamingRule::CustomPrefix:
			return FString::Printf(TEXT("%s_%s"), *CustomPrefix, *SourceBaseName);
		case EResourceImportNamingRule::TypeAndCustomPrefix:
			return FString::Printf(TEXT("%s_%s_%s"), *TypePrefix, *CustomPrefix, *SourceBaseName);
		default:
			return SourceBaseName;
		}
	}

#if WITH_EDITOR
	UObject* FindImportedObjectOfClass(const UAssetImportTask& ImportTask, const UClass* ExpectedClass)
	{
		for (const FString& ObjectPath : ImportTask.ImportedObjectPaths)
		{
			UObject* ImportedObject = LoadObject<UObject>(nullptr, *ObjectPath);
			if (ImportedObject && ImportedObject->IsA(ExpectedClass))
			{
				return ImportedObject;
			}
		}

		return nullptr;
	}

	void ConfigureStaticMeshImport(UAssetImportTask& ImportTask, const FResourceImportSettings& Settings)
	{
		UFbxImportUI* ImportOptions = NewObject<UFbxImportUI>();
		ImportOptions->bAutomatedImportShouldDetectType = false;
		ImportOptions->MeshTypeToImport = FBXIT_StaticMesh;
		ImportOptions->bImportAsSkeletal = false;
		ImportOptions->bImportMesh = true;
		ImportOptions->bImportAnimations = false;
		ImportOptions->bImportMaterials = false;
		ImportOptions->bImportTextures = false;

		if (ImportOptions->StaticMeshImportData)
		{
			ImportOptions->StaticMeshImportData->bAutoGenerateCollision = Settings.bGenerateMissingCollision;
			ImportOptions->StaticMeshImportData->bCombineMeshes = true;
		}

		ImportTask.Options = ImportOptions;
	}

	void PostProcessImportedStaticMesh(UStaticMesh* ImportedStaticMesh, FResourceImportFileResult& FileResult)
	{
		if (!ImportedStaticMesh)
		{
			return;
		}

		FileResult.AddMessage(TEXT("Static mesh post-import extension point completed; material processing is not enabled."));
	}
#endif
}

bool UResourceImportToolLibrary::OpenResourceFileDialog(
	const EResourceImportType ResourceType,
	TArray<FString>& OutFilenames)
{
	OutFilenames.Reset();

#if WITH_EDITOR
	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (!DesktopPlatform)
	{
		return false;
	}

	const bool bImportingUI = ResourceType == EResourceImportType::UITexture;
	const FString DialogTitle = bImportingUI ? TEXT("Select UI PNG Files") : TEXT("Select Item FBX Files");
	const FString FileTypeFilter = bImportingUI
		? TEXT("PNG Images (*.png)|*.png")
		: TEXT("FBX Models (*.fbx)|*.fbx");

	return DesktopPlatform->OpenFileDialog(
		nullptr,
		DialogTitle,
		FPaths::ProjectDir(),
		TEXT(""),
		FileTypeFilter,
		EFileDialogFlags::Multiple,
		OutFilenames);
#else
	(void)ResourceType;
	return false;
#endif
}

bool UResourceImportToolLibrary::OpenResourceDirectoryDialog(FString& OutDirectory)
{
	OutDirectory.Reset();

#if WITH_EDITOR
	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (!DesktopPlatform)
	{
		return false;
	}

	return DesktopPlatform->OpenDirectoryDialog(
		nullptr,
		TEXT("Select Resource Source Folder"),
		FPaths::ProjectDir(),
		OutDirectory);
#else
	return false;
#endif
}

bool UResourceImportToolLibrary::CollectFilesRecursively(
	const FString& SourceDirectory,
	const EResourceImportType ResourceType,
	TArray<FString>& OutFiles,
	FString& OutError)
{
	OutFiles.Reset();
	OutError.Reset();

#if WITH_EDITOR
	if (SourceDirectory.IsEmpty() || !IFileManager::Get().DirectoryExists(*SourceDirectory))
	{
		OutError = FString::Printf(TEXT("Source directory does not exist: %s"), *SourceDirectory);
		return false;
	}

	TArray<FString> CandidateFiles;
	IFileManager::Get().FindFilesRecursive(
		CandidateFiles,
		*SourceDirectory,
		TEXT("*.*"),
		true,
		false);

	for (const FString& CandidateFile : CandidateFiles)
	{
		if (ResourceImportTool::IsExpectedSourceFile(CandidateFile, ResourceType))
		{
			OutFiles.Add(CandidateFile);
		}
	}

	OutFiles.Sort();
	if (OutFiles.IsEmpty())
	{
		OutError = FString::Printf(
			TEXT("No .%s files were found in source directory: %s"),
			*ResourceImportTool::GetExpectedExtension(ResourceType),
			*SourceDirectory);
		return false;
	}

	return true;
#else
	OutError = TEXT("Recursive resource collection can only run in the Unreal Editor.");
	return false;
#endif
}

bool UResourceImportToolLibrary::BuildDestinationPathForSource(
	const FString& SourceFilename,
	const FResourceImportSettings& Settings,
	FString& OutDestinationPath,
	FString& OutError)
{
	OutDestinationPath.Reset();
	OutError.Reset();

	if (!ResourceImportTool::IsValidGameDestinationPath(Settings.DestinationPath))
	{
		OutError = FString::Printf(
			TEXT("Destination path must be a valid /Game/... package path: %s"),
			*Settings.DestinationPath);
		return false;
	}

	if (Settings.SourceRootDirectory.IsEmpty())
	{
		OutDestinationPath = Settings.DestinationPath;
		return true;
	}

	const FString NormalizedSourceRoot = ResourceImportTool::GetNormalizedFullPath(
		Settings.SourceRootDirectory,
		true);
	const FString NormalizedSourceFile = ResourceImportTool::GetNormalizedFullPath(SourceFilename, false);
	if (NormalizedSourceRoot.IsEmpty() || NormalizedSourceFile.IsEmpty())
	{
		OutError = TEXT("Source root directory and source filename must be non-empty.");
		return false;
	}

	const bool bSourceIsUnderRoot = NormalizedSourceFile.StartsWith(
		NormalizedSourceRoot,
		ResourceImportTool::PathComparisonCase);
	if (!bSourceIsUnderRoot)
	{
		OutError = FString::Printf(
			TEXT("Source file is outside the selected source root. File: %s Root: %s"),
			*SourceFilename,
			*Settings.SourceRootDirectory);
		return false;
	}

	const FString RelativeSourceFilename = NormalizedSourceFile.Mid(NormalizedSourceRoot.Len());
	const FString RelativeParentDirectory = FPaths::GetPath(RelativeSourceFilename);
	FString EffectiveDestinationPath = Settings.DestinationPath;
	if (!RelativeParentDirectory.IsEmpty())
	{
		TArray<FString> RelativeDirectorySegments;
		RelativeParentDirectory.ParseIntoArray(RelativeDirectorySegments, TEXT("/"), true);
		for (const FString& DirectorySegment : RelativeDirectorySegments)
		{
			const FString SanitizedSegment = ResourceImportTool::SanitizeAssetName(DirectorySegment);
			if (SanitizedSegment.IsEmpty())
			{
				OutError = FString::Printf(
					TEXT("Source directory segment cannot be converted to a valid asset folder: %s"),
					*DirectorySegment);
				return false;
			}

			EffectiveDestinationPath /= SanitizedSegment;
		}
	}

	if (!ResourceImportTool::IsValidGameDestinationPath(EffectiveDestinationPath))
	{
		OutError = FString::Printf(
			TEXT("Derived destination path is not a valid /Game/... package path: %s"),
			*EffectiveDestinationPath);
		return false;
	}

	OutDestinationPath = MoveTemp(EffectiveDestinationPath);
	return true;
}

FString UResourceImportToolLibrary::LoadRememberedDestinationPath(const EResourceImportType ResourceType)
{
#if WITH_EDITOR
	FString DestinationPath;
	if (GConfig
		&& GConfig->GetString(
			ResourceImportTool::ResourceImporterConfigSection,
			ResourceImportTool::GetRememberedDestinationPathConfigKey(ResourceType),
			DestinationPath,
			GEditorPerProjectIni)
		&& ResourceImportTool::IsValidGameDestinationPath(DestinationPath))
	{
		return DestinationPath;
	}
#else
	(void)ResourceType;
#endif

	return FString();
}

void UResourceImportToolLibrary::SaveRememberedDestinationPath(
	const EResourceImportType ResourceType,
	const FString& DestinationPath)
{
#if WITH_EDITOR
	if (!GConfig || !ResourceImportTool::IsValidGameDestinationPath(DestinationPath))
	{
		return;
	}

	GConfig->SetString(
		ResourceImportTool::ResourceImporterConfigSection,
		ResourceImportTool::GetRememberedDestinationPathConfigKey(ResourceType),
		*DestinationPath,
		GEditorPerProjectIni);
	GConfig->Flush(false, GEditorPerProjectIni);
#else
	(void)ResourceType;
	(void)DestinationPath;
#endif
}

FString UResourceImportToolLibrary::BuildAssetName(
	const FString& SourceFilename,
	const FResourceImportSettings& Settings)
{
	return ResourceImportTool::BuildAssetNameInternal(SourceFilename, Settings);
}

FResourceImportBatchResult UResourceImportToolLibrary::ImportResources(
	const TArray<FString>& SourceFiles,
	const FResourceImportSettings& Settings)
{
	FResourceImportBatchResult Result;
	Result.SelectedFileCount = SourceFiles.Num();

	if (!ResourceImportTool::ValidateSettings(Settings, Result))
	{
		return Result;
	}

	if (SourceFiles.IsEmpty())
	{
		Result.AddMessage(TEXT("Select at least one source file before importing."));
		return Result;
	}

#if WITH_EDITOR
	FAssetToolsModule& AssetToolsModule =
		FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));

	for (const FString& SourceFile : SourceFiles)
	{
		FResourceImportFileResult& FileResult = Result.FileResults.Emplace_GetRef();
		FileResult.SourceFilename = SourceFile;

		if (!FPaths::FileExists(SourceFile))
		{
			FileResult.AddMessage(TEXT("Source file does not exist."));
			++Result.FailedFileCount;
			continue;
		}

		if (!ResourceImportTool::IsExpectedSourceFile(SourceFile, Settings.ResourceType))
		{
			FileResult.AddMessage(FString::Printf(
				TEXT("Source file type does not match the selected import type; expected .%s."),
				*ResourceImportTool::GetExpectedExtension(Settings.ResourceType)));
			++Result.FailedFileCount;
			continue;
		}

		FString EffectiveDestinationPath;
		FString DestinationPathError;
		if (!BuildDestinationPathForSource(
			SourceFile,
			Settings,
			EffectiveDestinationPath,
			DestinationPathError))
		{
			FileResult.AddMessage(DestinationPathError);
			++Result.FailedFileCount;
			continue;
		}

		const FString RequestedAssetName = BuildAssetName(SourceFile, Settings);
		if (RequestedAssetName.IsEmpty())
		{
			FileResult.AddMessage(TEXT("Source filename did not produce a valid asset name."));
			++Result.FailedFileCount;
			continue;
		}

		FString UniquePackageName;
		FString UniqueAssetName;
		AssetToolsModule.Get().CreateUniqueAssetName(
			FString::Printf(TEXT("%s/%s"), *EffectiveDestinationPath, *RequestedAssetName),
			TEXT(""),
			UniquePackageName,
			UniqueAssetName);

		UAssetImportTask* ImportTask = NewObject<UAssetImportTask>();
		ImportTask->Filename = SourceFile;
		ImportTask->DestinationPath = EffectiveDestinationPath;
		ImportTask->DestinationName = UniqueAssetName;
		ImportTask->bAutomated = true;
		ImportTask->bReplaceExisting = false;
		ImportTask->bSave = true;
		ImportTask->bAsync = false;

		const UClass* ExpectedClass = nullptr;
		if (Settings.ResourceType == EResourceImportType::UITexture)
		{
			ExpectedClass = UTexture2D::StaticClass();
		}
		else
		{
			ExpectedClass = UStaticMesh::StaticClass();
			ResourceImportTool::ConfigureStaticMeshImport(*ImportTask, Settings);
		}

		TArray<UAssetImportTask*> ImportTasks;
		ImportTasks.Add(ImportTask);
		AssetToolsModule.Get().ImportAssetTasks(ImportTasks);

		UObject* ImportedObject = ResourceImportTool::FindImportedObjectOfClass(*ImportTask, ExpectedClass);
		if (!ImportedObject)
		{
			FileResult.AddMessage(TEXT("Import did not produce the expected asset type."));
			++Result.FailedFileCount;
			continue;
		}

		FileResult.AssetName = UniqueAssetName;
		FileResult.ImportedObjectPath = ImportedObject->GetPathName();
		FileResult.bSucceeded = true;
		FileResult.AddMessage(TEXT("Imported successfully."));

		if (UStaticMesh* ImportedStaticMesh = Cast<UStaticMesh>(ImportedObject))
		{
			ResourceImportTool::PostProcessImportedStaticMesh(ImportedStaticMesh, FileResult);
		}

		++Result.ImportedFileCount;
	}

	Result.bSucceeded = Result.ImportedFileCount > 0 && Result.FailedFileCount == 0;
	Result.AddMessage(FString::Printf(
		TEXT("Batch import completed. Imported: %d, Failed: %d."),
		Result.ImportedFileCount,
		Result.FailedFileCount));
#else
	Result.AddMessage(TEXT("Resource import can only run in the Unreal Editor."));
#endif

	return Result;
}
