// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"

#include "QuestTrackerWidget.generated.h"

class UDialogueQuestSubsystem;
class UQuestObjectiveRowWidget;
class UTextBlock;
class UVerticalBox;

UCLASS()
class ESCAPEGAME_API UQuestTrackerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Quest")
	void InitializeQuestTracker(UDialogueQuestSubsystem* NewDialogueQuestSubsystem);

	UFUNCTION(BlueprintCallable, Category="Quest")
	void RefreshTrackedQuest();

protected:
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestTitle;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestDescription;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_QuestState;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> VerticalBox_ObjectiveList;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Quest")
	TSubclassOf<UQuestObjectiveRowWidget> QuestObjectiveRowClass;

private:
	UFUNCTION()
	void HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID);

	void ApplyQuestDisplayData(const struct FQuestDisplayData& QuestDisplayData);
	void ClearQuestDisplay();
	void UnbindQuestRuntimeChanged();

	TWeakObjectPtr<UDialogueQuestSubsystem> DialogueQuestSubsystem;
};
