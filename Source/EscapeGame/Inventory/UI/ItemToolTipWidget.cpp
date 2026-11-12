// Fill out your copyright notice in the Description page of Project Settings.


#include "Inventory/UI/ItemToolTipWidget.h"

void UItemToolTipWidget::UpdateToolTipInfo(const FItemData& InItemData)
{
	if (NameText)
	{
		NameText->SetText(InItemData.ItemText.Name);
		//可以考虑添加一个枚举类枚举类型，根据类型设置不同颜色
	}
	if (DescriptionText)
	{
		DescriptionText->SetText(InItemData.ItemText.Description);
	}
}
