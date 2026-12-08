// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestJournalWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Character/EscapeGameCharacter.h"
#include "Character/EscapeGamePlayerController.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputCoreTypes.h"
#include "UI/EscapeUIStyleTokens.h"
#include "UI/QuestListRowWidget.h"
#include "UI/QuestTrackerWidget.h"

namespace
{
// Journal 展示仍需要玩家处理的任务；已提交、失败等状态留给后续分页。
bool IsVisibleInQuestJournal(const FQuestDisplayData& QuestData)
{
	return QuestData.QuestState == EQuestState::Active
		|| QuestData.QuestState == EQuestState::ReadyToTurnIn;
}

int32 GetJournalStatePriority(const EQuestState QuestState)
{
	// 数字越小排序越靠前，因此“可交付”会显示在普通进行中任务之前。
	return QuestState == EQuestState::ReadyToTurnIn ? 0 : 1;
}
}

void UQuestJournalWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);

	if (Button_CloseJournal)
	{
		Button_CloseJournal->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleCloseButtonClicked);
	}
	if (Button_NavAttributes)
	{
		Button_NavAttributes->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleNavAttributesClicked);
	}
	if (Button_NavInventory)
	{
		Button_NavInventory->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleNavInventoryClicked);
	}
}

void UQuestJournalWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);

	if (Button_CloseJournal)
	{
		Button_CloseJournal->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleCloseButtonClicked);
	}
	if (Button_NavAttributes)
	{
		Button_NavAttributes->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleNavAttributesClicked);
	}
	if (Button_NavInventory)
	{
		Button_NavInventory->OnClicked.AddUniqueDynamic(this, &UQuestJournalWidget::HandleNavInventoryClicked);
	}
}

void UQuestJournalWidget::InitializeQuestJournal(UDialogueQuestSubsystem* NewQuestSubsystem)
{
	// 初始化可能因角色/Controller 重建而再次发生，必须先清理旧数据源的委托。
	UnbindQuestSubsystem();
	QuestSubsystem = NewQuestSubsystem;
	bQuestListDirty = true;

	if (!NewQuestSubsystem)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 初始化失败：UDialogueQuestSubsystem 为空。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	NewQuestSubsystem->OnQuestRuntimeChanged.AddUniqueDynamic(
		this,
		&UQuestJournalWidget::HandleQuestRuntimeChanged);
	NewQuestSubsystem->OnTrackedQuestChanged.AddUniqueDynamic(
		this,
		&UQuestJournalWidget::HandleTrackedQuestChanged);

	if (!QuestTrackWidget)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 初始化不完整：QuestTrackWidget 未绑定。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	// AddUniqueDynamic 保证重复初始化幂等，避免一次点击触发多次追踪请求。
	QuestTrackWidget->OnTrackQuestRequested.AddUniqueDynamic(
		this,
		&UQuestJournalWidget::HandleTrackQuestRequested);
	QuestTrackWidget->InitializeJournalPreview();

	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestJournal 初始化完成：Widget=%s，Subsystem=%s。"),
		*GetNameSafe(this),
		*GetNameSafe(NewQuestSubsystem));
}

void UQuestJournalWidget::ShowQuestJournal()
{
	// Widget 始终在 Viewport 中，因此这里维护自己的逻辑可见状态供 Controller 查询。
	bIsJournalVisible = true;
	SetVisibility(ESlateVisibility::Visible);

	// 没有任务变化时直接复用当前池化任务行，避免无意义刷新。
	if (bQuestListDirty)
	{
		RefreshQuestJournal();
	}
}

void UQuestJournalWidget::HideQuestJournal()
{
	bIsJournalVisible = false;
	// 使用 Collapsed 保留 WidgetTree、池化任务行和委托，关闭期间仍能接收任务变化并标脏。
	SetVisibility(ESlateVisibility::Collapsed);
}

