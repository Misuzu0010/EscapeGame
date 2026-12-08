#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UButton;
class UProgressBar;
class UTextBlock;
class UScrollBox;

/** 共用《星月断章》(UI_v2) 视觉规范的样式适配器，避免菜单和快捷栏各自维护贴图与颜色。 */
namespace InventoryWidgetStyle
{
	ESCAPEGAME_API FSlateBrush TextureBrush(const FString& AssetPathOrRelative, const FLinearColor& Tint = FLinearColor::White);
	ESCAPEGAME_API FButtonStyle ActionStyle(const FString& Action);
	ESCAPEGAME_API FButtonStyle CategoryStyle(const FString& Category, bool bSelected);
	ESCAPEGAME_API void ApplySurfaceStyle(UButton* Button);
	ESCAPEGAME_API void ApplyTextStyle(UTextBlock* Text, int32 FontSize, bool bBodyText = false);
	/** 背包列表、详情与对话历史共用的极细氧化铜滚动条（T_Menu_Scroll_*）。 */
	ESCAPEGAME_API void ApplyScrollStyle(UScrollBox* ScrollBox);
	/** 背包容量进度条样式（T_Menu_Capacity_Track / Fill）。 */
	ESCAPEGAME_API void ApplyCapacityProgressBarStyle(UProgressBar* ProgressBar);
	ESCAPEGAME_API FText ItemTypeText(uint8 ItemType);
}
