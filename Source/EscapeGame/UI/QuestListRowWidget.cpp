// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestListRowWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"

#define LOCTEXT_NAMESPACE "QuestListRowWidget"

void UQuestListRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!Button_SelectQuest)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestRow 初始化失败：Button_SelectQuest 未绑定。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	// NativeOnInitialized 对同一实例只执行一次，使用 AddUniqueDynamic 保证幂等。
	Button_SelectQuest->OnClicked.AddUniqueDynamic(this, &UQuestListRowWidget::HandleSelectQuestClicked);
}

void UQuestListRowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Button_SelectQuest)
	{
		Button_SelectQuest->OnClicked.AddUniqueDynamic(this, &UQuestListRowWidget::HandleSelectQuestClicked);
	}
}

void UQuestListRowWidget::NativeDestruct()
{
	if (Button_SelectQuest)
	{
		Button_SelectQuest->OnClicked.RemoveDynamic(this, &UQuestListRowWidget::HandleSelectQuestClicked);
	}

	Super::NativeDestruct();
}

void UQuestListRowWidget::SetQuestData(const FQuestDisplayData& QuestDisplayData, const bool bSelected)
{
	// 先缓存 ID，后续按钮点击只需广播稳定标识，不依赖外部快照的内存地址。
	CachedQuestID = QuestDisplayData.QuestID;
	CachedQuestTitle = QuestDisplayData.QuestTitle;
	bCachedTracked = QuestDisplayData.bIsTracked;

	RefreshTitleText();

	if (Text_QuestStatus)
	{
		// 与 HUD 追踪器共用 EscapeQuestText::GetQuestStateDisplayText 单一本地化真源（ReadyToTurnIn 统一显示“可交付”）。
		Text_QuestStatus->SetText(EscapeQuestText::GetQuestStateDisplayText(QuestDisplayData.QuestState));
	}

	if (Text_QuestDistance)
	{
		// 距离目标的数据来源尚未设计，明确显示占位而不是伪造距离。
		Text_QuestDistance->SetText(LOCTEXT("QuestDistanceUnavailable", "--"));
	}

	SetSelected(bSelected);
}

void UQuestListRowWidget::ResetQuestRow()
{
	CachedQuestID = FGameplayTag();
	CachedQuestTitle = FText::GetEmpty();
	bCachedTracked = false;

	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetText(FText::GetEmpty());
	}

	if (Text_QuestStatus)
	{
		Text_QuestStatus->SetText(FText::GetEmpty());
	}

	if (Text_QuestDistance)
	{
		Text_QuestDistance->SetText(FText::GetEmpty());
	}

	SetSelected(false);
}

void UQuestListRowWidget::SetSelected(const bool bSelected)
{
	// C++ 不猜测美术层使用换图、颜色还是动画，只把逻辑状态交给 WBP。
	BP_ApplySelectedState(bSelected);
}

void UQuestListRowWidget::SetTracked(const bool bInTracked)
{
	if (bCachedTracked == bInTracked)
	{
		return;
	}
	bCachedTracked = bInTracked;
	RefreshTitleText();
}

void UQuestListRowWidget::RefreshTitleText()
{
	if (!Text_QuestTitle)
	{
		if (CachedQuestID.IsValid())
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestRow 显示不完整：Text_QuestTitle 未绑定。QuestID=%s。"),
				*CachedQuestID.ToString());
		}
		return;
	}

	Text_QuestTitle->SetText(bCachedTracked
		? FText::Format(LOCTEXT("TrackedQuestTitleFormat", "★ {0}"), CachedQuestTitle)
		: CachedQuestTitle);
}

void UQuestListRowWidget::HandleSelectQuestClicked()
{
	if (!CachedQuestID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("QuestRow 点击被忽略：缓存的 QuestID 无效。Widget=%s。"),
			*GetNameSafe(this));
		return;
	}

	OnQuestSelected.Broadcast(CachedQuestID);
}

#undef LOCTEXT_NAMESPACE
