// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestTrackerWidget.h"

#include "Components/Button.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "UI/QuestObjectiveRowWidget.h"

void UQuestTrackerWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UE_LOG(LogEscapeDialogue, Log,
		TEXT("[QuestHUD] Tracker NativeOnInitialized：Widget=%s，Class=%s，Title=%s，Description=%s，State=%s，ObjectiveList=%s，Button=%s，RowClass=%s。"),
		*GetNameSafe(this),
		*GetNameSafe(GetClass()),
		Text_QuestTitle ? TEXT("bound") : TEXT("missing"),
		Text_QuestDescription ? TEXT("bound") : TEXT("missing"),
		Text_QuestState ? TEXT("bound") : TEXT("missing"),
		VerticalBox_ObjectiveList ? TEXT("bound") : TEXT("missing"),
		Button_TrackQuest ? TEXT("bound") : TEXT("missing"),
		*GetNameSafe(QuestObjectiveRowClass));

	if (Button_TrackQuest)
	{
		// 按钮只发出 UI 请求，具体追踪规则由 Journal 和 Subsystem 决定。
		Button_TrackQuest->OnClicked.AddUniqueDynamic(this, &UQuestTrackerWidget::HandleTrackQuestClicked);
	}
}

void UQuestTrackerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Button_TrackQuest)
	{
		Button_TrackQuest->OnClicked.AddUniqueDynamic(this, &UQuestTrackerWidget::HandleTrackQuestClicked);
	}
}

