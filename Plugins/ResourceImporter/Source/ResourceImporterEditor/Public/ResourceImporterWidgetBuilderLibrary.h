#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ResourceImporterWidgetBuilderLibrary.generated.h"

UCLASS()
class RESOURCEIMPORTEREDITOR_API UResourceImporterWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Editor|Resource Import")
	static bool BuildResourceImporterWidget();

	static bool BuildResourceImporterWidgetAtPath(
		const FString& AssetDirectory,
		const FString& AssetName,
		FString& OutError);
};
