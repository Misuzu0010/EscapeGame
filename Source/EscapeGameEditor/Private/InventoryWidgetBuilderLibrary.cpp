#include "InventoryWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/InventoryWidgetStyle.h"
#include "Inventory/UI/ItemToolTipWidget.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/EscapeUIStyleTokens.h"
#include "WidgetBlueprint.h"

namespace InventoryWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Inventory");
	const TCHAR* ContextLabel = TEXT("inventory");

	constexpr float ReferenceWidth = 1920.0f;
	constexpr float ReferenceHeight = 1080.0f;
	constexpr float SlotSize = 96.0f;

	struct FInventoryTextures
	{
		UTexture2D* MainPanel = nullptr;
		UTexture2D* InsetPanel = nullptr;
		UTexture2D* TooltipFrame = nullptr;
		UTexture2D* SlotNormal = nullptr;
		UTexture2D* RarityCommon = nullptr;
		UTexture2D* KeyBadge = nullptr;
		UTexture2D* MarkStar = nullptr;
		UTexture2D* InputSearch = nullptr;
		UTexture2D* IconSearch = nullptr;
		UTexture2D* Dropdown = nullptr;
		UTexture2D* ChevronDown = nullptr;
		UTexture2D* Divider = nullptr;
		UTexture2D* CatIcons[5] = {};
	};

	bool LoadRequiredTextures(FInventoryTextures& OutTextures, FString& OutError)
	{
		OutTextures.MainPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelMain, OutError, ContextLabel);
		OutTextures.InsetPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelInset, OutError, ContextLabel);
		OutTextures.TooltipFrame = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::TooltipFrame, OutError, ContextLabel);
		OutTextures.SlotNormal = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::SlotNormal, OutError, ContextLabel);
		OutTextures.RarityCommon = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::RarityCommon, OutError, ContextLabel);
		OutTextures.KeyBadge = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::SlotKeyBadge, OutError, ContextLabel);
		OutTextures.MarkStar = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::IconMarkStar, OutError, ContextLabel);
		OutTextures.InputSearch = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::InputSearch, OutError, ContextLabel);
		OutTextures.IconSearch = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Icons/T_Menu_Icon_Search.T_Menu_Icon_Search"), OutError, ContextLabel);
		OutTextures.Dropdown = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::Dropdown, OutError, ContextLabel);
		OutTextures.ChevronDown = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::ChevronDown, OutError, ContextLabel);
		OutTextures.Divider = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::DividerCrescent, OutError, ContextLabel);

		const TCHAR* CatPaths[5] = {
			TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Equipment.T_Cat_Icon_Equipment"),
			TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Consumable.T_Cat_Icon_Consumable"),
			TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Tool.T_Cat_Icon_Tool"),
			TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Quest.T_Cat_Icon_Quest"),
			TEXT("/Game/UI/UI_v2/Menus/Icons/T_Cat_Icon_Misc.T_Cat_Icon_Misc")
		};
		for (int32 i = 0; i < 5; ++i)
		{
			OutTextures.CatIcons[i] = EscapeWidgetBuilderUtils::LoadRequiredTexture(CatPaths[i], OutError, ContextLabel);
			if (!OutTextures.CatIcons[i])
			{
				return false;
			}
		}

		return OutTextures.MainPanel
			&& OutTextures.InsetPanel
			&& OutTextures.TooltipFrame
			&& OutTextures.SlotNormal
			&& OutTextures.RarityCommon
			&& OutTextures.KeyBadge
			&& OutTextures.MarkStar
			&& OutTextures.InputSearch
			&& OutTextures.IconSearch
			&& OutTextures.Dropdown
			&& OutTextures.ChevronDown
			&& OutTextures.Divider;
	}

	bool BuildTooltipTree(
		UWidgetBlueprint* Blueprint,
		const FInventoryTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_ItemToolTip.");
			return false;
		}

		USizeBox* RootBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ItemToolTip"));
		RootBox->SetMinDesiredWidth(260.0f);
		RootBox->SetMaxDesiredWidth(380.0f);
		WidgetTree->RootWidget = RootBox;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_ItemToolTip"));
		RootBox->SetContent(Overlay);

		UImage* BgImage = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_TooltipBg"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.TooltipFrame, 48.f, 48.f, 48.f, 48.f));
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(BgImage));

		UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox_TooltipContent"));
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(Content), FMargin(20.0f, 16.0f, 20.0f, 16.0f));

		UTextBlock* NameText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("NameText"), FText::FromString(TEXT("物品名称")), 18,
			EscapeUIv2::TitleGold(), ETextJustify::Left, false, true);
		Content->AddChildToVerticalBox(NameText);

		UTextBlock* TypeText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("TypeText"), FText::FromString(TEXT("消耗品")), 13,
			EscapeUIv2::SubheadStone(), ETextJustify::Left, false, true);
		if (UVerticalBoxSlot* TypeSlot = Content->AddChildToVerticalBox(TypeText))
		{
			TypeSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 6.0f));
		}

		USizeBox* DivBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_TooltipDivider"));
		DivBox->SetHeightOverride(10.0f);
		DivBox->SetContent(EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_TooltipDivider"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)));
		if (UVerticalBoxSlot* DivSlot = Content->AddChildToVerticalBox(DivBox))
		{
			DivSlot->SetHorizontalAlignment(HAlign_Fill);
			DivSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}

		UTextBlock* DescText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("DescriptionText"), FText::FromString(TEXT("物品说明……")), 14,
			EscapeUIv2::BodyIvory(), ETextJustify::Left, true, true);
		Content->AddChildToVerticalBox(DescText);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildSlotTree(
		UWidgetBlueprint* Blueprint,
		const FInventoryTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_InventorySlot.");
			return false;
		}

		USizeBox* RootSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_InventorySlot"));
		RootSize->SetWidthOverride(SlotSize);
		RootSize->SetHeightOverride(SlotSize);
		WidgetTree->RootWidget = RootSize;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_InventorySlot"));
		Overlay->bIsVariable = true;
		RootSize->SetContent(Overlay);

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SlotButton"));
		SlotButton->bIsVariable = true;
		SlotButton->SetStyle(EscapeUIv2::MakeSlotButtonStyle(false));
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(SlotButton));

		UImage* RarityFrame = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_RarityFrame"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.RarityCommon),
			true);
		RarityFrame->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(RarityFrame));

		UImage* IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		IconImage->bIsVariable = true;
		IconImage->SetVisibility(ESlateVisibility::Hidden);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(IconImage), FMargin(12.0f));

		// 右上玩家收藏星标
		USizeBox* MarkBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_MarkStar"));
		MarkBox->SetWidthOverride(16.0f);
		MarkBox->SetHeightOverride(16.0f);
		UImage* MarkStar = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_MarkStar"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.MarkStar),
			true);
		MarkStar->SetVisibility(ESlateVisibility::Collapsed);
		MarkBox->SetContent(MarkStar);
		if (UOverlaySlot* MarkSlot = Overlay->AddChildToOverlay(MarkBox))
		{
			MarkSlot->SetHorizontalAlignment(HAlign_Right);
			MarkSlot->SetVerticalAlignment(VAlign_Top);
			MarkSlot->SetPadding(FMargin(0.0f, 6.0f, 6.0f, 0.0f));
		}

		// 左下快捷栏键位铭牌（1..5，避让顶部斜角与右下堆叠数）
		USizeBox* BadgeSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("KeyBadgeContainer"));
		BadgeSize->bIsVariable = true;
		BadgeSize->SetWidthOverride(24.0f);
		BadgeSize->SetHeightOverride(18.0f);
		BadgeSize->SetVisibility(ESlateVisibility::Collapsed);

		UOverlay* BadgeOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_KeyBadge"));
		BadgeSize->SetContent(BadgeOverlay);

		UImage* BadgeBg = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_KeyBadgeBg"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.KeyBadge));
		EscapeWidgetBuilderUtils::FillOverlaySlot(BadgeOverlay->AddChildToOverlay(BadgeBg));

		UTextBlock* KeyBadgeText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("KeyBadgeText"), FText::FromString(TEXT("1")), 12,
			EscapeUIv2::TitleGold(), ETextJustify::Center, false, true);
		if (UOverlaySlot* KeyTextSlot = BadgeOverlay->AddChildToOverlay(KeyBadgeText))
		{
			KeyTextSlot->SetHorizontalAlignment(HAlign_Center);
			KeyTextSlot->SetVerticalAlignment(VAlign_Center);
		}

		if (UOverlaySlot* BadgeSlot = Overlay->AddChildToOverlay(BadgeSize))
		{
			BadgeSlot->SetHorizontalAlignment(HAlign_Left);
			BadgeSlot->SetVerticalAlignment(VAlign_Bottom);
			BadgeSlot->SetPadding(FMargin(5.0f, 0.0f, 0.0f, 5.0f));
		}

		// 右下堆叠数量文本
		UTextBlock* CountText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("CountText"), FText::FromString(TEXT("1")), 14,
			EscapeUIv2::BodyIvory(), ETextJustify::Right, false, true);
		CountText->SetVisibility(ESlateVisibility::Hidden);
		if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(CountText))
		{
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Bottom);
			CountSlot->SetPadding(FMargin(0.0f, 0.0f, 7.0f, 4.0f));
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildHotbarTree(UWidgetBlueprint* Blueprint, FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_HotBar.");
			return false;
		}

		USizeBox* RootSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HotbarRootSizeBox"));
		RootSize->SetWidthOverride(SlotSize * 5.0f + 32.0f);
		RootSize->SetHeightOverride(SlotSize);
		WidgetTree->RootWidget = RootSize;

		UHorizontalBox* HotbarGrid = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HotbarGrid"));
		HotbarGrid->bIsVariable = true;
		RootSize->SetContent(HotbarGrid);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildMenuTree(
		UWidgetBlueprint* Blueprint,
		const FInventoryTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_InventoryMenu.");
			return false;
		}

		USafeZone* SafeZone = WidgetTree->ConstructWidget<USafeZone>(USafeZone::StaticClass(), TEXT("SafeZone_Root"));
		WidgetTree->RootWidget = SafeZone;

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		SafeZone->SetContent(RootCanvas);

		UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Backdrop->SetBrush(FSlateColorBrush(EscapeUIv2::HudSmoke(0.82f)));
		EscapeWidgetBuilderUtils::AddFillToCanvas(RootCanvas, Backdrop, 0);

		UScaleBox* FrameScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FrameScaleBox"));
		FrameScaleBox->SetStretch(EStretch::ScaleToFit);
		FrameScaleBox->SetStretchDirection(EStretchDirection::Both);
		EscapeWidgetBuilderUtils::AddFillToCanvas(RootCanvas, FrameScaleBox, 1);

		USizeBox* FrameDesignSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FrameDesignSizeBox"));
		FrameDesignSizeBox->SetWidthOverride(ReferenceWidth);
		FrameDesignSizeBox->SetHeightOverride(ReferenceHeight);
		FrameScaleBox->SetContent(FrameDesignSizeBox);
		if (UScaleBoxSlot* ScaleSlot = Cast<UScaleBoxSlot>(FrameScaleBox->GetContentSlot()))
		{
			ScaleSlot->SetHorizontalAlignment(HAlign_Center);
			ScaleSlot->SetVerticalAlignment(VAlign_Center);
		}

		UCanvasPanel* FrameCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FrameCanvas"));
		FrameCanvas->bIsVariable = true;
		FrameDesignSizeBox->SetContent(FrameCanvas);

		const FVector2D PanelOrigin(140.0f, 80.0f);
		const FVector2D PanelSize(1640.0f, 920.0f);

		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, FrameCanvas, TEXT("Image_PanelMain"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.MainPanel, 92.f, 92.f, 92.f, 92.f),
			PanelOrigin, PanelSize, 1);

		// 统一页眉 + 三页导航页签（按钮名称精准对接 UInventoryMenuWidget::BuildInteractionView）
		UButton* NavAttrBtn = nullptr;
		UButton* NavInvBtn = nullptr;
		UButton* NavQuestBtn = nullptr;
		UButton* CloseBtn = nullptr;
		if (!EscapeWidgetBuilderUtils::BuildUnifiedMenuHeader(
			WidgetTree,
			FrameCanvas,
			PanelOrigin,
			FText::FromString(TEXT("背包")),
			1,
			TEXT("InventoryAttributesButton"),
			TEXT("Button_NavInventoryCurrent"),
			TEXT("InventoryQuestButton"),
			TEXT("Button_CloseMenu"),
			NavAttrBtn,
			NavInvBtn,
			NavQuestBtn,
			CloseBtn,
			OutError))
		{
			return false;
		}

		// ---- 左侧栏（272×766：容量 + 4 筛选下拉框 + 重置筛选 + 操作说明，消除底部空洞） ----
		const FVector2D SidePos = PanelOrigin + FVector2D(44.0f, 112.0f);
		const FVector2D SideSize(272.0f, 766.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, FrameCanvas, TEXT("Image_SidebarInset"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InsetPanel, 52.f, 52.f, 52.f, 52.f),
			SidePos, SideSize, 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("InventoryCapacityLabel"), FText::FromString(TEXT("背包容量")), 13,
				EscapeUIv2::SubheadStone(), ETextJustify::Center, false, false, 60),
			SidePos + FVector2D(26.0f, 28.0f), FVector2D(220.0f, 22.0f), 3);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("InventoryCapacityText"), FText::FromString(TEXT("已用 0 / 30 格")), 18,
				EscapeUIv2::TitleGold(), ETextJustify::Center, false, true),
			SidePos + FVector2D(26.0f, 54.0f), FVector2D(220.0f, 28.0f), 3);

		UProgressBar* CapacityBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("InventoryCapacityBar"));
		CapacityBar->bIsVariable = true;
		InventoryWidgetStyle::ApplyCapacityProgressBarStyle(CapacityBar);
		CapacityBar->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, CapacityBar, SidePos + FVector2D(26.0f, 88.0f), FVector2D(220.0f, 10.0f), 3);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_SidebarDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			SidePos + FVector2D(26.0f, 112.0f), FVector2D(220.0f, 12.0f), 3);

		const TCHAR* FilterCaptions[4] = { TEXT("排序方式"), TEXT("物品类型"), TEXT("堆叠数量"), TEXT("收藏标记") };
		for (int32 i = 0; i < 4; ++i)
		{
			const float BaseY = 138.0f + i * 86.0f;
			EscapeWidgetBuilderUtils::AddToCanvas(
				FrameCanvas,
				EscapeWidgetBuilderUtils::MakeStyledText(
					WidgetTree, *FString::Printf(TEXT("Text_FilterCaption_%d"), i),
					FText::FromString(FilterCaptions[i]), 13, EscapeUIv2::SubheadStone(), ETextJustify::Left, false, false, 40),
				SidePos + FVector2D(26.0f, BaseY), FVector2D(220.0f, 22.0f), 3);

			const FVector2D DropPos = SidePos + FVector2D(26.0f, BaseY + 24.0f);
			const FVector2D DropSize(220.0f, 38.0f);
			EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
				WidgetTree, FrameCanvas, *FString::Printf(TEXT("Image_DropdownBg_%d"), i),
				EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.Dropdown, 20.f, 0.f, 20.f, 0.f),
				DropPos, DropSize, 3);

			EscapeWidgetBuilderUtils::AddToCanvas(
				FrameCanvas,
				EscapeWidgetBuilderUtils::MakeDecorImage(
					WidgetTree, *FString::Printf(TEXT("Image_DropdownChevron_%d"), i),
					EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.ChevronDown)),
				DropPos + FVector2D(DropSize.X - 28.0f, 11.0f), FVector2D(16.0f, 16.0f), 4);

			UComboBoxString* Combo = WidgetTree->ConstructWidget<UComboBoxString>(
				UComboBoxString::StaticClass(),
				*FString::Printf(TEXT("InventoryFilter%d"), i));
			Combo->bIsVariable = true;
