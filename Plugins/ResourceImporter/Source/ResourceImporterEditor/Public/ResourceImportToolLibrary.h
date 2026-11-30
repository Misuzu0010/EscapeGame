#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ResourceImportToolLibrary.generated.h"

UENUM(BlueprintType)
enum class EResourceImportType : uint8
{
	UITexture UMETA(DisplayName="界面纹理（PNG）"),
	ItemStaticMesh UMETA(DisplayName="物品模型（FBX）")
};

UENUM(BlueprintType)
enum class EResourceImportNamingRule : uint8
{
	KeepSourceName UMETA(DisplayName="保留源文件名"),
	TypePrefix UMETA(DisplayName="类型前缀"),
	CustomPrefix UMETA(DisplayName="自定义前缀"),
	TypeAndCustomPrefix UMETA(DisplayName="类型与自定义前缀")
};

USTRUCT(BlueprintType)
struct RESOURCEIMPORTEREDITOR_API FResourceImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "资源类型"))
	EResourceImportType ResourceType = EResourceImportType::UITexture;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "导入目标路径"))
	FString DestinationPath;

	// Empty keeps the existing manual-file behavior. A non-empty root preserves source subfolders.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "源文件根目录"))
	FString SourceRootDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "资源命名规则"))
	EResourceImportNamingRule NamingRule = EResourceImportNamingRule::TypePrefix;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "自定义前缀"))
	FString CustomPrefix;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Resource Import", meta = (DisplayName = "自动补充碰撞体"))
	bool bGenerateMissingCollision = true;
};

USTRUCT(BlueprintType)
struct RESOURCEIMPORTEREDITOR_API FResourceImportFileResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "源文件名"))
	FString SourceFilename;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "资产名称"))
	FString AssetName;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "导入对象路径"))
	FString ImportedObjectPath;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "操作成功"))
	bool bSucceeded = false;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "消息列表"))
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

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "操作成功"))
	bool bSucceeded = false;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "所选文件数量"))
	int32 SelectedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "成功导入文件数量"))
	int32 ImportedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "导入失败文件数量"))
	int32 FailedFileCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "文件导入结果列表"))
	TArray<FResourceImportFileResult> FileResults;

	UPROPERTY(BlueprintReadOnly, Category="Resource Import", meta = (DisplayName = "消息列表"))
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
