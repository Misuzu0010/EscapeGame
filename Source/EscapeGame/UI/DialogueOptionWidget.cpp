// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/DialogueOptionWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

void UDialogueOptionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (OptionButton)
	{
		OptionButton->OnClicked.AddUniqueDynamic(this, &UDialogueOptionWidget::HandleButtonClicked);
	}
}

void UDialogueOptionWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (OptionButton)
	{
		OptionButton->OnClicked.AddUniqueDynamic(this, &UDialogueOptionWidget::HandleButtonClicked);
	}
}

void UDialogueOptionWidget::NativeDestruct()
{
	if (OptionButton)
	{
		OptionButton->OnClicked.RemoveDynamic(this, &UDialogueOptionWidget::HandleButtonClicked);
	}

	Super::NativeDestruct();
}

void UDialogueOptionWidget::InitializeOption(const FGameplayTag& InOptionID, const FText& InOptionText)
{
	OptionID = InOptionID;

	if (OptionTextBlock)
	{
		OptionTextBlock->SetText(InOptionText);
	}

	SetOptionEnabled(true, FText::GetEmpty());
}

void UDialogueOptionWidget::SetOptionEnabled(bool bInEnabled, const FText& InUnavailableHint)
{
	if (OptionButton)
	{
		OptionButton->SetIsEnabled(bInEnabled);
		OptionButton->SetToolTipText(bInEnabled ? FText::GetEmpty() : InUnavailableHint);
	}

	SetToolTipText(bInEnabled ? FText::GetEmpty() : InUnavailableHint);
	SetRenderOpacity(bInEnabled ? 1.0f : 0.55f);

	if (!bInEnabled && OptionTextBlock && !InUnavailableHint.IsEmpty())
	{
		const FText BaseText = OptionTextBlock->GetText();
		OptionTextBlock->SetText(FText::Format(
			FText::FromString(TEXT("{0}（{1}）")),
			BaseText,
			InUnavailableHint));
	}
}

void UDialogueOptionWidget::HandleButtonClicked()
{
	if (!OptionID.IsValid())
	{
		return;
	}

	OnOptionClicked.Broadcast(OptionID);
}
