// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemData.h"
#include "Components/TextBlock.h"
#include "ItemToolTipWidget.generated.h"

class UImage;

/** 物品悬浮提示卡（对应 WBP_ItemToolTip）。 */
UCLASS()
class ESCAPEGAME_API UItemToolTipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void UpdateToolTipInfo(const FItemData& InItemData);

protected:
	/** 提示中的物品名称。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;

	/** 提示中的物品描述与属性摘要。 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionText;

	/** 可选的物品分类标签文本。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TypeText;

	/** 可选的物品图标预览。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;
};
