#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UButton;
class UTextBlock;
class UScrollBox;

/** 共用现有星辉背包素材的样式适配器，避免菜单和快捷栏各自维护颜色。 */
namespace InventoryWidgetStyle
{
	FSlateBrush TextureBrush(const FString& RelativePath, const FLinearColor& Tint = FLinearColor::White);
	FButtonStyle ActionStyle(const FString& Action);
	FButtonStyle CategoryStyle(const FString& Category, bool bSelected);
	void ApplySurfaceStyle(UButton* Button);
	void ApplyTextStyle(UTextBlock* Text, int32 FontSize, bool bOnPaper = false);
	/** 背包列表和详情共用的细金色滚动条；不使用默认的大块滚动阴影。 */
	void ApplyScrollStyle(UScrollBox* ScrollBox);
	FText ItemTypeText(uint8 ItemType);
}
