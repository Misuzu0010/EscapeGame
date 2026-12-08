// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestObjectiveRowWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "UI/EscapeUIStyleTokens.h"

#define LOCTEXT_NAMESPACE "QuestObjectiveRowWidget"

void UQuestObjectiveRowWidget::SetObjectiveData(const FQuestObjectiveDisplayData& ObjectiveData)
{
	if (Image_ObjectivePin)
	{
		const TCHAR* PinPath = ObjectiveData.bCompleted
			? EscapeUIv2::Textures::QuestStarPinDone
			: EscapeUIv2::Textures::QuestStarPinActive;
		if (UTexture2D* PinTexture = EscapeUIv2::LoadTexture(PinPath))
		{
			Image_ObjectivePin->SetBrush(EscapeUIv2::MakeImageBrush2x(PinTexture));
		}
	}

	if (Text_ObjectiveDescription)
	{
		const FText DisplayText = ObjectiveData.bOptional
			? FText::Format(LOCTEXT("OptionalObjectiveFormat", "（可选）{0}"), ObjectiveData.ObjectiveDisplayText)
			: ObjectiveData.ObjectiveDisplayText;
		Text_ObjectiveDescription->SetText(DisplayText);
		Text_ObjectiveDescription->SetColorAndOpacity(FSlateColor(
			ObjectiveData.bCompleted ? EscapeUIv2::MutedCaption() : EscapeUIv2::BodyIvory()));
		Text_ObjectiveDescription->SetToolTipText(ObjectiveData.HintText);
	}

	SetToolTipText(ObjectiveData.HintText);

	if (Text_ObjectiveProgress)
	{
		Text_ObjectiveProgress->SetText(FText::Format(
			LOCTEXT("ObjectiveProgressFormat", "{0} / {1}"),
			FText::AsNumber(ObjectiveData.CurrentCount),
			FText::AsNumber(ObjectiveData.RequiredCount)));
		Text_ObjectiveProgress->SetColorAndOpacity(FSlateColor(
			ObjectiveData.bCompleted ? EscapeUIv2::LuminousTeal() : EscapeUIv2::TitleGold()));
	}

	if (Text_ObjectiveCompletion)
	{
		Text_ObjectiveCompletion->SetText(ObjectiveData.bCompleted
			? LOCTEXT("ObjectiveCompleted", "[√]")
			: FText::GetEmpty());
		Text_ObjectiveCompletion->SetColorAndOpacity(FSlateColor(EscapeUIv2::TitleGold()));
	}
}

#undef LOCTEXT_NAMESPACE
