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
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 初始化：Widget=%s，Subsystem=%s。"),
		*GetNameSafe(this),
		*GetNameSafe(NewDialogueQuestSubsystem));

	UnbindQuestRuntimeChanged();
	DialogueQuestSubsystem = NewDialogueQuestSubsystem;

	if (NewDialogueQuestSubsystem)
	{
		NewDialogueQuestSubsystem->OnQuestRuntimeChanged.AddDynamic(
			this,
			&UQuestTrackerWidget::HandleQuestRuntimeChanged);
		UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 已绑定 OnQuestRuntimeChanged：Widget=%s。"),
			*GetNameSafe(this));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestTrackerWidget 初始化时 Subsystem 为空：Widget=%s。"),
			*GetNameSafe(this));
	}

	RefreshTrackedQuest();
}

void UQuestTrackerWidget::RefreshTrackedQuest()
{
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 开始刷新：Widget=%s，SubsystemValid=%s。"),
		*GetNameSafe(this),
		DialogueQuestSubsystem.IsValid() ? TEXT("true") : TEXT("false"));

	FQuestDisplayData QuestDisplayData;

	if (!DialogueQuestSubsystem.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("QuestTrackerWidget 刷新失败：Subsystem 无效，隐藏 Tracker。Widget=%s。"),
			*GetNameSafe(this));
		ClearQuestDisplay();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (!DialogueQuestSubsystem->GetTrackedQuestDisplayData(QuestDisplayData))
	{
		UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 无可显示的追踪任务，隐藏 Tracker：Widget=%s。"),
			*GetNameSafe(this));
		ClearQuestDisplay();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ApplyQuestDisplayData(QuestDisplayData);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 刷新成功：QuestID=%s，Objectives=%d，Visibility=Visible。"),
		*QuestDisplayData.QuestID.ToString(),
		QuestDisplayData.Objectives.Num());
}

void UQuestTrackerWidget::NativeDestruct()
{
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 销毁：Widget=%s。"), *GetNameSafe(this));
	UnbindQuestRuntimeChanged();
	Super::NativeDestruct();
}

void UQuestTrackerWidget::HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID)
{
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 收到任务刷新事件：ChangedQuestID=%s。"),
		*ChangedQuestID.ToString());
	RefreshTrackedQuest();
}

void UQuestTrackerWidget::ApplyQuestDisplayData(const FQuestDisplayData& QuestDisplayData)
{
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 应用显示数据：QuestID=%s，State=%d，Objectives=%d。"),
		*QuestDisplayData.QuestID.ToString(),
		static_cast<int32>(QuestDisplayData.QuestState),
		QuestDisplayData.Objectives.Num());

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
		UWidget* RuntimeObjectiveList = GetWidgetFromName(TEXT("VerticalBox_ObjectiveList"));
		UE_LOG(LogTemp, Warning,
			TEXT("QuestTrackerWidget 刷新失败：VerticalBox_ObjectiveList 未绑定。Widget=%s，Class=%s，RuntimeFind=%s，RuntimeClass=%s。"),
			*GetNameSafe(this),
			*GetNameSafe(GetClass()),
			RuntimeObjectiveList ? TEXT("found") : TEXT("missing"),
			*GetNameSafe(RuntimeObjectiveList ? RuntimeObjectiveList->GetClass() : nullptr));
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

	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 目标行重建完成：QuestID=%s，CreatedRows=%d。"),
		*QuestDisplayData.QuestID.ToString(),
		VerticalBox_ObjectiveList->GetChildrenCount());
}

void UQuestTrackerWidget::ClearQuestDisplay()
{
	UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 清空显示：Widget=%s。"), *GetNameSafe(this));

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
		UE_LOG(LogTemp, Verbose, TEXT("QuestTrackerWidget 已解绑 OnQuestRuntimeChanged：Widget=%s。"),
			*GetNameSafe(this));
	}

	DialogueQuestSubsystem.Reset();
}

#undef LOCTEXT_NAMESPACE