void UQuestJournalWidget::RefreshQuestJournal()
{
	// 第一阶段：验证所有刷新所需依赖。失败时保留 Dirty，修复配置后可再次尝试。
	if (!QuestSubsystem.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 刷新中止：QuestSubsystem 无效。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	if (!VerticalBox_QuestList)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 刷新中止：VerticalBox_QuestList 未绑定。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	if (!QuestRowClass)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 刷新中止：QuestRowClass 未配置。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	if (!QuestTrackWidget)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 刷新中止：QuestTrackWidget 未绑定。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	// 第二阶段：只读取公开快照接口，不允许 UI 直接访问 QuestRuntimeMap。
	TArray<FQuestDisplayData> FilteredQuestList;
	for (const FQuestDisplayData& QuestData : QuestSubsystem->GetQuestDisplayDataList())
	{
		if (IsVisibleInQuestJournal(QuestData))
		{
			FilteredQuestList.Add(QuestData);
		}
	}

	// 第三阶段：建立确定性顺序，保证每次刷新不会因 TMap 遍历顺序不同而跳动。
	FilteredQuestList.Sort([](const FQuestDisplayData& Left, const FQuestDisplayData& Right)
	{
		const int32 LeftPriority = GetJournalStatePriority(Left.QuestState);
		const int32 RightPriority = GetJournalStatePriority(Right.QuestState);
		if (LeftPriority != RightPriority)
		{
			return LeftPriority < RightPriority;
		}

		const int32 TitleCompare = Left.QuestTitle.ToString().Compare(Right.QuestTitle.ToString());
		if (TitleCompare != 0)
		{
			return TitleCompare < 0;
		}

		// 同名任务用稳定 ID 兜底，避免 TMap 原始遍历顺序导致列表抖动。
		return Left.QuestID.ToString() < Right.QuestID.ToString();
	});

	// 第四阶段：池化复用 QuestRows（按需扩容并单次绑定 OnQuestSelected，多余行折叠并重置显示）。
	QuestRows.RemoveAll([](const TObjectPtr<UQuestListRowWidget>& PooledRow)
	{
		return !IsValid(PooledRow);
	});

	CachedQuestList.Reset();
	CachedQuestList.Reserve(FilteredQuestList.Num());
	bool bHadRowCreationFailure = false;
	int32 ActiveRowCount = 0;

	for (const FQuestDisplayData& QuestData : FilteredQuestList)
	{
		UQuestListRowWidget* QuestRow = nullptr;
		if (ActiveRowCount < QuestRows.Num())
		{
			QuestRow = QuestRows[ActiveRowCount];
		}
		else
		{
			QuestRow = CreateWidget<UQuestListRowWidget>(this, QuestRowClass);
			if (!QuestRow)
			{
				UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 创建任务行失败：QuestID=%s，RowClass=%s。"),
					*QuestData.QuestID.ToString(),
					*GetNameSafe(QuestRowClass.Get()));
				bHadRowCreationFailure = true;
				continue;
			}

			QuestRow->OnQuestSelected.AddUniqueDynamic(this, &UQuestJournalWidget::HandleQuestRowSelected);
			VerticalBox_QuestList->AddChildToVerticalBox(QuestRow);
			QuestRows.Add(QuestRow);
		}

		QuestRow->OnQuestSelected.AddUniqueDynamic(this, &UQuestJournalWidget::HandleQuestRowSelected);
		QuestRow->SetQuestData(QuestData, false);
		QuestRow->SetVisibility(ESlateVisibility::Visible);
		// 只缓存成功展示的任务，保持 CachedQuestList 与当前可见任务一一对应。
		CachedQuestList.Add(QuestData);
		++ActiveRowCount;
	}

	// 多余的池化行折叠隐藏并重置显示，避免残留旧任务选中态或过期 ID。
	for (int32 Index = ActiveRowCount; Index < QuestRows.Num(); ++Index)
	{
		if (UQuestListRowWidget* UnusedRow = QuestRows[Index])
		{
			UnusedRow->ResetQuestRow();
			UnusedRow->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	UpdateEmptyListIndicator(CachedQuestList.IsEmpty());

	// 第五阶段：在新列表上恢复选择，再决定是否需要保留 Dirty 以便重试失败行。
	RestoreSelection();
	// 创建失败时保持 Dirty，修复 WBP 配置后再次打开即可自动重试。
	bQuestListDirty = bHadRowCreationFailure;

	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestJournal 刷新完成：可见任务=%d，行池总量=%d，SelectedQuestID=%s。"),
		CachedQuestList.Num(),
		QuestRows.Num(),
		*SelectedQuestID.ToString());
}

void UQuestJournalWidget::NativeDestruct()
{
	UnbindQuestSubsystem();

	if (Button_CloseJournal)
	{
		Button_CloseJournal->OnClicked.RemoveDynamic(this, &UQuestJournalWidget::HandleCloseButtonClicked);
	}
	if (Button_NavAttributes)
	{
		Button_NavAttributes->OnClicked.RemoveDynamic(this, &UQuestJournalWidget::HandleNavAttributesClicked);
	}
	if (Button_NavInventory)
	{
		Button_NavInventory->OnClicked.RemoveDynamic(this, &UQuestJournalWidget::HandleNavInventoryClicked);
	}

	if (QuestTrackWidget)
	{
		QuestTrackWidget->OnTrackQuestRequested.RemoveDynamic(
			this,
			&UQuestJournalWidget::HandleTrackQuestRequested);
	}

	for (UQuestListRowWidget* QuestRow : QuestRows)
	{
		if (IsValid(QuestRow))
		{
			QuestRow->OnQuestSelected.RemoveDynamic(
				this,
				&UQuestJournalWidget::HandleQuestRowSelected);
		}
	}

	Super::NativeDestruct();
}

void UQuestJournalWidget::HandleCloseButtonClicked()
{
	if (OnCloseRequested.IsBound())
	{
		OnCloseRequested.Broadcast();
		return;
	}

	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleQuestJournalUI();
	}
	else
	{
		HideQuestJournal();
	}
}

