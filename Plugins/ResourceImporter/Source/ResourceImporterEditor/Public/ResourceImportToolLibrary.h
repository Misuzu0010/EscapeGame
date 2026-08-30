#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ResourceImportToolLibrary.generated.h"

UENUM(BlueprintType)
enum class EResourceImportType : uint8
{
	UITexture UMETA(DisplayName="UI PNG"),
	ItemStaticMesh UMETA(DisplayName="Item FBX")
};

UENUM(BlueprintType)
enum class EResourceImportNamingRule : uint8
{
	KeepSourceName UMETA(DisplayName="Keep Source Name"),
	TypePrefix UMETA(DisplayName="Type Prefix"),
	CustomPrefix UMETA(DisplayName="Custom Prefix"),
	TypeAndCustomPrefix UMETA(DisplayName="Type And Custom Prefix")
};

USTRUCT(BlueprintType)
struct RESOURCEIMPORTEREDITOR_API FResourceImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	EResourceImportType ResourceType = EResourceImportType::UITexture;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	FString DestinationPath;

	// Empty keeps the existing manual-file behavior. A non-empty root preserves source subfolders.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	FString SourceRootDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	EResourceImportNamingRule NamingRule = EResourceImportNamingRule::TypePrefix;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	FString CustomPrefix;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import")
	bool bGenerateMissingCollision = true;
};

USTRUCT(BlueprintType)
struct RESOURCEIMPORTEREDITOR_API FResourceImportFileResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	FString SourceFilename;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	FString AssetName;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	FString ImportedObjectPath;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	bool bSucceeded = false;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	TArray<FString> Messages;

	void AddMessage(const FString& Message)
	{
		Messages.Add(Message);
	}
};

USTRUCT(BlueprintType)
struct RESOURCEIMPORTEREDITOR_API FResourceImportBatchResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	bool bSucceeded = false;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	int32 SelectedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	int32 ImportedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	int32 FailedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	TArray<FResourceImportFileResult> FileResults;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import")
	TArray<FString> Messages;

	void AddMessage(const FString& Message)
	{
		Messages.Add(Message);
	}
};

UCLASS()
class RESOURCEIMPORTEREDITOR_API UResourceImportToolLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Editor|Resource Import", meta=(DevelopmentOnly))
	static bool OpenResourceFileDialog(
		EResourceImportType ResourceType,
		TArray<FString>& OutFilenames);

	UFUNCTION(BlueprintCallable, Category="Editor|Resource Import", meta=(DevelopmentOnly))
	static bool OpenResourceDirectoryDialog(FString& OutDirectory);

	static bool CollectFilesRecursively(
		const FString& SourceDirectory,
		EResourceImportType ResourceType,
		TArray<FString>& OutFiles,
		FString& OutError);

	static bool BuildDestinationPathForSource(
		const FString& SourceFilename,
		const FResourceImportSettings& Settings,
		FString& OutDestinationPath,
		FString& OutError);

	static FString LoadRememberedDestinationPath(EResourceImportType ResourceType);

	static void SaveRememberedDestinationPath(
		EResourceImportType ResourceType,
		const FString& DestinationPath);

	UFUNCTION(BlueprintPure, Category="Editor|Resource Import", meta=(DevelopmentOnly))
	static FString BuildAssetName(
		const FString& SourceFilename,
		const FResourceImportSettings& Settings);

	UFUNCTION(BlueprintCallable, Category="Editor|Resource Import", meta=(DevelopmentOnly))
	static FResourceImportBatchResult ImportResources(
		const TArray<FString>& SourceFiles,
		const FResourceImportSettings& Settings);
};