void UQuestTrackerWidget::InitializeQuestTracker(UDialogueQuestSubsystem* NewDialogueQuestSubsystem)
{
	UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 初始化：Widget=%s，Subsystem=%s。"),
		*GetNameSafe(this),
		*GetNameSafe(NewDialogueQuestSubsystem));

	// HUD 模式由 Subsystem 主动驱动，不允许显示 Journal 专用的追踪命令按钮。
	bJournalPreviewMode = false;
	if (Button_TrackQuest)
	{
		Button_TrackQuest->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (HUDHeaderBacking)
	{
		HUDHeaderBacking->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (HUDBodyBacking)
	{
		HUDBodyBacking->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (JournalPanelBacking)
	{
		JournalPanelBacking->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (Text_HeaderCaption)
	{
		Text_HeaderCaption->SetText(FText::FromString(TEXT("当前追踪")));
	}
	if (Text_ObjectivesCaption)
	{
		Text_ObjectivesCaption->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (VBox_TrackerContent)
	{
		if (UOverlaySlot* ContentSlot = Cast<UOverlaySlot>(VBox_TrackerContent->Slot))
		{
			ContentSlot->SetPadding(FMargin(0.0f));
		}
	}
	if (Overlay_UnifiedQuestCard)
	{
		if (UVerticalBoxSlot* CardSlot = Cast<UVerticalBoxSlot>(Overlay_UnifiedQuestCard->Slot))
		{
			CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
	}
	if (SizeBox_ObjectivesScroll)
	{
		SizeBox_ObjectivesScroll->SetMaxDesiredHeight(180.0f);
		if (UVerticalBoxSlot* ScrollBoxSlot = Cast<UVerticalBoxSlot>(SizeBox_ObjectivesScroll->Slot))
		{
			ScrollBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			ScrollBoxSlot->SetPadding(FMargin(10.0f, 0.0f, 10.0f, 10.0f));
		}
	}

	// 支持重复初始化：切换数据源前先对称解绑旧 Subsystem。
	UnbindQuestRuntimeChanged();
	DialogueQuestSubsystem = NewDialogueQuestSubsystem;

	if (NewDialogueQuestSubsystem)
	{
		NewDialogueQuestSubsystem->OnQuestRuntimeChanged.AddUniqueDynamic(
			this,
			&UQuestTrackerWidget::HandleQuestRuntimeChanged);
		NewDialogueQuestSubsystem->OnTrackedQuestChanged.AddUniqueDynamic(
			this,
			&UQuestTrackerWidget::HandleTrackedQuestChanged);
		UE_LOG(LogEscapeDialogue, Log,
			TEXT("[QuestHUD] Tracker 已绑定任务委托：Widget=%s，RuntimeBound=%s，TrackedBound=%s，CurrentTrackedQuest=%s。"),
			*GetNameSafe(this),
			NewDialogueQuestSubsystem->OnQuestRuntimeChanged.IsBound() ? TEXT("true") : TEXT("false"),
			NewDialogueQuestSubsystem->OnTrackedQuestChanged.IsBound() ? TEXT("true") : TEXT("false"),
			*NewDialogueQuestSubsystem->GetTrackedQuestID().ToString());
	}
	else
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTrackerWidget 初始化时 Subsystem 为空：Widget=%s。"),
			*GetNameSafe(this));
	}

	RefreshTrackedQuest();
}

void UQuestTrackerWidget::InitializeJournalPreview()
{
	// Journal 右栏只显示传入快照，不能订阅或修改全局追踪任务。
	UnbindQuestRuntimeChanged();
	bJournalPreviewMode = true;

	if (HUDHeaderBacking)
	{
		HUDHeaderBacking->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (HUDBodyBacking)
	{
		HUDBodyBacking->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (JournalPanelBacking)
	{
		JournalPanelBacking->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (Text_HeaderCaption)
	{
		Text_HeaderCaption->SetText(FText::FromString(TEXT("任务详情")));
	}
	if (Text_ObjectivesCaption)
	{
		Text_ObjectivesCaption->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (VBox_TrackerContent)
	{
		if (UOverlaySlot* ContentSlot = Cast<UOverlaySlot>(VBox_TrackerContent->Slot))
		{
			ContentSlot->SetPadding(FMargin(36.0f, 32.0f, 36.0f, 32.0f));
		}
	}
	if (Overlay_UnifiedQuestCard)
	{
		if (UVerticalBoxSlot* CardSlot = Cast<UVerticalBoxSlot>(Overlay_UnifiedQuestCard->Slot))
		{
			CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}
	if (SizeBox_ObjectivesScroll)
	{
		SizeBox_ObjectivesScroll->ClearMaxDesiredHeight();
		if (UVerticalBoxSlot* ScrollBoxSlot = Cast<UVerticalBoxSlot>(SizeBox_ObjectivesScroll->Slot))
		{
			ScrollBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ScrollBoxSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 10.0f));
		}
	}

	if (Button_TrackQuest)
	{
		Button_TrackQuest->SetVisibility(ESlateVisibility::Visible);
	}
	else
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTracker Journal 预览初始化不完整：Button_TrackQuest 未绑定。Widget=%s。"),
			*GetNameSafe(this));
	}

	ClearDisplayedQuest();
}

void UQuestTrackerWidget::DisplayQuestData(const FQuestDisplayData& QuestDisplayData)
{
	// 防止 HUD Tracker 被外部手动快照覆盖；只有 Journal 内嵌实例允许此入口。
	if (!bJournalPreviewMode)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTracker 拒绝手动预览：当前不是 Journal 预览模式。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	ApplyQuestDisplayData(QuestDisplayData);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UQuestTrackerWidget::ClearDisplayedQuest()
{
	ClearQuestDisplay();
}

void UQuestTrackerWidget::SetTrackRequestEnabled(const bool bEnabled)
{
	if (Button_TrackQuest)
	{
		Button_TrackQuest->SetIsEnabled(bEnabled);
	}
}

void UQuestTrackerWidget::SetTrackButtonState(const bool bEnabled, const bool bIsCurrentlyTracked)
{
	SetTrackRequestEnabled(bEnabled);
	if (Text_TrackQuestLabel)
	{
		Text_TrackQuestLabel->SetText(FText::FromString(bIsCurrentlyTracked ? TEXT("取消追踪") : TEXT("追踪任务")));
	}
}

void UQuestTrackerWidget::RefreshTrackedQuest()
{
	UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 开始刷新：Widget=%s，SubsystemValid=%s，TrackedQuest=%s。"),
		*GetNameSafe(this),
		DialogueQuestSubsystem.IsValid() ? TEXT("true") : TEXT("false"),
		DialogueQuestSubsystem.IsValid()
			? *DialogueQuestSubsystem->GetTrackedQuestID().ToString()
			: TEXT("None"));

	FQuestDisplayData QuestDisplayData;

	if (!DialogueQuestSubsystem.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTrackerWidget 刷新失败：Subsystem 无效，隐藏 Tracker。Widget=%s。"),
			*GetNameSafe(this));
		ClearQuestDisplay();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 没有全局追踪任务是正常空状态，清空并隐藏而不是保留上一份过期内容。
	if (!DialogueQuestSubsystem->GetTrackedQuestDisplayData(QuestDisplayData))
	{
		UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 无可显示任务并隐藏：Widget=%s，TrackedQuest=%s。"),
			*GetNameSafe(this),
			*DialogueQuestSubsystem->GetTrackedQuestID().ToString());
		ClearQuestDisplay();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ApplyQuestDisplayData(QuestDisplayData);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 刷新成功：QuestID=%s，Objectives=%d，Visibility=SelfHitTestInvisible。"),
		*QuestDisplayData.QuestID.ToString(),
		QuestDisplayData.Objectives.Num());
}

void UQuestTrackerWidget::NativeDestruct()
{
	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTrackerWidget 销毁：Widget=%s。"), *GetNameSafe(this));
	UnbindQuestRuntimeChanged();
	if (Button_TrackQuest)
	{
		Button_TrackQuest->OnClicked.RemoveDynamic(this, &UQuestTrackerWidget::HandleTrackQuestClicked);
	}
	Super::NativeDestruct();
}

void UQuestTrackerWidget::HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID)
{
	if (bJournalPreviewMode)
	{
		return;
	}

	// HUD 自动模式下过滤无关后台任务的进度变更，避免无意义的 HUD 重刷。
	if (DialogueQuestSubsystem.IsValid() && ChangedQuestID.IsValid())
	{
		const FGameplayTag TrackedQuestID = DialogueQuestSubsystem->GetTrackedQuestID();
		if (TrackedQuestID.IsValid() && ChangedQuestID != TrackedQuestID)
		{
			UE_LOG(LogEscapeDialogue, Verbose,
				TEXT("[QuestHUD] Tracker 忽略无关任务更新：ChangedQuestID=%s，TrackedQuestID=%s。"),
				*ChangedQuestID.ToString(),
				*TrackedQuestID.ToString());
			return;
		}
	}

	UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 收到任务刷新事件：ChangedQuestID=%s。"),
		*ChangedQuestID.ToString());
	RefreshTrackedQuest();
}

void UQuestTrackerWidget::HandleTrackedQuestChanged(FGameplayTag NewTrackedQuestID)
{
	UE_LOG(LogEscapeDialogue, Log, TEXT("[QuestHUD] Tracker 收到全局追踪变化：QuestID=%s。"),
		*NewTrackedQuestID.ToString());
	RefreshTrackedQuest();
}

void UQuestTrackerWidget::HandleTrackQuestClicked()
{
	if (!bJournalPreviewMode)
	{
		UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTracker 忽略追踪按钮：HUD 模式不处理 Journal 命令。"));
		return;
	}

	OnTrackQuestRequested.Broadcast();
}

void UQuestTrackerWidget::ApplyQuestDisplayData(const FQuestDisplayData& QuestDisplayData)
{
	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTrackerWidget 应用显示数据：QuestID=%s，State=%d，Objectives=%d。"),
		*QuestDisplayData.QuestID.ToString(),
		static_cast<int32>(QuestDisplayData.QuestState),
		QuestDisplayData.Objectives.Num());

	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(QuestDisplayData.QuestTitle);
	}

	if (Text_QuestDescription)
	{
		FText FullDescription = QuestDisplayData.QuestDisplayDescription;
		if (bJournalPreviewMode && !QuestDisplayData.RewardSummaries.IsEmpty())
		{
			FString Combined = FullDescription.ToString();
			Combined += TEXT("\n\n任务奖励：");
			for (const FText& RewardLine : QuestDisplayData.RewardSummaries)
			{
				Combined += TEXT("\n· ");
				Combined += RewardLine.ToString();
			}
			FullDescription = FText::FromString(Combined);
		}
		Text_QuestDescription->SetText(FullDescription);
	}

	if (Text_QuestState)
	{
		Text_QuestState->SetText(EscapeQuestText::GetQuestStateDisplayText(QuestDisplayData.QuestState));
	}
	else
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("[QuestHUD] Tracker 显示状态控件未绑定：Widget=%s。"),
			*GetNameSafe(this));
	}

	if (!Text_QuestTitle || !Text_QuestDescription)
	{
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("[QuestHUD] Tracker 标题或描述控件未完整绑定：Widget=%s，Title=%s，Description=%s。"),
			*GetNameSafe(this),
			Text_QuestTitle ? TEXT("bound") : TEXT("missing"),
			Text_QuestDescription ? TEXT("bound") : TEXT("missing"));
	}

	if (!VerticalBox_ObjectiveList)
	{
		UWidget* RuntimeObjectiveList = GetWidgetFromName(TEXT("VerticalBox_ObjectiveList"));
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("QuestTrackerWidget 刷新失败：VerticalBox_ObjectiveList 未绑定。Widget=%s，Class=%s，RuntimeFind=%s，RuntimeClass=%s。"),
			*GetNameSafe(this),
			*GetNameSafe(GetClass()),
			RuntimeObjectiveList ? TEXT("found") : TEXT("missing"),
			*GetNameSafe(RuntimeObjectiveList ? RuntimeObjectiveList->GetClass() : nullptr));
		return;
	}

	// 清理失效池项，再按目标数量复用或扩容目标行，避免频繁 ClearChildren / CreateWidget。
	ObjectiveRowPool.RemoveAll([](const TObjectPtr<UQuestObjectiveRowWidget>& PooledRow)
	{
		return !IsValid(PooledRow);
	});

	int32 UsedRowCount = 0;
	if (!QuestDisplayData.Objectives.IsEmpty())
	{
		if (!QuestObjectiveRowClass)
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTrackerWidget 刷新失败：QuestObjectiveRowClass 未配置。"));
		}
		else
		{
			for (const FQuestObjectiveDisplayData& ObjectiveDisplayData : QuestDisplayData.Objectives)
			{
				UQuestObjectiveRowWidget* ObjectiveRow = nullptr;
				if (UsedRowCount < ObjectiveRowPool.Num())
				{
					ObjectiveRow = ObjectiveRowPool[UsedRowCount];
				}
				else
				{
					ObjectiveRow = CreateWidget<UQuestObjectiveRowWidget>(this, QuestObjectiveRowClass);
					if (!ObjectiveRow)
					{
						UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestTrackerWidget 创建目标行失败。"));
						continue;
					}

					VerticalBox_ObjectiveList->AddChildToVerticalBox(ObjectiveRow);
					ObjectiveRowPool.Add(ObjectiveRow);
				}

				ObjectiveRow->SetObjectiveData(ObjectiveDisplayData);
				ObjectiveRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				++UsedRowCount;
			}
		}
	}

	// 多余的池化目标行折叠留待后续复用。
	for (int32 Index = UsedRowCount; Index < ObjectiveRowPool.Num(); ++Index)
	{
		if (UQuestObjectiveRowWidget* UnusedRow = ObjectiveRowPool[Index])
		{
			UnusedRow->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTrackerWidget 目标行刷新完成：QuestID=%s，ActiveRows=%d，PoolSize=%d。"),
		*QuestDisplayData.QuestID.ToString(),
		UsedRowCount,
		ObjectiveRowPool.Num());
}

