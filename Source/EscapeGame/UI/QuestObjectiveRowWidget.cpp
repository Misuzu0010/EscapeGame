// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestObjectiveRowWidget.h"

#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "QuestObjectiveRowWidget"

void UQuestObjectiveRowWidget::SetObjectiveData(const FQuestObjectiveDisplayData& ObjectiveData)
{
	if (Text_ObjectiveDescription)
	{
		const FText DisplayText = ObjectiveData.bOptional
			? FText::Format(LOCTEXT("OptionalObjectiveFormat", "（可选）{0}"), ObjectiveData.ObjectiveDisplayText)
			: ObjectiveData.ObjectiveDisplayText;
		Text_ObjectiveDescription->SetText(DisplayText);
		Text_ObjectiveDescription->SetToolTipText(ObjectiveData.HintText);
	}

	SetToolTipText(ObjectiveData.HintText);

	if (Text_ObjectiveProgress)
	{
		Text_ObjectiveProgress->SetText(FText::Format(
			LOCTEXT("ObjectiveProgressFormat", "{0} / {1}"),
			FText::AsNumber(ObjectiveData.CurrentCount),
			FText::AsNumber(ObjectiveData.RequiredCount)));
	}

	if (Text_ObjectiveCompletion)
	{
		Text_ObjectiveCompletion->SetText(ObjectiveData.bCompleted
			? LOCTEXT("ObjectiveCompleted", "[√]")
			: FText::GetEmpty());
	}
}

#undef LOCTEXT_NAMESPACE
