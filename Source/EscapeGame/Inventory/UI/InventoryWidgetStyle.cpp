#include "Inventory/UI/InventoryWidgetStyle.h"

#include "Brushes/SlateNoResource.h"
#include "Components/Button.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Inventory/ItemData.h"
#include "UI/EscapeUIStyleTokens.h"

namespace
{
	UTexture2D* LoadInventoryV2Texture(const FString& AssetPathOrRelative)
	{
		if (AssetPathOrRelative.IsEmpty())
		{
			return nullptr;
		}
		if (AssetPathOrRelative.StartsWith(TEXT("/Game/")))
		{
			FString FullPath = AssetPathOrRelative;
			if (!FullPath.Contains(TEXT(".")))
			{
				int32 LastSlash = INDEX_NONE;
				const FString AssetName = FullPath.FindLastChar(TEXT('/'), LastSlash)
					? FullPath.Mid(LastSlash + 1)
					: FullPath;
				FullPath += TEXT(".");
				FullPath += AssetName;
			}
			return EscapeUIv2::LoadTexture(*FullPath);
		}
		return EscapeUIv2::LoadTexture(EscapeUIv2::Textures::BtnPrimaryNormal);
	}
}

FSlateBrush InventoryWidgetStyle::TextureBrush(const FString& AssetPathOrRelative, const FLinearColor& Tint)
{
	return EscapeUIv2::MakeImageBrush2x(LoadInventoryV2Texture(AssetPathOrRelative), Tint);
}

FButtonStyle InventoryWidgetStyle::ActionStyle(const FString& Action)
{
	return EscapeUIv2::MakePrimaryButtonStyle();
}

FButtonStyle InventoryWidgetStyle::CategoryStyle(const FString& Category, bool bSelected)
{
	return EscapeUIv2::MakeTabButtonStyle(bSelected);
}

void InventoryWidgetStyle::ApplySurfaceStyle(UButton* Button)
{
	if (!Button)
	{
		return;
	}
	Button->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
}

void InventoryWidgetStyle::ApplyTextStyle(UTextBlock* Text, int32 FontSize, bool bBodyText)
{
	if (!Text)
	{
		return;
	}
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = FontSize;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(bBodyText ? EscapeUIv2::BodyIvory() : EscapeUIv2::TitleGold()));
	Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Text->SetShadowColorAndOpacity(EscapeUIv2::TextShadow());
	Text->SetVisibility(ESlateVisibility::HitTestInvisible);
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

	const FSlateNoResource NoBrush;
	FScrollBoxStyle ScrollStyle = ScrollBox->GetWidgetStyle();
	ScrollStyle.SetBarThickness(6.0f);
	ScrollStyle.TopShadowBrush = NoBrush;
	ScrollStyle.BottomShadowBrush = NoBrush;
	ScrollStyle.LeftShadowBrush = NoBrush;
	ScrollStyle.RightShadowBrush = NoBrush;
	ScrollBox->SetWidgetStyle(ScrollStyle);

	FScrollBarStyle BarStyle;
	BarStyle.SetThickness(6.0f);
	BarStyle.VerticalBackgroundImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ScrollTrack), 0.f, 12.f, 0.f, 12.f);
	BarStyle.HorizontalBackgroundImage = NoBrush;
	BarStyle.VerticalTopSlotImage = NoBrush;
	BarStyle.VerticalBottomSlotImage = NoBrush;
	BarStyle.HorizontalTopSlotImage = NoBrush;
	BarStyle.HorizontalBottomSlotImage = NoBrush;
	BarStyle.NormalThumbImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ScrollThumbNormal), 0.f, 12.f, 0.f, 12.f);
	BarStyle.HoveredThumbImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ScrollThumbHover), 0.f, 12.f, 0.f, 12.f);
	BarStyle.DraggedThumbImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::ScrollThumbHover), 0.f, 12.f, 0.f, 12.f,
		EscapeUIv2::BorderBrightTip());
	ScrollBox->SetWidgetBarStyle(BarStyle);
}

void InventoryWidgetStyle::ApplyCapacityProgressBarStyle(UProgressBar* ProgressBar)
{
	if (!ProgressBar)
	{
		return;
	}
	FProgressBarStyle Style = ProgressBar->GetWidgetStyle();
	Style.BackgroundImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::CapacityTrack), 18.f, 0.f, 18.f, 0.f);
	Style.FillImage = EscapeUIv2::MakeNineSliceBrush2x(
		EscapeUIv2::LoadTexture(EscapeUIv2::Textures::CapacityFill), 12.f, 0.f, 12.f, 0.f);
	ProgressBar->SetWidgetStyle(Style);
	ProgressBar->SetFillColorAndOpacity(FLinearColor::White);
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