void UQuestTrackerWidget::ClearQuestDisplay()
{
	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTrackerWidget 清空显示：Widget=%s。"), *GetNameSafe(this));

	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(bJournalPreviewMode
			? FText::FromString(TEXT("暂无选中任务"))
			: FText::GetEmpty());
	}

	if (Text_QuestDescription)
	{
		Text_QuestDescription->SetText(bJournalPreviewMode
			? FText::FromString(TEXT("当前没有可预览的任务。与场景中的 NPC 对话接取任务后，可在此查看详情与进度。"))
			: FText::GetEmpty());
	}

	if (Text_QuestState)
	{
		Text_QuestState->SetText(FText::GetEmpty());
	}

	if (Text_TrackQuestLabel)
	{
		Text_TrackQuestLabel->SetText(FText::FromString(TEXT("追踪任务")));
	}

	// 折叠全部池化目标行以保留对象池，避免下次显示再重新分配 Widget。
	for (UQuestObjectiveRowWidget* PooledRow : ObjectiveRowPool)
	{
		if (IsValid(PooledRow))
		{
			PooledRow->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UQuestTrackerWidget::UnbindQuestRuntimeChanged()
{
	if (DialogueQuestSubsystem.IsValid())
	{
		DialogueQuestSubsystem->OnQuestRuntimeChanged.RemoveDynamic(
			this,
			&UQuestTrackerWidget::HandleQuestRuntimeChanged);
		DialogueQuestSubsystem->OnTrackedQuestChanged.RemoveDynamic(
			this,
			&UQuestTrackerWidget::HandleTrackedQuestChanged);
		UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestTrackerWidget 已解绑任务委托：Widget=%s。"),
			*GetNameSafe(this));
	}

	DialogueQuestSubsystem.Reset();
}
