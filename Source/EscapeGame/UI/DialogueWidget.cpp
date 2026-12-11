// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/DialogueWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "Inventory/UI/InventoryWidgetStyle.h"
#include "UI/DialogueOptionWidget.h"
#include "UI/EscapeUIStyleTokens.h"

void UDialogueWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 允许对话控件接收键盘焦点，使 SpaceBar / Enter / Escape 可推进无选项节点。
	SetIsFocusable(true);

	if (Button_Skip)
	{
		Button_Skip->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
	}
	if (Button_History)
	{
		Button_History->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleHistoryButtonClicked);
	}
}

void UDialogueWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);

	if (Button_Skip)
	{
		Button_Skip->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
	}
	if (Button_History)
	{
		Button_History->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleHistoryButtonClicked);
	}

	for (UDialogueOptionWidget* PooledOption : OptionWidgetPool)
	{
		if (IsValid(PooledOption))
		{
			PooledOption->OnOptionClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleDialogueOptionClicked);
		}
	}
}

void UDialogueWidget::NativeDestruct()
{
	UnbindDialogueSubsystem();
	SetHistoryOverlayVisible(false);

	if (Button_Skip)
	{
		Button_Skip->OnClicked.RemoveDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
	}
	if (Button_History)
	{
		Button_History->OnClicked.RemoveDynamic(this, &UDialogueWidget::HandleHistoryButtonClicked);
	}
	if (HistoryCloseButton)
	{
		HistoryCloseButton->OnClicked.RemoveDynamic(this, &UDialogueWidget::HandleCloseHistoryClicked);
	}

	for (UDialogueOptionWidget* PooledOption : OptionWidgetPool)
	{
		if (IsValid(PooledOption))
		{
			PooledOption->OnOptionClicked.RemoveDynamic(this, &UDialogueWidget::HandleDialogueOptionClicked);
		}
	}

	Super::NativeDestruct();
}

FReply UDialogueWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey PressedKey = InKeyEvent.GetKey();
	if (bHistoryOverlayVisible)
	{
		if (PressedKey == EKeys::Escape)
		{
			SetHistoryOverlayVisible(false);
			return FReply::Handled();
		}
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}

	if (PressedKey == EKeys::SpaceBar || PressedKey == EKeys::Enter)
	{
		if (UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
			IsValid(Subsystem) && Subsystem->IsConversationActive())
		{
			if (Subsystem->AdvanceOrCloseConversation())
			{
				return FReply::Handled();
			}
		}
	}
	else if (PressedKey == EKeys::Escape)
	{
		if (UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
			IsValid(Subsystem) && Subsystem->IsConversationActive())
		{
			if (Subsystem->SkipConversation() || Subsystem->AdvanceOrCloseConversation())
			{
				return FReply::Handled();
			}
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UDialogueWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bHistoryOverlayVisible)
	{
		return FReply::Handled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
			IsValid(Subsystem) && Subsystem->IsConversationActive())
		{
			if (Subsystem->HasMoreLinesInCurrentNode() || Subsystem->GetAvailableOptions().IsEmpty())
			{
				Subsystem->AdvanceOrCloseConversation();
			}
			// 对话活跃期间吞掉空白区左键，防止玩家点下一句或犹豫选项时误触挥刀进入战斗。
			SetKeyboardFocus();
			return FReply::Handled();
		}
	}

	SetKeyboardFocus();
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UDialogueWidget::InitializeDialogueWidget(UDialogueQuestSubsystem* InDialogueSubsystem)
{
	UnbindDialogueSubsystem();
	SetHistoryOverlayVisible(false);
	DialogueSubsystem = InDialogueSubsystem;

	if (IsValid(InDialogueSubsystem))
	{
		InDialogueSubsystem->OnDialogueNodeChanged.AddUniqueDynamic(
			this,
			&UDialogueWidget::HandleDialogueNodeChanged);
		InDialogueSubsystem->OnConversationEnded.AddUniqueDynamic(
			this,
			&UDialogueWidget::HandleConversationEnded);
	}

	RefreshFromDialogue();
}

