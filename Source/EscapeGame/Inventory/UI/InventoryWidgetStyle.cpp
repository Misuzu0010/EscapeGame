#include "Inventory/UI/InventoryWidgetStyle.h"

#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Inventory/ItemData.h"
#include "UObject/SoftObjectPath.h"

namespace
{
	/**
	 * 缓存 /Game/UI/Inventory/Components/ 下的静态 UI 贴图，
	 * 避免每次构造按钮三态或分类样式时重复拼接路径并同步 LoadObject。
	 */
	UTexture2D* LoadCachedInventoryTexture(const FString& RelativePath)
	{
		if (RelativePath.IsEmpty())
		{
			return nullptr;
		}

		static TMap<FName, TWeakObjectPtr<UTexture2D>> TextureCache;
		const FName CacheKey(*RelativePath);
		if (const TWeakObjectPtr<UTexture2D>* Cached = TextureCache.Find(CacheKey))
		{
			if (UTexture2D* ValidTexture = Cached->Get())
			{
				return ValidTexture;
			}
		}

		// FSoftObjectPath 需要完整的 Package.Asset 路径，避免 TryLoad 只返回 UPackage。
		FString FullObjectPath = TEXT("/Game/UI/Inventory/Components/") + RelativePath;
		if (!RelativePath.Contains(TEXT(".")))
		{
			int32 LastSlashIndex = INDEX_NONE;
			const FString AssetName = RelativePath.FindLastChar(TEXT('/'), LastSlashIndex)
				? RelativePath.Mid(LastSlashIndex + 1)
				: RelativePath;
			FullObjectPath += TEXT(".");
			FullObjectPath += AssetName;
		}

		UTexture2D* LoadedTexture = Cast<UTexture2D>(FSoftObjectPath(FullObjectPath).TryLoad());
		if (LoadedTexture)
		{
			TextureCache.Add(CacheKey, LoadedTexture);
		}
		return LoadedTexture;
	}
}

FSlateBrush InventoryWidgetStyle::TextureBrush(const FString& RelativePath, const FLinearColor& Tint)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.SetResourceObject(LoadCachedInventoryTexture(RelativePath));
	Brush.TintColor = FSlateColor(Tint);
	return Brush;
}

FButtonStyle InventoryWidgetStyle::ActionStyle(const FString& Action)
{
	const FString Prefix = TEXT("action_buttons/T_action_") + Action + TEXT("_");
	FButtonStyle Style;
	Style.Normal = TextureBrush(Prefix + TEXT("normal"));
	Style.Hovered = TextureBrush(Prefix + TEXT("hover"));
	Style.Pressed = TextureBrush(Prefix + TEXT("pressed"));
	Style.Disabled = TextureBrush(Prefix + TEXT("disabled"));
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(0.0f);
	return Style;
}

FButtonStyle InventoryWidgetStyle::CategoryStyle(const FString& Category, bool bSelected)
{
	const FString Prefix = TEXT("category_tabs/T_category_") + Category + TEXT("_");
	FButtonStyle Style;
	Style.Normal = TextureBrush(Prefix + (bSelected ? TEXT("selected") : TEXT("normal")));
	Style.Hovered = TextureBrush(Prefix + (bSelected ? TEXT("selected") : TEXT("hover")));
	Style.Pressed = TextureBrush(Prefix + TEXT("selected"));
	Style.Disabled = TextureBrush(Prefix + TEXT("normal"), FLinearColor(0.45f, 0.45f, 0.45f));
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(0.0f);
	return Style;
}

void InventoryWidgetStyle::ApplySurfaceStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}
	FButtonStyle Style;
	Style.Normal = TextureBrush(TEXT("sidebar/T_dropdown_sort"));
	Style.Hovered = TextureBrush(TEXT("sidebar/T_dropdown_sort"), FLinearColor(1.25f, 1.18f, 0.95f));
	Style.Pressed = TextureBrush(TEXT("sidebar/T_dropdown_sort"), FLinearColor(0.65f, 0.76f, 1.0f));
	Style.Disabled = TextureBrush(TEXT("sidebar/T_dropdown_sort"), FLinearColor(0.4f, 0.4f, 0.4f));
	Button->SetStyle(Style);
}

