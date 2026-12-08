// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/QuestListRowWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Dialogue/EscapeDialogueRuntimeTypes.h"
#include "UI/EscapeUIStyleTokens.h"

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
	CachedQuestState = QuestDisplayData.QuestState;
	bCachedTracked = QuestDisplayData.bIsTracked;

	RefreshTitleText();
	RefreshQuestBadge();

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
	CachedQuestState = EQuestState::Active;
	bCachedTracked = false;
	RefreshQuestBadge();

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
	if (Image_SelectedBackground)
	{
		Image_SelectedBackground->SetVisibility(bSelected
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}
	if (Text_QuestTitle)
	{
		Text_QuestTitle->SetColorAndOpacity(FSlateColor(
			bSelected ? EscapeUIv2::TitleGold() : EscapeUIv2::BodyIvory()));
	}
	// 同时保留蓝图可扩展通知钩子。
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
	RefreshQuestBadge();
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

	// 有独立追踪徽标图标时保持标题干净，无图标时回退文字星标前缀。
	Text_QuestTitle->SetText((bCachedTracked && !Image_QuestBadge)
		? FText::Format(LOCTEXT("TrackedQuestTitleFormat", "★ {0}"), CachedQuestTitle)
		: CachedQuestTitle);
}

void UQuestListRowWidget::RefreshQuestBadge()
{
	if (!Image_QuestBadge)
	{
		return;
	}
	if (!CachedQuestID.IsValid())
	{
		Image_QuestBadge->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const TCHAR* BadgePath = EscapeUIv2::Textures::QuestBadgeActive;
	if (bCachedTracked)
	{
		BadgePath = EscapeUIv2::Textures::QuestBadgeTracked;
	}
	else if (CachedQuestState == EQuestState::ReadyToTurnIn || CachedQuestState == EQuestState::Completed)
	{
		BadgePath = EscapeUIv2::Textures::QuestBadgeDone;
	}

	if (UTexture2D* BadgeTex = EscapeUIv2::LoadTexture(BadgePath))
	{
		Image_QuestBadge->SetBrush(EscapeUIv2::MakeImageBrush2x(BadgeTex));
	}
	Image_QuestBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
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
