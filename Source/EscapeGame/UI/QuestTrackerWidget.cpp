// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestTrackerWidget.h"

#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "UI/QuestObjectiveRowWidget.h"

#define LOCTEXT_NAMESPACE "QuestTrackerWidget"

namespace
{
FText GetQuestStateDisplayText(const EQuestState QuestState)
{
	switch (QuestState)
	{
	case EQuestState::NotStarted:
		return LOCTEXT("QuestStateNotStarted", "未开始");
	case EQuestState::Active:
		return LOCTEXT("QuestStateActive", "进行中");
	case EQuestState::ReadyToTurnIn:
		return LOCTEXT("QuestStateReadyToTurnIn", "可交付");
	case EQuestState::Completed:
		return LOCTEXT("QuestStateCompleted", "已完成");
	case EQuestState::RewardClaimed:
		return LOCTEXT("QuestStateRewardClaimed", "奖励已领取");
	case EQuestState::Failed:
		return LOCTEXT("QuestStateFailed", "已失败");
	default:
		return FText::GetEmpty();
	}
}
}

void UQuestTrackerWidget::InitializeQuestTracker(UDialogueQuestSubsystem* NewDialogueQuestSubsystem)
{
	UnbindQuestRuntimeChanged();
	DialogueQuestSubsystem = NewDialogueQuestSubsystem;

	if (NewDialogueQuestSubsystem)
	{
		NewDialogueQuestSubsystem->OnQuestRuntimeChanged.AddDynamic(
			this,
			&UQuestTrackerWidget::HandleQuestRuntimeChanged);
	}

	RefreshTrackedQuest();
}

void UQuestTrackerWidget::RefreshTrackedQuest()
{
	FQuestDisplayData QuestDisplayData;

	if (!DialogueQuestSubsystem.IsValid()
		|| !DialogueQuestSubsystem->GetTrackedQuestDisplayData(QuestDisplayData))
	{
		ClearQuestDisplay();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ApplyQuestDisplayData(QuestDisplayData);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UQuestTrackerWidget::NativeDestruct()
{
	UnbindQuestRuntimeChanged();
	Super::NativeDestruct();
}

void UQuestTrackerWidget::HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID)
{
	RefreshTrackedQuest();
}

void UQuestTrackerWidget::ApplyQuestDisplayData(const FQuestDisplayData& QuestDisplayData)
{
	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(QuestDisplayData.QuestTitle);
	}

	if (Text_QuestDescription)
	{
		Text_QuestDescription->SetText(QuestDisplayData.QuestDisplayDescription);
	}

	if (Text_QuestState)
	{
		Text_QuestState->SetText(GetQuestStateDisplayText(QuestDisplayData.QuestState));
	}

	if (!VerticalBox_ObjectiveList)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestTrackerWidget 刷新失败：VerticalBox_ObjectiveList 未绑定。"));
		return;
	}

	VerticalBox_ObjectiveList->ClearChildren();

	if (!QuestObjectiveRowClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestTrackerWidget 刷新失败：QuestObjectiveRowClass 未配置。"));
		return;
	}

	for (const FQuestObjectiveDisplayData& ObjectiveDisplayData : QuestDisplayData.Objectives)
	{
		UQuestObjectiveRowWidget* ObjectiveRow = CreateWidget<UQuestObjectiveRowWidget>(this, QuestObjectiveRowClass);
		if (!ObjectiveRow)
		{
			UE_LOG(LogTemp, Warning, TEXT("QuestTrackerWidget 创建目标行失败。"));
			continue;
		}

		ObjectiveRow->SetObjectiveData(ObjectiveDisplayData);
		VerticalBox_ObjectiveList->AddChildToVerticalBox(ObjectiveRow);
	}
}

void UQuestTrackerWidget::ClearQuestDisplay()
{
	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(FText::GetEmpty());
	}

	if (Text_QuestDescription)
	{
		Text_QuestDescription->SetText(FText::GetEmpty());
	}

	if (Text_QuestState)
	{
		Text_QuestState->SetText(FText::GetEmpty());
	}

	if (VerticalBox_ObjectiveList)
	{
		VerticalBox_ObjectiveList->ClearChildren();
	}
}

void UQuestTrackerWidget::UnbindQuestRuntimeChanged()
{
	if (DialogueQuestSubsystem.IsValid())
	{
		DialogueQuestSubsystem->OnQuestRuntimeChanged.RemoveDynamic(
			this,
			&UQuestTrackerWidget::HandleQuestRuntimeChanged);
	}

	DialogueQuestSubsystem.Reset();
}

#undef LOCTEXT_NAMESPACE
