#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "DialogueWidgetBuilderLibrary.generated.h"

UCLASS()
class ESCAPEGAMEEDITOR_API UDialogueWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Editor|Dialogue UI")
	static bool BuildDialogueWidgets();

	static bool BuildDialogueWidgetsAtPath(
		const FString& AssetDirectory,
		FString& OutError);
};
