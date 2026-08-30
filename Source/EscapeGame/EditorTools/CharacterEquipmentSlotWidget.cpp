#include "EditorTools/CharacterEquipmentSlotWidget.h"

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
