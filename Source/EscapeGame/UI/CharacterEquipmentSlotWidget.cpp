#include "UI/CharacterEquipmentSlotWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "UI/EscapeUIStyleTokens.h"

void UCharacterEquipmentSlotWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (Image_RarityFrame)
	{
		if (SlotRarityFrameTexture)
		{
			Image_RarityFrame->SetBrush(EscapeUIv2::MakeImageBrush2x(SlotRarityFrameTexture));
		}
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

	if (Image_LockedOverlay)
	{
		Image_LockedOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCharacterEquipmentSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UButton* SlotButton = Cast<UButton>(GetWidgetFromName(TEXT("Button_Slot"))))
	{
		CachedSlotButton = SlotButton;
		SlotButton->OnClicked.AddUniqueDynamic(this, &UCharacterEquipmentSlotWidget::HandleSlotButtonClicked);
	}
}

void UCharacterEquipmentSlotWidget::NativeDestruct()
{
	if (UButton* SlotButton = CachedSlotButton.Get())
	{
		SlotButton->OnClicked.RemoveDynamic(this, &UCharacterEquipmentSlotWidget::HandleSlotButtonClicked);
	}
	CachedSlotButton.Reset();

	Super::NativeDestruct();
}

void UCharacterEquipmentSlotWidget::BindEquipmentSlot(EEquipmentSlot InSlot)
{
	BoundEquipmentSlot = InSlot;
}

void UCharacterEquipmentSlotWidget::HandleSlotButtonClicked()
{
	if (BoundEquipmentSlot != EEquipmentSlot::None)
	{
		OnSlotClicked.Broadcast(BoundEquipmentSlot);
	}
}

FReply UCharacterEquipmentSlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && BoundEquipmentSlot != EEquipmentSlot::None)
	{
		OnSlotRightClicked.Broadcast(BoundEquipmentSlot);
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UCharacterEquipmentSlotWidget::SetEquippedVisual(
	UTexture2D* InItemIcon,
	const FText& InTooltipText,
	bool bInHighlighted,
	bool bInLockedPlaceholder,
	FLinearColor InRarityTint)
{
	SetToolTipText(InTooltipText);
	if (UButton* SlotButton = CachedSlotButton.IsValid()
		? CachedSlotButton.Get()
		: Cast<UButton>(GetWidgetFromName(TEXT("Button_Slot"))))
	{
		CachedSlotButton = SlotButton;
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
		Image_RarityFrame->SetColorAndOpacity(InRarityTint);
		const bool bHasItem = IsValid(InItemIcon);
		Image_RarityFrame->SetRenderOpacity(bInLockedPlaceholder ? 0.35f : (bHasItem ? 1.0f : 0.45f));
	}

	if (Image_LockedOverlay)
	{
		Image_LockedOverlay->SetVisibility(bInLockedPlaceholder ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (Image_SelectionHighlight)
	{
		Image_SelectionHighlight->SetVisibility(bInHighlighted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
