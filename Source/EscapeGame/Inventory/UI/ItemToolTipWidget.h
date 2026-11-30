// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemData.h"
#include "Components/TextBlock.h"
#include "ItemToolTipWidget.generated.h"

/**
 * 
 */
UCLASS()
class ESCAPEGAME_API UItemToolTipWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void UpdateToolTipInfo(const FItemData& InItemData);
protected:
	// 提示中的物品名称。
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock>NameText;

	// 提示中的物品描述。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock>DescriptionText;



	
};
