#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "QuestJournalWidgetBuilderLibrary.generated.h"

UCLASS()
class ESCAPEGAMEEDITOR_API UQuestJournalWidgetBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Editor|Quest UI")
	static bool BuildQuestJournalWidget();

	static bool BuildQuestJournalWidgetAtPath(
		const FString& AssetDirectory,
		FString& OutError);
};