PRAGMA_DISABLE_DEPRECATION_WARNINGS
			Combo->ForegroundColor = FSlateColor(EscapeUIv2::BodyIvory());
			Combo->Font.Size = 14;
PRAGMA_ENABLE_DEPRECATION_WARNINGS
			Combo->SetHasDownArrow(false);
			EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, Combo, DropPos, DropSize, 5);
		}

		// 重置筛选按钮置于左侧筛选区下方，释放中央搜索框宽度
		UButton* ResetBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ChooseButton"));
		ResetBtn->bIsVariable = true;
		ResetBtn->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
		UTextBlock* ResetText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_ChooseReset"), FText::FromString(TEXT("重置筛选")), 14,
			EscapeUIv2::TitleGold(), ETextJustify::Center, false, false, 40);
		ResetBtn->SetContent(ResetText);
		if (UButtonSlot* ResetSlot = Cast<UButtonSlot>(ResetText->Slot))
		{
			ResetSlot->SetHorizontalAlignment(HAlign_Center);
			ResetSlot->SetVerticalAlignment(VAlign_Center);
		}
		EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, ResetBtn, SidePos + FVector2D(26.0f, 492.0f), FVector2D(220.0f, 42.0f), 4);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_SidebarLegendDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			SidePos + FVector2D(26.0f, 560.0f), FVector2D(220.0f, 10.0f), 3);

		UTextBlock* LegendText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_SidebarLegend"),
			FText::FromString(TEXT("左键  选中查看详情\n右键 / 双击  使用或装备\n拖拽  交换或合并槽位\n再点当前分类  显示全部")),
			13, EscapeUIv2::SubheadStone(), ETextJustify::Left, true);
		LegendText->SetLineHeightPercentage(1.45f);
		EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, LegendText, SidePos + FVector2D(26.0f, 588.0f), FVector2D(220.0f, 140.0f), 3);

		// ---- 中央顶栏（756px 宽：5 分类页签 494px + 14px 间距 + 宽裕搜索框 248px） ----
		const FName CategoryNames[5] = {
			TEXT("FooterEquipmentButton"), TEXT("PotionButton"),
			TEXT("ImproveStuffButton"), TEXT("MissionItemButton"), TEXT("RareItemButton")
		};
		const TCHAR* CategoryLabels[5] = { TEXT("装备"), TEXT("消耗品"), TEXT("工具"), TEXT("任务"), TEXT("全部") };
		for (int32 i = 0; i < 5; ++i)
		{
			UButton* CatBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), CategoryNames[i]);
			CatBtn->bIsVariable = true;
			CatBtn->SetStyle(EscapeUIv2::MakeTabButtonStyle(i == 4));

			UHorizontalBox* CatRow = WidgetTree->ConstructWidget<UHorizontalBox>(
				UHorizontalBox::StaticClass(), *FString::Printf(TEXT("HBox_Cat_%d"), i));
			CatRow->SetVisibility(ESlateVisibility::HitTestInvisible);

			USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(
				USizeBox::StaticClass(), *FString::Printf(TEXT("SizeBox_CatIcon_%d"), i));
			IconBox->SetWidthOverride(18.0f);
			IconBox->SetHeightOverride(18.0f);
			IconBox->SetContent(EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, *FString::Printf(TEXT("Image_CatIcon_%d"), i),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.CatIcons[i], EscapeUIv2::TitleGold())));
			if (UHorizontalBoxSlot* IconSlot = CatRow->AddChildToHorizontalBox(IconBox))
			{
				IconSlot->SetVerticalAlignment(VAlign_Center);
				IconSlot->SetPadding(FMargin(0.0f, 0.0f, 5.0f, 0.0f));
			}

			UTextBlock* CatText = EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, *FString::Printf(TEXT("Text_CatLabel_%d"), i),
				FText::FromString(CategoryLabels[i]), 14, EscapeUIv2::BodyIvory(), ETextJustify::Center);
			if (UHorizontalBoxSlot* TextSlot = CatRow->AddChildToHorizontalBox(CatText))
			{
				TextSlot->SetVerticalAlignment(VAlign_Center);
			}

			CatBtn->SetContent(CatRow);
			if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(CatRow->Slot))
			{
				BtnSlot->SetHorizontalAlignment(HAlign_Center);
				BtnSlot->SetVerticalAlignment(VAlign_Center);
			}

			EscapeWidgetBuilderUtils::AddToCanvas(
				FrameCanvas, CatBtn, PanelOrigin + FVector2D(340.0f + i * 100.0f, 112.0f), FVector2D(94.0f, 44.0f), 4);
		}

		// 搜索框背景 + 放大镜 + 真实输入框（248px 宽，彻底消除提示词截断）
		const FVector2D SearchPos = PanelOrigin + FVector2D(848.0f, 112.0f);
		const FVector2D SearchSize(248.0f, 44.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, FrameCanvas, TEXT("Image_SearchBg"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InputSearch, 20.f, 0.f, 20.f, 0.f),
			SearchPos, SearchSize, 3);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_SearchIcon"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.IconSearch, EscapeUIv2::SubheadStone())),
			SearchPos + FVector2D(12.0f, 13.0f), FVector2D(18.0f, 18.0f), 4);

		UEditableTextBox* SearchInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("InventorySearchInput"));
		SearchInput->bIsVariable = true;
		{
			FEditableTextBoxStyle SearchStyle = SearchInput->GetWidgetStyle();
			FSlateBrush Transparent;
			Transparent.DrawAs = ESlateBrushDrawType::NoDrawType;
			SearchStyle.BackgroundImageNormal = Transparent;
			SearchStyle.BackgroundImageHovered = Transparent;
			SearchStyle.BackgroundImageFocused = Transparent;
			SearchStyle.BackgroundImageReadOnly = Transparent;
			SearchStyle.ForegroundColor = FSlateColor(EscapeUIv2::BodyIvory());
			SearchStyle.TextStyle.Font.Size = 14;
			SearchInput->SetWidgetStyle(SearchStyle);
			SearchInput->SetHintText(FText::FromString(TEXT("搜索物品名称或描述")));
		}
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, SearchInput, SearchPos + FVector2D(34.0f, 5.0f), FVector2D(206.0f, 34.0f), 5);

		// ---- 中央物品网格区（756×602：严格对称 6列×5行 = 30格 × 96px，33px 等高上下留白） ----
		const FVector2D GridAreaPos = PanelOrigin + FVector2D(340.0f, 172.0f);
		const FVector2D GridAreaSize(756.0f, 602.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, FrameCanvas, TEXT("Image_ItemGridInset"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InsetPanel, 52.f, 52.f, 52.f, 52.f),
			GridAreaPos, GridAreaSize, 2);

		UScrollBox* GridScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryGridScroll"));
		GridScroll->bIsVariable = true;
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(GridScroll);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, GridScroll, GridAreaPos + FVector2D(44.0f, 33.0f), FVector2D(676.0f, 540.0f), 3);

		UWrapBox* ItemGrid = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), TEXT("ItemGrid"));
		ItemGrid->bIsVariable = true;
		ItemGrid->SetInnerSlotPadding(FVector2D(16.0f, 14.0f));
		ItemGrid->SetExplicitWrapSize(true);
		ItemGrid->SetWrapSize(668.0f);
		if (UScrollBoxSlot* GridSlot = Cast<UScrollBoxSlot>(GridScroll->AddChild(ItemGrid)))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Fill);
			GridSlot->SetVerticalAlignment(VAlign_Top);
		}

		UTextBlock* EmptyText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("InventoryEmptyText"), FText::FromString(TEXT("背包还是空的")), 19,
			EscapeUIv2::SubheadStone(), ETextJustify::Center, true, true);
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, EmptyText, GridAreaPos + FVector2D(80.0f, 250.0f), FVector2D(GridAreaSize.X - 160.0f, 90.0f), 4);

		UTextBlock* StatusText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("InventoryStatusText"),
			FText::FromString(TEXT("单击查看 · 右键/双击使用或装备 · 拖拽交换")), 14,
			EscapeUIv2::SubheadStone(), ETextJustify::Left, false, true);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, StatusText, PanelOrigin + FVector2D(344.0f, 786.0f), FVector2D(748.0f, 24.0f), 4);

		// ---- 底部 5 个操作按钮（与左右内嵌栏底边 Y=878 像素级齐平） ----
		const FName ActionNames[5] = {
			TEXT("FooterSortButton"), TEXT("FooterSplitButton"),
			TEXT("FooterDiscardButton"), TEXT("FooterMarkButton"), TEXT("FooterCloseButton")
		};
		const TCHAR* ActionLabels[5] = { TEXT("排序"), TEXT("拆分"), TEXT("丢弃"), TEXT("标记"), TEXT("关闭") };
		for (int32 i = 0; i < 5; ++i)
		{
			UButton* ActBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ActionNames[i]);
			ActBtn->bIsVariable = true;
			ActBtn->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
			UTextBlock* ActText = EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, *FString::Printf(TEXT("Text_Footer_%d"), i),
				FText::FromString(ActionLabels[i]), 16, EscapeUIv2::TitleGold(), ETextJustify::Center, false, false, 40);
			ActBtn->SetContent(ActText);
			if (UButtonSlot* ActSlot = Cast<UButtonSlot>(ActText->Slot))
			{
				ActSlot->SetHorizontalAlignment(HAlign_Center);
				ActSlot->SetVerticalAlignment(VAlign_Center);
			}
			EscapeWidgetBuilderUtils::AddToCanvas(
				FrameCanvas, ActBtn, PanelOrigin + FVector2D(340.0f + i * 153.5f, 832.0f), FVector2D(142.0f, 46.0f), 4);
		}

		// ---- 右侧详情面板（476×766 宽裕阅读栏 + 居中克制 240×46 主按钮） ----
		const FVector2D DetailPos = PanelOrigin + FVector2D(1120.0f, 112.0f);
		const FVector2D DetailSize(476.0f, 766.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, FrameCanvas, TEXT("Image_DetailInset"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InsetPanel, 52.f, 52.f, 52.f, 52.f),
			DetailPos, DetailSize, 2);

		// 图标展示槽底
		const FVector2D IconWellPos = DetailPos + FVector2D(158.0f, 34.0f);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_DetailIconWell"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.SlotNormal)),
			IconWellPos, FVector2D(160.0f, 160.0f), 3);

		UScaleBox* IconScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("InventoryDetailIconScale"));
		IconScale->SetStretch(EStretch::ScaleToFit);
		IconScale->SetVisibility(ESlateVisibility::HitTestInvisible);
		UImage* DetailIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("InventoryDetailIcon"));
		DetailIcon->bIsVariable = true;
		DetailIcon->SetVisibility(ESlateVisibility::Hidden);
		IconScale->SetContent(DetailIcon);
		EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, IconScale, IconWellPos + FVector2D(18.0f, 18.0f), FVector2D(124.0f, 124.0f), 4);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("InventoryDetailName"), FText::FromString(TEXT("物品详情")), 22,
				EscapeUIv2::TitleGold(), ETextJustify::Center, false, true, 40),
			DetailPos + FVector2D(32.0f, 212.0f), FVector2D(412.0f, 34.0f), 4);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("InventoryDetailMeta"), FText::GetEmpty(), 14,
				EscapeUIv2::SubheadStone(), ETextJustify::Center, false, true),
			DetailPos + FVector2D(32.0f, 250.0f), FVector2D(412.0f, 24.0f), 4);

		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_DetailDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			DetailPos + FVector2D(32.0f, 286.0f), FVector2D(412.0f, 12.0f), 4);

		UScrollBox* DescScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("InventoryDescriptionScroll"));
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(DescScroll);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, DescScroll, DetailPos + FVector2D(32.0f, 312.0f), FVector2D(412.0f, 356.0f), 4);

		UTextBlock* DescriptionText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Description"), FText::FromString(TEXT("点击一个物品查看说明。")), 15,
			EscapeUIv2::BodyIvory(), ETextJustify::Left, true, true);
		DescriptionText->SetLineHeightPercentage(1.5f);
		if (UScrollBoxSlot* DescSlot = Cast<UScrollBoxSlot>(DescScroll->AddChild(DescriptionText)))
		{
			DescSlot->SetHorizontalAlignment(HAlign_Fill);
			DescSlot->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
		}

		UButton* UseBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("InventoryUseButton"));
		UseBtn->bIsVariable = true;
		UseBtn->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
		UTextBlock* UseLabel = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_UseItem"), FText::FromString(TEXT("使用物品")), 17,
			EscapeUIv2::TitleGold(), ETextJustify::Center, false, false, 40);
		UseBtn->SetContent(UseLabel);
		if (UButtonSlot* UseSlot = Cast<UButtonSlot>(UseLabel->Slot))
		{
			UseSlot->SetHorizontalAlignment(HAlign_Center);
			UseSlot->SetVerticalAlignment(VAlign_Center);
		}
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas, UseBtn, DetailPos + FVector2D(118.0f, 688.0f), FVector2D(240.0f, 46.0f), 4);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UInventoryWidgetBuilderLibrary::EnsureInventoryFullBackground()
{
	return EscapeUIv2::LoadTexture(EscapeUIv2::Textures::PanelMain) != nullptr;
}

