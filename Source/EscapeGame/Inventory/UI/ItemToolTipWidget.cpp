// Fill out your copyright notice in the Description page of Project Settings.

#include "Inventory/UI/ItemToolTipWidget.h"

#include "Combat/WeaponDefinition.h"
#include "Components/Image.h"
#include "Equipment/EquipmentDefinition.h"
#include "Inventory/UI/InventoryWidgetStyle.h"

void UItemToolTipWidget::UpdateToolTipInfo(const FItemData& InItemData)
{
	if (NameText)
	{
		NameText->SetText(InItemData.ItemText.Name);
	}

	if (TypeText)
	{
		TypeText->SetText(InventoryWidgetStyle::ItemTypeText(static_cast<uint8>(InItemData.ItemType)));
	}

	if (IconImage)
	{
		if (IsValid(InItemData.Icon))
		{
			IconImage->SetBrushFromTexture(InItemData.Icon.Get(), false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			IconImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (DescriptionText)
	{
		if (const UEquipmentDefinition* EquipDef = Cast<UEquipmentDefinition>(InItemData.ItemLogic))
		{
			DescriptionText->SetText(EquipDef->BuildTooltipText(&InItemData, false));
		}
		else if (const UWeaponDefinition* WeaponDef = Cast<UWeaponDefinition>(InItemData.ItemLogic))
		{
			DescriptionText->SetText(WeaponDef->BuildTooltipText(&InItemData, false));
		}
		else
		{
			DescriptionText->SetText(InItemData.ItemText.Description);
		}
	}
}