void UDialogueWidget::RefreshFromDialogue()
{
	UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
	if (!IsValid(Subsystem))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 刷新失败：对话子系统无效。"));
		CollapseAllPooledOptions();
		return;
	}

	if (!Subsystem->IsConversationActive())
	{
		UE_LOG(LogEscapeDialogue, Verbose, TEXT("DialogueWidget 刷新跳过：当前没有活跃对话。"));
		CollapseAllPooledOptions();
		return;
	}

	const FDialogueNode CurrentNode = Subsystem->GetCurrentNode();
	if (!CurrentNode.NodeID.IsValid())
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 刷新失败：当前节点 ID 非法。"));
		CollapseAllPooledOptions();
		return;
	}

	const UDialogueParticipantComponent* Participant = Subsystem->GetActiveParticipantComponent();

	if (SpeakerNameTextBlock)
	{
		SpeakerNameTextBlock->SetText(Subsystem->ResolveSpeakerDisplayName(CurrentNode.SpeakerID));
	}

	bool bHasPortraitVisible = false;
	if (Image_SpeakerPortrait)
	{
		// 仅当当前节点说话者与当前对话参与方一致时显示该 NPC 立绘，避免玩家/旁白台词错配 NPC 头像。
		const bool bSpeakerMatchesParticipant = IsValid(Participant)
			&& (!CurrentNode.SpeakerID.IsValid() || Participant->ParticipantID == CurrentNode.SpeakerID);
		UTexture2D* PortraitTexture = (bSpeakerMatchesParticipant && !Participant->Portrait.IsNull())
			? Participant->Portrait.LoadSynchronous()
			: nullptr;
		if (IsValid(PortraitTexture))
		{
			bHasPortraitVisible = true;
			Image_SpeakerPortrait->SetBrushFromTexture(PortraitTexture, false);
			Image_SpeakerPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Image_SpeakerPortrait->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 无有效头像时自动隐藏左侧八角外框，并将铭牌与正文区域向左平衡展开，避免留白或错位空框。
	if (Overlay_Portrait)
	{
		Overlay_Portrait->SetVisibility(bHasPortraitVisible
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}
	if (Overlay_Nameplate)
	{
		if (UCanvasPanelSlot* NameplateSlot = Cast<UCanvasPanelSlot>(Overlay_Nameplate->Slot))
		{
			NameplateSlot->SetPosition(FVector2D(bHasPortraitVisible ? 454.0f : 244.0f, 730.0f));
		}
	}
	UWidget* ContextLayoutTarget = ScrollBox_SpeakerContext
		? static_cast<UWidget*>(ScrollBox_SpeakerContext.Get())
		: static_cast<UWidget*>(SpeakerContextTextBlock.Get());
	if (ContextLayoutTarget)
	{
		if (UCanvasPanelSlot* ContextSlot = Cast<UCanvasPanelSlot>(ContextLayoutTarget->Slot))
		{
			ContextSlot->SetPosition(FVector2D(bHasPortraitVisible ? 468.0f : 260.0f, 814.0f));
			ContextSlot->SetSize(FVector2D(bHasPortraitVisible ? 1210.0f : 1418.0f, 184.0f));
		}
	}

	if (SpeakerContextTextBlock)
	{
		SpeakerContextTextBlock->SetText(Subsystem->GetCurrentSpeakerText());
	}
	if (ScrollBox_SpeakerContext)
	{
		ScrollBox_SpeakerContext->ScrollToStart();
	}

	const TArray<FDialogueOptionDisplayData> DisplayOptions = Subsystem->GetDisplayOptions();
	bool bHasSelectableOptions = false;
	for (const FDialogueOptionDisplayData& Item : DisplayOptions)
	{
		if (Item.bIsAvailable)
		{
			bHasSelectableOptions = true;
			break;
		}
	}

	if (Image_ContinueIndicator)
	{
		Image_ContinueIndicator->SetVisibility(bHasSelectableOptions
			? ESlateVisibility::Collapsed
			: ESlateVisibility::HitTestInvisible);
	}

	if (Button_Skip)
	{
		const bool bCanSkipOrAdvance = !bHasSelectableOptions
			|| !IsValid(Participant)
			|| (Participant->bCanSkip && CurrentNode.bAllowSkip);
		Button_Skip->SetIsEnabled(bCanSkipOrAdvance);
	}

	if (Button_History)
	{
		Button_History->SetIsEnabled(!Subsystem->GetActiveSessionTranscript().IsEmpty());
	}

	if (bHistoryOverlayVisible)
	{
		RefreshHistoryOverlay();
	}

	if (!OptionsBox)
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 刷新失败：OptionsBox 未绑定。"));
		return;
	}

	// 清理失效池项，防止极端重建场景下出现空指针。
	OptionWidgetPool.RemoveAll([](const TObjectPtr<UDialogueOptionWidget>& PooledWidget)
	{
		return !IsValid(PooledWidget);
	});

	int32 UsedOptionCount = 0;
	if (!DisplayOptions.IsEmpty())
	{
		if (!OptionWidgetClass)
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 选项控件类 OptionWidgetClass 未配置。"));
		}
		else
		{
			for (const FDialogueOptionDisplayData& DisplayItem : DisplayOptions)
			{
				const FDialogueOption& Option = DisplayItem.Option;
				UDialogueOptionWidget* OptionWidget = nullptr;
				if (UsedOptionCount < OptionWidgetPool.Num())
				{
					OptionWidget = OptionWidgetPool[UsedOptionCount];
				}
				else
				{
					OptionWidget = CreateWidget<UDialogueOptionWidget>(this, OptionWidgetClass);
					if (!OptionWidget)
					{
						UE_LOG(LogEscapeDialogue, Warning,
							TEXT("DialogueWidget 创建选项控件失败：OptionID=%s。"),
							*Option.OptionID.ToString());
						continue;
					}

					OptionsBox->AddChild(OptionWidget);
					OptionWidgetPool.Add(OptionWidget);
				}

				OptionWidget->OnOptionClicked.AddUniqueDynamic(
					this,
					&UDialogueWidget::HandleDialogueOptionClicked);
				OptionWidget->InitializeOption(Option.OptionID, Option.OptionText);
				OptionWidget->SetOptionEnabled(DisplayItem.bIsAvailable, DisplayItem.UnavailableHint);
				OptionWidget->SetVisibility(ESlateVisibility::Visible);
				++UsedOptionCount;
			}
		}
	}

	// 多余选项控件折叠留待下次节点切换复用，避免频繁销毁与重建。
	for (int32 Index = UsedOptionCount; Index < OptionWidgetPool.Num(); ++Index)
	{
		if (UDialogueOptionWidget* UnusedWidget = OptionWidgetPool[Index])
		{
			UnusedWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 节点刷新后恢复焦点到对话主控件，避免折叠旧选项按钮后键盘 Space/Enter/Escape 失焦。
	if (IsInViewport() && !bHistoryOverlayVisible)
	{
		SetKeyboardFocus();
	}
}

void UDialogueWidget::ToggleHistoryOverlay()
{
	SetHistoryOverlayVisible(!bHistoryOverlayVisible);
}

void UDialogueWidget::EnsureHistoryOverlayBuilt()
{
	if (HistoryOverlayBorder || !WidgetTree)
	{
		return;
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetWidgetFromName(TEXT("CanvasPanel_Root")));
	if (!RootCanvas)
	{
		return;
	}

	HistoryOverlayBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DialogueHistoryOverlay"));
	if (UTexture2D* MainPanelTex = EscapeUIv2::LoadTexture(EscapeUIv2::Textures::PanelMain))
	{
		HistoryOverlayBorder->SetBrush(EscapeUIv2::MakeNineSliceBrush2x(MainPanelTex, 92.f, 92.f, 92.f, 92.f));
	}
	else
	{
		HistoryOverlayBorder->SetBrush(FSlateColorBrush(EscapeUIv2::MenuBackingDark(0.95f)));
	}
	HistoryOverlayBorder->SetPadding(FMargin(32.0f, 26.0f));
	if (UCanvasPanelSlot* OverlaySlot = RootCanvas->AddChildToCanvas(HistoryOverlayBorder))
	{
		OverlaySlot->SetPosition(FVector2D(460.0f, 140.0f));
		OverlaySlot->SetSize(FVector2D(1000.0f, 520.0f));
		OverlaySlot->SetZOrder(40);
	}

	UVerticalBox* RootBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DialogueHistoryVBox"));
	HistoryOverlayBorder->SetContent(RootBox);

	UHorizontalBox* HeaderBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DialogueHistoryHeader"));
	RootBox->AddChildToVerticalBox(HeaderBox);

	UTextBlock* TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DialogueHistoryTitle"));
	TitleText->SetText(FText::FromString(TEXT("对话记录")));
	FSlateFontInfo TitleFont = TitleText->GetFont();
	TitleFont.Size = 22;
	TitleText->SetFont(TitleFont);
	TitleText->SetColorAndOpacity(FSlateColor(EscapeUIv2::TitleGold()));
	TitleText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	TitleText->SetShadowColorAndOpacity(EscapeUIv2::TextShadow());
	if (UHorizontalBoxSlot* TitleSlot = HeaderBox->AddChildToHorizontalBox(TitleText))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}

	HistoryCloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DialogueHistoryCloseButton"));
	HistoryCloseButton->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
	UTextBlock* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DialogueHistoryCloseText"));
	CloseLabel->SetText(FText::FromString(TEXT("关闭 (Esc)")));
	FSlateFontInfo CloseFont = CloseLabel->GetFont();
	CloseFont.Size = 15;
	CloseLabel->SetFont(CloseFont);
	CloseLabel->SetColorAndOpacity(FSlateColor(EscapeUIv2::TitleGold()));
	CloseLabel->SetMargin(FMargin(14.0f, 6.0f));
	HistoryCloseButton->SetContent(CloseLabel);
	HistoryCloseButton->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleCloseHistoryClicked);
	HeaderBox->AddChildToHorizontalBox(HistoryCloseButton);

	HistoryScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("DialogueHistoryScroll"));
	InventoryWidgetStyle::ApplyScrollStyle(HistoryScrollBox);
	if (UVerticalBoxSlot* ScrollSlot = RootBox->AddChildToVerticalBox(HistoryScrollBox))
	{
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ScrollSlot->SetPadding(FMargin(0.0f, 16.0f, 0.0f, 0.0f));
	}

	HistoryLinesBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DialogueHistoryLines"));
	HistoryScrollBox->AddChild(HistoryLinesBox);
	HistoryOverlayBorder->SetVisibility(ESlateVisibility::Collapsed);
}