void UQuestJournalWidget::HandleNavAttributesClicked()
{
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleCharacterAttributesUI();
	}
}

void UQuestJournalWidget::HandleNavInventoryClicked()
{
	if (AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer()))
	{
		Controller->ToggleInventoryUI();
	}
}

FReply UQuestJournalWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey PressedKey = InKeyEvent.GetKey();
	if (PressedKey == EKeys::Escape)
	{
		HandleCloseButtonClicked();
		return FReply::Handled();
	}

	AEscapeGamePlayerController* Controller = Cast<AEscapeGamePlayerController>(GetOwningPlayer());
	const AEscapeGameCharacter* Character = Controller ? Cast<AEscapeGameCharacter>(Controller->GetPawn()) : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Input = Controller && Controller->GetLocalPlayer()
		? Controller->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	if (Input && Character)
	{
		if (Character->GetQuestInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetQuestInputAction()).Contains(PressedKey))
		{
			HandleCloseButtonClicked();
			return FReply::Handled();
		}
		if (Character->GetInventoryInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetInventoryInputAction()).Contains(PressedKey))
		{
			Controller->ToggleInventoryUI();
			return FReply::Handled();
		}
		if (Character->GetAttributesInputAction()
			&& Input->QueryKeysMappedToAction(Character->GetAttributesInputAction()).Contains(PressedKey))
		{
			Controller->ToggleCharacterAttributesUI();
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UQuestJournalWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	return FReply::Handled();
}

FReply UQuestJournalWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	SetKeyboardFocus();
	return FReply::Handled();
}

FReply UQuestJournalWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