void InventoryWidgetStyle::ApplyTextStyle(UTextBlock* Text, int32 FontSize, bool bOnPaper)
{
	if (Text)
	{
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(bOnPaper
			? FLinearColor(0.16f, 0.10f, 0.045f) : FLinearColor(0.95f, 0.77f, 0.43f)));
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void InventoryWidgetStyle::ApplyScrollStyle(UScrollBox* ScrollBox)
{
	if (!ScrollBox)
	{
		return;
	}
	ScrollBox->SetOrientation(Orient_Vertical);
	ScrollBox->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
	ScrollBox->SetScrollBarVisibility(ESlateVisibility::Visible);
	ScrollBox->SetAlwaysShowScrollbar(false);
	ScrollBox->SetAlwaysShowScrollbarTrack(false);
	ScrollBox->SetScrollbarThickness(FVector2D(6.0f, 6.0f));
	ScrollBox->SetScrollbarPadding(FMargin(6.0f, 3.0f, 2.0f, 3.0f));
	ScrollBox->SetAllowOverscroll(false);
	ScrollBox->SetAllowRightClickDragScrolling(false);
	ScrollBox->SetAnimateWheelScrolling(true);

	// 完整替换轨道、槽段和滑块，避免残留默认白块、端帽或灰色阴影。
	const FSlateNoResource NoBrush;
	FScrollBoxStyle ScrollStyle = ScrollBox->GetWidgetStyle();
	ScrollStyle.SetBarThickness(6.0f);
	ScrollStyle.TopShadowBrush = NoBrush;
	ScrollStyle.BottomShadowBrush = NoBrush;
	ScrollStyle.LeftShadowBrush = NoBrush;
	ScrollStyle.RightShadowBrush = NoBrush;
	ScrollBox->SetWidgetStyle(ScrollStyle);

	const FVector2D BrushSize(6.0f, 6.0f);
	FScrollBarStyle BarStyle;
	BarStyle.SetThickness(6.0f);
	BarStyle.VerticalBackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.025f, 0.02f, 0.015f, 0.2f), 3.0f, BrushSize);
	BarStyle.HorizontalBackgroundImage = NoBrush;
	BarStyle.VerticalTopSlotImage = NoBrush;
	BarStyle.VerticalBottomSlotImage = NoBrush;
	BarStyle.HorizontalTopSlotImage = NoBrush;
	BarStyle.HorizontalBottomSlotImage = NoBrush;
	BarStyle.NormalThumbImage = FSlateRoundedBoxBrush(FLinearColor(0.38f, 0.25f, 0.10f), 3.0f, BrushSize);
	BarStyle.HoveredThumbImage = FSlateRoundedBoxBrush(FLinearColor(0.57f, 0.39f, 0.17f), 3.0f, BrushSize);
	BarStyle.DraggedThumbImage = FSlateRoundedBoxBrush(FLinearColor(0.72f, 0.51f, 0.24f), 3.0f, BrushSize);
	ScrollBox->SetWidgetBarStyle(BarStyle);
}

FText InventoryWidgetStyle::ItemTypeText(uint8 ItemType)
{
	switch (static_cast<EItemType>(ItemType))
	{
	case EItemType::Key: return FText::FromString(TEXT("钥匙"));
	case EItemType::Tool: return FText::FromString(TEXT("工具"));
	case EItemType::Consumable: return FText::FromString(TEXT("消耗品"));
	case EItemType::BuffItem: return FText::FromString(TEXT("增益道具"));
	case EItemType::Weapon: return FText::FromString(TEXT("武器"));
	case EItemType::Armor: return FText::FromString(TEXT("防具"));
	case EItemType::Accessory: return FText::FromString(TEXT("饰品"));
	case EItemType::QuestItem: return FText::FromString(TEXT("任务物品"));
	default: return FText::FromString(TEXT("物品"));
	}
}
