#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "CharacterAttributesWidgetBuilderLibrary.generated.h"

/**
 * Editor-facing entry points for creating the Character Attributes Widget Blueprints.
 *
 * The implementation rebuilds only static Designer WidgetTrees. Runtime menu state,
 * input, equipment data, and live attribute binding are intentionally not owned here.
 */
UCLASS()
class ESCAPEGAMEEDITOR_API UCharacterAttributesWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Editor|Character Attributes")
	static bool BuildCharacterAttributesWidgets();

	UFUNCTION(BlueprintCallable, Category = "Editor|Character Attributes")
	static bool BuildCharacterAttributesWidgetsAtPath(
		const FString& AssetDirectory,
		FString& OutError);
};
