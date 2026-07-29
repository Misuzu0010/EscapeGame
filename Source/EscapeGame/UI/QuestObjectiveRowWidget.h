// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Dialogue/EscapeDialogueTypes.h"

#include "QuestObjectiveRowWidget.generated.h"

class UTextBlock;

UCLASS()
class ESCAPEGAME_API UQuestObjectiveRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Quest")
	void SetObjectiveData(const FQuestObjectiveDisplayData& ObjectiveData);

protected:
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveDescription;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveProgress;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ObjectiveCompletion;
};
