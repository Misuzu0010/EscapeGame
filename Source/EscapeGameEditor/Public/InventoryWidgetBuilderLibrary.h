#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "InventoryWidgetBuilderLibrary.generated.h"

UCLASS()
class ESCAPEGAMEEDITOR_API UInventoryWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Editor|Inventory")
	static bool EnsureInventoryFullBackground();

	UFUNCTION(BlueprintCallable, Category = "Editor|Inventory")
	static bool BuildInventoryWidgets();

	static bool BuildInventoryWidgetsAtPath(
		const FString& AssetDirectory,
		FString& OutError);
};