void UQuestJournalWidget::UpdateEmptyListIndicator(const bool bShowEmpty)
{
	if (!VerticalBox_QuestList)
	{
		return;
	}

	if (bShowEmpty && !EmptyListText && WidgetTree)
	{
		EmptyListText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("QuestJournalEmptyText"));
		if (EmptyListText)
		{
			EmptyListText->SetText(FText::FromString(TEXT("当前没有进行中的任务\n与场景中的 NPC 对话即可接取任务")));
			EmptyListText->SetAutoWrapText(true);
			EmptyListText->SetJustification(ETextJustify::Center);
			FSlateFontInfo FontInfo = EmptyListText->GetFont();
			FontInfo.Size = 20;
			EmptyListText->SetFont(FontInfo);
			EmptyListText->SetColorAndOpacity(FSlateColor(EscapeUIv2::SubheadStone()));
			if (UVerticalBoxSlot* EmptySlot = VerticalBox_QuestList->AddChildToVerticalBox(EmptyListText))
			{
				EmptySlot->SetHorizontalAlignment(HAlign_Center);
				EmptySlot->SetPadding(FMargin(16.0f, 64.0f, 16.0f, 16.0f));
			}
		}
	}

	if (EmptyListText)
	{
		EmptyListText->SetVisibility(bShowEmpty ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UQuestJournalWidget::HandleQuestRuntimeChanged(FGameplayTag ChangedQuestID)
{
	// Subsystem 事件就是缓存失效信号，不需要逐字段比较两份快照。
	bQuestListDirty = true;
	UE_LOG(LogEscapeDialogue, Verbose, TEXT("QuestJournal 收到任务变化：QuestID=%s，JournalVisible=%s。"),
		*ChangedQuestID.ToString(),
		bIsJournalVisible ? TEXT("true") : TEXT("false"));

	// 隐藏时只标脏，避免玩家看不到界面时仍反复刷新列表。
	if (bIsJournalVisible)
	{
		RefreshQuestJournal();
	}
}

void UQuestJournalWidget::HandleTrackedQuestChanged(FGameplayTag NewTrackedQuestID)
{
	for (FQuestDisplayData& QuestData : CachedQuestList)
	{
		QuestData.bIsTracked = NewTrackedQuestID.IsValid() && QuestData.QuestID == NewTrackedQuestID;
	}

	for (UQuestListRowWidget* QuestRow : QuestRows)
	{
		if (IsValid(QuestRow))
		{
			const bool bIsRowTracked = NewTrackedQuestID.IsValid() && QuestRow->GetQuestID() == NewTrackedQuestID;
			QuestRow->SetTracked(bIsRowTracked);
		}
	}

	if (QuestTrackWidget)
	{
		const bool bHasSelection = SelectedQuestID.IsValid() && FindCachedQuestData(SelectedQuestID) != nullptr;
		const bool bSelectedIsTracked = bHasSelection && NewTrackedQuestID.IsValid() && SelectedQuestID == NewTrackedQuestID;
		QuestTrackWidget->SetTrackButtonState(bHasSelection, bSelectedIsTracked);
	}
}

void UQuestJournalWidget::HandleQuestRowSelected(FGameplayTag QuestID)
{
	if (!FindCachedQuestData(QuestID))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 忽略任务行选择：缓存中不存在 QuestID=%s。"),
			*QuestID.ToString());
		return;
	}

	ApplySelectedQuest(QuestID);
}

void UQuestJournalWidget::HandleTrackQuestRequested()
{
	if (!SelectedQuestID.IsValid() || !FindCachedQuestData(SelectedQuestID))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 无法请求追踪：SelectedQuestID 无效或不在当前缓存中。QuestID=%s。"),
			*SelectedQuestID.ToString());
		return;
	}

	if (!QuestSubsystem.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 无法请求追踪：QuestSubsystem 无效。QuestID=%s。"),
			*SelectedQuestID.ToString());
		return;
	}

	// 若当前选中的正是全局追踪任务，再次点击则取消追踪；否则切换为追踪该任务。
	const bool bIsAlreadyTracked = QuestSubsystem->GetTrackedQuestID() == SelectedQuestID;
	if (bIsAlreadyTracked)
	{
		QuestSubsystem->ClearTrackedQuest();
		OnTrackQuestRequested.Broadcast(FGameplayTag());
		UE_LOG(LogEscapeDialogue, Log, TEXT("QuestJournal 已取消全局追踪任务。PreviousQuestID=%s。"),
			*SelectedQuestID.ToString());
		return;
	}

	if (!QuestSubsystem->SetTrackedQuest(SelectedQuestID))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestJournal 追踪请求被 Subsystem 拒绝。QuestID=%s。"),
			*SelectedQuestID.ToString());
		return;
	}

	OnTrackQuestRequested.Broadcast(SelectedQuestID);
	UE_LOG(LogEscapeDialogue, Log, TEXT("QuestJournal 已切换全局追踪任务。QuestID=%s。"),
		*SelectedQuestID.ToString());
}

