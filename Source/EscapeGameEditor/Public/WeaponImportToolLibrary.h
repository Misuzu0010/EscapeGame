#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WeaponImportToolLibrary.generated.h"

USTRUCT(BlueprintType)
struct ESCAPEGAMEEDITOR_API FWeaponImportResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Weapon Import", meta = (DisplayName = "操作成功"))
	bool bSucceeded = false;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon Import", meta = (DisplayName = "静态网格对象路径"))
	FString StaticMeshObjectPath;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon Import", meta = (DisplayName = "材质对象路径"))
	FString MaterialObjectPath;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon Import", meta = (DisplayName = "武器配置对象路径"))
	FString WeaponDefinitionObjectPath;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon Import", meta = (DisplayName = "消息列表"))
	TArray<FString> Messages;

	void AddMessage(const FString& Message)
	{
		Messages.Add(Message);
	}
};

UCLASS()
class ESCAPEGAMEEDITOR_API UWeaponImportToolLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "TATools|Weapon Import", meta = (DevelopmentOnly))
	static FWeaponImportResult ImportWeaponFromObjFolder(
		const FString& SourceFolder,
		const FString& DestinationPath,
		const FString& AssetBaseName,
		float TraceRadius = 12.0f,
		FName AttachSocketName = TEXT("WeaponSocket"),
		FName TraceStartSocketName = TEXT("TraceStart"),
		FName TraceEndSocketName = TEXT("TraceEnd")
	);
};
