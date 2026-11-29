// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/DialogueWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Dialogue/DialogueParticipantComponent.h"
#include "Dialogue/DialogueQuestSubsystem.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "UI/DialogueOptionWidget.h"

void UDialogueWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 允许对话控件接收键盘焦点，使 SpaceBar / Enter / Escape 可推进无选项节点。
	SetIsFocusable(true);

	if (Button_Skip)
	{
		Button_Skip->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
	}
}

void UDialogueWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Button_Skip)
	{
		Button_Skip->OnClicked.AddUniqueDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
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

	if (Button_Skip)
	{
		Button_Skip->OnClicked.RemoveDynamic(this, &UDialogueWidget::HandleSkipButtonClicked);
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

FReply UDialogueWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey PressedKey = InKeyEvent.GetKey();
	if (PressedKey == EKeys::SpaceBar || PressedKey == EKeys::Enter || PressedKey == EKeys::Escape)
	{
		if (UDialogueQuestSubsystem* Subsystem = DialogueSubsystem.Get();
			IsValid(Subsystem) && Subsystem->IsConversationActive())
		{
			if (Subsystem->AdvanceOrCloseConversation())
			{
				return FReply::Handled();
			}

			if (PressedKey == EKeys::Escape && Subsystem->SkipConversation())
			{
				return FReply::Handled();
			}
		}
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UDialogueWidget::InitializeDialogueWidget(UDialogueQuestSubsystem* InDialogueSubsystem)
{
	UnbindDialogueSubsystem();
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
		if (IsValid(Participant)
			&& Participant->ParticipantID == CurrentNode.SpeakerID
			&& !Participant->DisplayName.IsEmpty())
		{
			SpeakerNameTextBlock->SetText(Participant->DisplayName);
		}
		else
		{
			SpeakerNameTextBlock->SetText(FText::FromString(CurrentNode.SpeakerID.ToString()));
		}
	}

	if (Image_SpeakerPortrait)
	{
		UTexture2D* PortraitTexture = (IsValid(Participant) && !Participant->Portrait.IsNull())
			? Participant->Portrait.LoadSynchronous()
			: nullptr;
		if (IsValid(PortraitTexture))
		{
			Image_SpeakerPortrait->SetBrushFromTexture(PortraitTexture, false);
			Image_SpeakerPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Image_SpeakerPortrait->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (SpeakerContextTextBlock)
	{
		SpeakerContextTextBlock->SetText(CurrentNode.SpeakerText);
	}

	const TArray<FDialogueOption> AvailableOptions = Subsystem->GetAvailableOptions();
	const bool bHasAvailableOptions = !AvailableOptions.IsEmpty();

	if (Image_ContinueIndicator)
	{
		Image_ContinueIndicator->SetVisibility(bHasAvailableOptions
			? ESlateVisibility::Collapsed
			: ESlateVisibility::HitTestInvisible);
	}

	if (Button_Skip)
	{
		const bool bCanSkipOrAdvance = !bHasAvailableOptions
			|| !IsValid(Participant)
			|| (Participant->bCanSkip && CurrentNode.bAllowSkip);
		Button_Skip->SetIsEnabled(bCanSkipOrAdvance);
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
	if (bHasAvailableOptions)
	{
		if (!OptionWidgetClass)
		{
			UE_LOG(LogEscapeDialogue, Warning, TEXT("DialogueWidget 选项控件类 OptionWidgetClass 未配置。"));
		}
		else
		{
			for (const FDialogueOption& Option : AvailableOptions)
			{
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

	if (Subsystem->GetAvailableOptions().IsEmpty())
	{
		Subsystem->AdvanceOrCloseConversation();
	}
	else
	{
		Subsystem->SkipConversation();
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
