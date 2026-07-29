#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "QuestTrackerWidgetBuilderLibrary.generated.h"

UCLASS()
class ESCAPEGAMEEDITOR_API UQuestTrackerWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Editor|Quest UI")
	static bool BuildQuestTrackerWidgets();

	static bool BuildQuestTrackerWidgetsAtPath(
		const FString& AssetDirectory,
		FString& OutError);
};
