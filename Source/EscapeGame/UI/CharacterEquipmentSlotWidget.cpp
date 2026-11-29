#include "UI/CharacterEquipmentSlotWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

void UCharacterEquipmentSlotWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (Image_RarityFrame)
	{
		Image_RarityFrame->SetBrushFromTexture(SlotRarityFrameTexture);
		Image_RarityFrame->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (Image_SlotTypePlaceholder)
	{
		Image_SlotTypePlaceholder->SetBrushFromTexture(SlotPlaceholderTexture);
		Image_SlotTypePlaceholder->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (Image_ItemIcon)
	{
		Image_ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (Image_SelectionHighlight)
	{
		Image_SelectionHighlight->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCharacterEquipmentSlotWidget::SetEquippedVisual(
	UTexture2D* InItemIcon,
	const FText& InTooltipText,
	bool bInHighlighted,
	bool bInLockedPlaceholder)
{
	SetToolTipText(InTooltipText);
	if (UButton* SlotButton = Cast<UButton>(GetWidgetFromName(TEXT("Button_Slot"))))
	{
		SlotButton->SetToolTipText(InTooltipText);
		SlotButton->SetIsEnabled(!bInLockedPlaceholder);
	}

	if (Image_ItemIcon)
	{
		if (IsValid(InItemIcon))
		{
			Image_ItemIcon->SetBrushFromTexture(InItemIcon, false);
			Image_ItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Image_ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (Image_SlotTypePlaceholder)
	{
		const bool bShowPlaceholder = !IsValid(InItemIcon);
		Image_SlotTypePlaceholder->SetVisibility(bShowPlaceholder ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		Image_SlotTypePlaceholder->SetRenderOpacity(bInLockedPlaceholder ? 0.45f : 1.0f);
	}

	if (Image_RarityFrame)
	{
		Image_RarityFrame->SetRenderOpacity(bInLockedPlaceholder ? 0.55f : 1.0f);
	}

	if (Image_SelectionHighlight)
	{
		Image_SelectionHighlight->SetVisibility(bInHighlighted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