void UDialogueWidget::RefreshHistoryOverlay()
{
	if (!HistoryLinesBox || !WidgetTree)
	{
		return;
	}

	HistoryLinesBox->ClearChildren();
	const UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
	if (!IsValid(Subsystem))
	{
		return;
	}

	const TArray<FDialogueTranscriptEntry>& Entries = Subsystem->GetActiveSessionTranscript();
	if (Entries.IsEmpty())
	{
		UTextBlock* EmptyLine = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		EmptyLine->SetText(FText::FromString(TEXT("暂无对话记录")));
		HistoryLinesBox->AddChildToVerticalBox(EmptyLine);
		return;
	}

	for (const FDialogueTranscriptEntry& Entry : Entries)
	{
		UTextBlock* LineText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		LineText->SetAutoWrapText(true);
		FSlateFontInfo LineFont = LineText->GetFont();
		LineFont.Size = 18;
		LineText->SetFont(LineFont);
		LineText->SetColorAndOpacity(FSlateColor(Entry.bIsPlayerChoice
			? EscapeUIv2::LunarMistHighlight()
			: EscapeUIv2::BodyIvory()));
		LineText->SetText(FText::Format(
			FText::FromString(TEXT("【{0}】{1}")),
			Entry.SpeakerName,
			Entry.ContentText));
		if (UVerticalBoxSlot* LineSlot = HistoryLinesBox->AddChildToVerticalBox(LineText))
		{
			LineSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}
	}

	if (HistoryScrollBox)
	{
		HistoryScrollBox->ScrollToEnd();
	}
}