void UQuestJournalWidget::UnbindQuestSubsystem()
{
	if (QuestSubsystem.IsValid())
	{
		QuestSubsystem->OnQuestRuntimeChanged.RemoveDynamic(
			this,
			&UQuestJournalWidget::HandleQuestRuntimeChanged);
		QuestSubsystem->OnTrackedQuestChanged.RemoveDynamic(
			this,
			&UQuestJournalWidget::HandleTrackedQuestChanged);
	}

	QuestSubsystem.Reset();
}

void UQuestJournalWidget::RestoreSelection()
{
	// 空列表必须先处理，后续分支才能安全访问 CachedQuestList[0]。
	if (CachedQuestList.IsEmpty())
	{
		SelectedQuestID = FGameplayTag();
		QuestTrackWidget->ClearDisplayedQuest();
		QuestTrackWidget->SetTrackButtonState(false, false);
		return;
	}

	// 优先保留玩家刚才正在查看的任务，避免任务进度刷新后选择突然跳走。
	if (FindCachedQuestData(SelectedQuestID))
	{
		ApplySelectedQuest(SelectedQuestID);
		return;
	}

	// 旧选择已消失时，优先预览 HUD 正在追踪的任务。
	if (QuestSubsystem.IsValid()
		&& FindCachedQuestData(QuestSubsystem->GetTrackedQuestID()))
	{
		ApplySelectedQuest(QuestSubsystem->GetTrackedQuestID());
		return;
	}

	// 没有可恢复选择时才退到排序后的第一项。
	ApplySelectedQuest(CachedQuestList[0].QuestID);
}

void UQuestJournalWidget::ApplySelectedQuest(const FGameplayTag QuestID)
{
	SelectedQuestID = QuestID;

	// 按 Row 自己缓存的 QuestID 匹配，折叠回收的池化行 CachedQuestID 为空，自动保持未选中。
	for (UQuestListRowWidget* QuestRow : QuestRows)
	{
		if (IsValid(QuestRow))
		{
			const bool bIsSelected = SelectedQuestID.IsValid() && QuestRow->GetQuestID() == SelectedQuestID;
			QuestRow->SetSelected(bIsSelected);
		}
	}

	RefreshSelectedQuestPreview();
}

void UQuestJournalWidget::RefreshSelectedQuestPreview()
{
	const FQuestDisplayData* SelectedQuestData = FindCachedQuestData(SelectedQuestID);
	if (!SelectedQuestData)
	{
		QuestTrackWidget->ClearDisplayedQuest();
		QuestTrackWidget->SetTrackButtonState(false, false);
		return;
	}

	QuestTrackWidget->DisplayQuestData(*SelectedQuestData);
	const bool bIsTracked = QuestSubsystem.IsValid() && QuestSubsystem->GetTrackedQuestID() == SelectedQuestID;
	QuestTrackWidget->SetTrackButtonState(true, bIsTracked);
}

const FQuestDisplayData* UQuestJournalWidget::FindCachedQuestData(const FGameplayTag QuestID) const
{
	return CachedQuestList.FindByPredicate([QuestID](const FQuestDisplayData& QuestData)
	{
		return QuestData.QuestID == QuestID;
	});
}