bool UInventoryWidgetBuilderLibrary::BuildInventoryWidgets()
{
	FString Error;
	const bool bSucceeded = BuildInventoryWidgetsAtPath(InventoryWidgetBuilder::DefaultAssetDirectory, Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Inventory UI build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory, InventoryWidgetBuilder::ContextLabel, OutError))
	{
		return false;
	}

	InventoryWidgetBuilder::FInventoryTextures Textures;
	if (!InventoryWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	// 预检全部目标资产路径类型，存在不兼容对象时直接报错不覆盖任何资产。
	if (!EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(AssetDirectory, TEXT("WBP_ItemToolTip"), UItemToolTipWidget::StaticClass(), OutError, InventoryWidgetBuilder::ContextLabel)
		|| !EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(AssetDirectory, TEXT("WBP_InventorySlot"), UInventorySlotWidget::StaticClass(), OutError, InventoryWidgetBuilder::ContextLabel)
		|| !EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(AssetDirectory, TEXT("WBP_HotBar"), UInventoryHotbarWidget::StaticClass(), OutError, InventoryWidgetBuilder::ContextLabel)
		|| !EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(AssetDirectory, TEXT("WBP_InventoryMenu"), UInventoryMenuWidget::StaticClass(), OutError, InventoryWidgetBuilder::ContextLabel))
	{
		return false;
	}

	FClassProperty* SlotTooltipClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventorySlotWidget::StaticClass(), TEXT("TooltipClass"), OutError);
	FClassProperty* MenuSlotWidgetClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventoryMenuWidget::StaticClass(), TEXT("SlotWidgetClass"), OutError);
	FClassProperty* HotbarSlotWidgetClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventoryHotbarWidget::StaticClass(), TEXT("SlotWidgetClass"), OutError);
	if (!SlotTooltipClassProperty || !MenuSlotWidgetClassProperty || !HotbarSlotWidgetClassProperty)
	{
		return false;
	}

	UWidgetBlueprint* TooltipBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_ItemToolTip"), UItemToolTipWidget::StaticClass(), OutError);
	UWidgetBlueprint* SlotBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_InventorySlot"), UInventorySlotWidget::StaticClass(), OutError);
	UWidgetBlueprint* HotbarBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_HotBar"), UInventoryHotbarWidget::StaticClass(), OutError);
	UWidgetBlueprint* MenuBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_InventoryMenu"), UInventoryMenuWidget::StaticClass(), OutError);
	if (!TooltipBlueprint || !SlotBlueprint || !HotbarBlueprint || !MenuBlueprint)
	{
		return false;
	}

	if (!InventoryWidgetBuilder::BuildTooltipTree(TooltipBlueprint, Textures, OutError)
		|| !InventoryWidgetBuilder::BuildSlotTree(SlotBlueprint, Textures, OutError)
		|| !InventoryWidgetBuilder::BuildHotbarTree(HotbarBlueprint, OutError)
		|| !InventoryWidgetBuilder::BuildMenuTree(MenuBlueprint, Textures, OutError))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(TooltipBlueprint, TEXT("WBP_ItemToolTip"), OutError, UItemToolTipWidget::StaticClass())
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(SlotBlueprint, TEXT("WBP_InventorySlot"), OutError, UInventorySlotWidget::StaticClass())
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(HotbarBlueprint, TEXT("WBP_HotBar"), OutError, UInventoryHotbarWidget::StaticClass())
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(MenuBlueprint, TEXT("WBP_InventoryMenu"), OutError, UInventoryMenuWidget::StaticClass()))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::SetWidgetClassProperty(SlotBlueprint, SlotTooltipClassProperty, TooltipBlueprint->GeneratedClass, TEXT("TooltipClass"), OutError)
		|| !EscapeWidgetBuilderUtils::SetWidgetClassProperty(MenuBlueprint, MenuSlotWidgetClassProperty, SlotBlueprint->GeneratedClass, TEXT("SlotWidgetClass"), OutError)
		|| !EscapeWidgetBuilderUtils::SetWidgetClassProperty(HotbarBlueprint, HotbarSlotWidgetClassProperty, SlotBlueprint->GeneratedClass, TEXT("SlotWidgetClass"), OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ TooltipBlueprint, SlotBlueprint, HotbarBlueprint, MenuBlueprint },
		AssetDirectory,
		InventoryWidgetBuilder::ContextLabel,
		OutError);
}