void UDialogueWidget::SetHistoryOverlayVisible(bool bVisible)
{
	if (bVisible)
	{
		EnsureHistoryOverlayBuilt();
		if (HistoryOverlayBorder)
		{
			RefreshHistoryOverlay();
			HistoryOverlayBorder->SetVisibility(ESlateVisibility::Visible);
			bHistoryOverlayVisible = true;
		}
	}
	else
	{
		bHistoryOverlayVisible = false;
		if (HistoryOverlayBorder)
		{
			HistoryOverlayBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UDialogueWidget::HandleHistoryButtonClicked()
{
	ToggleHistoryOverlay();
}

void UDialogueWidget::HandleCloseHistoryClicked()
{
	SetHistoryOverlayVisible(false);
	if (IsInViewport())
	{
		SetKeyboardFocus();
	}
}

void UDialogueWidget::HandleDialogueOptionClicked(FGameplayTag OptionID)
{
	UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
	if (!IsValid(Subsystem))
	{
		UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 忽略选项点击：对话子系统无效。"));
		return;
	}

	const FGameplayTag PreviousNodeID = Subsystem->ActiveSession.CurrentNodeID;
	if (!Subsystem->SelectOption(OptionID))
	{
		UE_LOG(LogEscapeDialogue, Warning,
			TEXT("DialogueWidget 选择选项失败：SelectOption 返回 false。OptionID=%s。"),
			*OptionID.ToString());
		return;
	}

	// 若节点发生了切换，OnDialogueNodeChanged 已完成刷新；仅当停留在原节点（如无 NextNodeID）时主动刷新。
	if (Subsystem->IsConversationActive() && Subsystem->ActiveSession.CurrentNodeID == PreviousNodeID)
	{
		RefreshFromDialogue();
	}
}

void UDialogueWidget::HandleDialogueNodeChanged(FGameplayTag NewNodeID)
{
	RefreshFromDialogue();
}

void UDialogueWidget::HandleConversationEnded(EInterruptReason Reason)
{
	SetHistoryOverlayVisible(false);
	CollapseAllPooledOptions();

	if (Image_ContinueIndicator)
	{
		Image_ContinueIndicator->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UDialogueWidget::HandleSkipButtonClicked()
{
	UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
	if (!IsValid(Subsystem) || !Subsystem->IsConversationActive())
	{
		return;
	}

	// 「跳过」按钮优先按跳过策略直接结束整段对白；若当前节点不可跳过且无选项则退回逐句推进。
	if (!Subsystem->SkipConversation() && Subsystem->GetAvailableOptions().IsEmpty())
	{
		Subsystem->AdvanceOrCloseConversation();
	}
}

void UDialogueWidget::UnbindDialogueSubsystem()
{
	if (UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get(); IsValid(Subsystem))
	{
		Subsystem->OnDialogueNodeChanged.RemoveDynamic(
			this,
			&UDialogueWidget::HandleDialogueNodeChanged);
		Subsystem->OnConversationEnded.RemoveDynamic(
			this,
			&UDialogueWidget::HandleConversationEnded);
	}

	DialogueSubsystem.Reset();
}

void UDialogueWidget::CollapseAllPooledOptions()
{
	for (UDialogueOptionWidget* PooledWidget : OptionWidgetPool)
	{
		if (IsValid(PooledWidget))
		{
			PooledWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}
