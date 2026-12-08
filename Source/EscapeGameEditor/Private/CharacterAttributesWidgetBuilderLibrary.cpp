#include "CharacterAttributesWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/CharacterAttributeRowWidget.h"
#include "UI/CharacterAttributesMenuWidget.h"
#include "UI/CharacterEquipmentSlotWidget.h"
#include "UI/EscapeUIStyleTokens.h"
#include "WidgetBlueprint.h"

namespace CharacterAttributesWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Attributes");
	const TCHAR* ContextLabel = TEXT("CharacterAttributes");

	constexpr float ReferenceWidth = 1920.0f;
	constexpr float ReferenceHeight = 1080.0f;

	struct FCharacterAttributesTextures
	{
		UTexture2D* MainPanel = nullptr;
		UTexture2D* InsetPanel = nullptr;
		UTexture2D* Divider = nullptr;
		UTexture2D* PortraitAura = nullptr;
		UTexture2D* YunoPortrait = nullptr;
		UTexture2D* StatRowBg = nullptr;
		UTexture2D* CombatPowerBanner = nullptr;
		UTexture2D* LockedOverlay = nullptr;
		UTexture2D* RarityCommon = nullptr;
		UTexture2D* SlotSelected = nullptr;

		UTexture2D* Helmet = nullptr;
		UTexture2D* MainWeapon = nullptr;
		UTexture2D* Chest = nullptr;
		UTexture2D* Gloves = nullptr;
		UTexture2D* Legs = nullptr;
		UTexture2D* Offhand = nullptr;
		UTexture2D* Amulet = nullptr;
		UTexture2D* RelicBelt = nullptr;
		UTexture2D* Boots = nullptr;
		UTexture2D* RingLeft = nullptr;
		UTexture2D* RingRight = nullptr;
	};

	bool LoadRequiredTextures(FCharacterAttributesTextures& OutTextures, FString& OutError)
	{
		OutTextures.MainPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelMain, OutError, ContextLabel);
		OutTextures.InsetPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelInset, OutError, ContextLabel);
		OutTextures.Divider = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::DividerCrescent, OutError, ContextLabel);
		OutTextures.PortraitAura = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_Char_Portrait_AuraFrame.T_Char_Portrait_AuraFrame"), OutError, ContextLabel);
		OutTextures.YunoPortrait = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Portraits/T_Portrait_Yuno_Bust.T_Portrait_Yuno_Bust"), OutError, ContextLabel);
		OutTextures.StatRowBg = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_Char_StatRow_Bg_9Slice.T_Char_StatRow_Bg_9Slice"), OutError, ContextLabel);
		OutTextures.CombatPowerBanner = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_Char_CombatPower_Banner.T_Char_CombatPower_Banner"), OutError, ContextLabel);
		OutTextures.LockedOverlay = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_Char_EqSlot_LockedOverlay.T_Char_EqSlot_LockedOverlay"), OutError, ContextLabel);
		OutTextures.RarityCommon = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::RarityCommon, OutError, ContextLabel);
		OutTextures.SlotSelected = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::SlotSelected, OutError, ContextLabel);

		OutTextures.Helmet = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Helmet.T_EqSlot_Icon_Helmet"), OutError, ContextLabel);
		OutTextures.MainWeapon = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_MainWeapon.T_EqSlot_Icon_MainWeapon"), OutError, ContextLabel);
		OutTextures.Chest = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Chest.T_EqSlot_Icon_Chest"), OutError, ContextLabel);
		OutTextures.Gloves = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Gloves.T_EqSlot_Icon_Gloves"), OutError, ContextLabel);
		OutTextures.Legs = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Legs.T_EqSlot_Icon_Legs"), OutError, ContextLabel);
		OutTextures.Offhand = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Offhand.T_EqSlot_Icon_Offhand"), OutError, ContextLabel);
		OutTextures.Amulet = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Amulet.T_EqSlot_Icon_Amulet"), OutError, ContextLabel);
		OutTextures.RelicBelt = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_RelicBelt.T_EqSlot_Icon_RelicBelt"), OutError, ContextLabel);
		OutTextures.Boots = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_Boots.T_EqSlot_Icon_Boots"), OutError, ContextLabel);
		OutTextures.RingLeft = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_RingLeft.T_EqSlot_Icon_RingLeft"), OutError, ContextLabel);
		OutTextures.RingRight = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/Menus/Character/T_EqSlot_Icon_RingRight.T_EqSlot_Icon_RingRight"), OutError, ContextLabel);

		return OutTextures.MainPanel
			&& OutTextures.InsetPanel
			&& OutTextures.Divider
			&& OutTextures.PortraitAura
			&& OutTextures.YunoPortrait
			&& OutTextures.StatRowBg
			&& OutTextures.CombatPowerBanner
			&& OutTextures.LockedOverlay
			&& OutTextures.RarityCommon
			&& OutTextures.SlotSelected
			&& OutTextures.Helmet
			&& OutTextures.MainWeapon
			&& OutTextures.Chest
			&& OutTextures.Gloves
			&& OutTextures.Legs
			&& OutTextures.Offhand
			&& OutTextures.Amulet
			&& OutTextures.RelicBelt
			&& OutTextures.Boots
			&& OutTextures.RingLeft
			&& OutTextures.RingRight;
	}

	bool BuildEquipmentSlotTree(
		UWidgetBlueprint* Blueprint,
		const FCharacterAttributesTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_EquipmentSlot.");
			return false;
		}

		USizeBox* RootSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_EquipmentSlotRoot"));
		RootSize->SetWidthOverride(86.0f);
		RootSize->SetHeightOverride(86.0f);
		WidgetTree->RootWidget = RootSize;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_EquipmentSlot"));
		RootSize->SetContent(Overlay);

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_Slot"));
		SlotButton->bIsVariable = true;
		SlotButton->SetStyle(EscapeUIv2::MakeSlotButtonStyle(false));
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(SlotButton));

		UImage* RarityFrame = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_RarityFrame"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.RarityCommon),
			true);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(RarityFrame));

		USizeBox* PlaceholderBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_SlotPlaceholder"));
		PlaceholderBox->SetWidthOverride(50.0f);
		PlaceholderBox->SetHeightOverride(50.0f);
		UImage* PlaceholderImage = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_SlotTypePlaceholder"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Helmet),
			true);
		PlaceholderImage->SetRenderOpacity(0.85f);
		PlaceholderBox->SetContent(PlaceholderImage);
		if (UOverlaySlot* PhSlot = Overlay->AddChildToOverlay(PlaceholderBox))
		{
			PhSlot->SetHorizontalAlignment(HAlign_Center);
			PhSlot->SetVerticalAlignment(VAlign_Center);
		}

		UImage* ItemIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_ItemIcon"));
		ItemIcon->bIsVariable = true;
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(ItemIcon), FMargin(11.0f));

		UImage* LockedOverlay = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_LockedOverlay"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.LockedOverlay),
			true);
		LockedOverlay->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(LockedOverlay));

		UImage* SelectionHighlight = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_SelectionHighlight"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.SlotSelected),
			true);
		SelectionHighlight->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(SelectionHighlight));

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool ConfigureEquipmentSlotDefaults(
		UWidgetBlueprint* Blueprint,
		UTexture2D* DefaultPlaceholder,
		UTexture2D* DefaultRarityFrame,
		FString& OutError)
	{
		UCharacterEquipmentSlotWidget* DefaultObj = Blueprint && Blueprint->GeneratedClass
			? Cast<UCharacterEquipmentSlotWidget>(Blueprint->GeneratedClass->GetDefaultObject())
			: nullptr;
		if (!DefaultObj)
		{
			OutError = TEXT("WBP_EquipmentSlot generated CDO is invalid.");
			return false;
		}
		DefaultObj->Modify();
		DefaultObj->SlotPlaceholderTexture = DefaultPlaceholder;
		DefaultObj->SlotRarityFrameTexture = DefaultRarityFrame;
		Blueprint->MarkPackageDirty();
		return true;
	}

	bool BuildAttributeRowTree(
		UWidgetBlueprint* Blueprint,
		const FCharacterAttributesTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_AttributeRow.");
			return false;
		}

		USizeBox* RootSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_AttributeRowRoot"));
		RootSize->SetWidthOverride(432.0f);
		RootSize->SetHeightOverride(60.0f);
		WidgetTree->RootWidget = RootSize;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_AttributeRow"));
		RootSize->SetContent(Overlay);

		UScaleBox* RowSkinBox = EscapeWidgetBuilderUtils::MakeNineSlice2xBox(
			WidgetTree,
			TEXT("Image_RowSkin"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.StatRowBg, 40.f, 0.f, 60.f, 0.f),
			FVector2D(432.0f, 60.0f),
			true);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(RowSkinBox));

		UHorizontalBox* RowContent = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox_AttributeRow"));
		RowContent->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(RowContent), FMargin(32.0f, 0.0f, 24.0f, 0.0f));

		UTextBlock* NameText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_AttributeName"), FText::FromString(TEXT("属性")), 16,
			EscapeUIv2::BodyIvory(0.90f), ETextJustify::Left, false, true);
		if (UHorizontalBoxSlot* NameSlot = RowContent->AddChildToHorizontalBox(NameText))
		{
			NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			NameSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* ValueText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_AttributeValue"), FText::FromString(TEXT("—")), 20,
			EscapeUIv2::LuminousIvory(), ETextJustify::Right, false, true);
		if (UHorizontalBoxSlot* ValSlot = RowContent->AddChildToHorizontalBox(ValueText))
		{
			ValSlot->SetVerticalAlignment(VAlign_Center);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool ConfigureAttributeRowDefaults(
		UWidgetBlueprint* Blueprint,
		UTexture2D* DefaultSkin,
		const FText& DefaultName,
		const FText& DefaultValue,
		FString& OutError)
	{
		UCharacterAttributeRowWidget* DefaultObj = Blueprint && Blueprint->GeneratedClass
			? Cast<UCharacterAttributeRowWidget>(Blueprint->GeneratedClass->GetDefaultObject())
			: nullptr;
		if (!DefaultObj)
		{
			OutError = TEXT("WBP_AttributeRow generated CDO is invalid.");
			return false;
		}
		DefaultObj->Modify();
		DefaultObj->RowSkinTexture = DefaultSkin;
		DefaultObj->PreviewAttributeName = DefaultName;
		DefaultObj->PreviewAttributeValue = DefaultValue;
		Blueprint->MarkPackageDirty();
		return true;
	}

	bool BuildCharacterAttributesMenuTree(
		UWidgetBlueprint* Blueprint,
		UWidgetBlueprint* EquipmentSlotBlueprint,
		UWidgetBlueprint* AttributeRowBlueprint,
		const FCharacterAttributesTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_CharacterAttributesMenu.");
			return false;
		}

		USafeZone* SafeZone = WidgetTree->ConstructWidget<USafeZone>(USafeZone::StaticClass(), TEXT("SafeZone_Root"));
		WidgetTree->RootWidget = SafeZone;

		UCanvasPanel* ViewportCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_Viewport"));
		SafeZone->SetContent(ViewportCanvas);

		UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Backdrop->SetBrush(FSlateColorBrush(EscapeUIv2::HudSmoke(0.82f)));
		EscapeWidgetBuilderUtils::AddFillToCanvas(ViewportCanvas, Backdrop, 0);

		UScaleBox* ReferenceScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_ReferenceCanvas"));
		ReferenceScale->SetStretch(EStretch::ScaleToFit);
		ReferenceScale->SetStretchDirection(EStretchDirection::Both);
		EscapeWidgetBuilderUtils::AddFillToCanvas(ViewportCanvas, ReferenceScale, 1);

		USizeBox* ReferenceSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ReferenceCanvas"));
		ReferenceSize->SetWidthOverride(ReferenceWidth);
		ReferenceSize->SetHeightOverride(ReferenceHeight);
		ReferenceScale->SetContent(ReferenceSize);

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_Root"));
		ReferenceSize->SetContent(RootCanvas);

		const FVector2D PanelOrigin(140.0f, 80.0f);
		const FVector2D PanelSize(1640.0f, 920.0f);

		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, RootCanvas, TEXT("Image_PanelMain"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.MainPanel, 92.f, 92.f, 92.f, 92.f),
			PanelOrigin, PanelSize, 1);

		// 统一页眉 + 三页导航页签
		UButton* NavAttrBtn = nullptr;
		UButton* NavInvBtn = nullptr;
		UButton* NavQuestBtn = nullptr;
		UButton* CloseBtn = nullptr;
		if (!EscapeWidgetBuilderUtils::BuildUnifiedMenuHeader(
			WidgetTree,
			RootCanvas,
			PanelOrigin,
			FText::FromString(TEXT("角色属性")),
			0,
			TEXT("Button_NavAttributesCurrent"),
			TEXT("Button_NavInventory"),
			TEXT("Button_NavQuest"),
			TEXT("Button_Close"),
			NavAttrBtn,
			NavInvBtn,
			NavQuestBtn,
			CloseBtn,
			OutError))
		{
			return false;
		}

		// ---- 左/中 无冗余内框的开放式角色立绘与 11 装备槽星环区（1032×766） ----
		const FVector2D EquipPos = PanelOrigin + FVector2D(44.0f, 112.0f);
		const FVector2D EquipSize(1032.0f, 766.0f);
		UCanvasPanel* EquipmentArea = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Canvas_EquipmentArea"));
		EquipmentArea->bIsVariable = true;
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, EquipmentArea, EquipPos, EquipSize, 2);

		// 中央星盘背板 + 放大后的尤诺半身立绘（视觉主焦）
		EscapeWidgetBuilderUtils::AddToCanvas(
			EquipmentArea,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_CentralOrnament"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.PortraitAura)),
			FVector2D(256.0f, 52.0f), FVector2D(520.0f, 650.0f), 1);

		UScaleBox* PortraitScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_CharacterPortrait"));
		PortraitScale->SetStretch(EStretch::ScaleToFit);
		PortraitScale->SetVisibility(ESlateVisibility::HitTestInvisible);
		UImage* PortraitImg = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_CharacterPortrait"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.YunoPortrait),
			true);
		PortraitScale->SetContent(PortraitImg);
		EscapeWidgetBuilderUtils::AddToCanvas(EquipmentArea, PortraitScale, FVector2D(276.0f, 98.0f), FVector2D(480.0f, 556.0f), 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			EquipmentArea,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_NameDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			FVector2D(376.0f, 664.0f), FVector2D(280.0f, 12.0f), 3);

		EscapeWidgetBuilderUtils::AddToCanvas(
			EquipmentArea,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("Text_CharacterName"), FText::FromString(TEXT("尤诺")), 22,
				EscapeUIv2::TitleGold(), ETextJustify::Center, false, true, 120),
			FVector2D(366.0f, 682.0f), FVector2D(300.0f, 34.0f), 3);

		// 11 个装备槽镜像对称排布 + 槽位名称微注（与 EscapeEquipmentHelpers::GetSlotWidgetName 严格一致）
		struct FEquipmentSlotLayout
		{
			const TCHAR* Name;
			const TCHAR* Label;
			FVector2D Pos;
			UTexture2D* Placeholder;
		};
		const FVector2D SlotDim(86.0f, 86.0f);
		const TArray<FEquipmentSlotLayout> SlotLayouts = {
			{ TEXT("Slot_Helmet"),     TEXT("头冠"),   FVector2D(473.0f,  12.0f), Textures.Helmet },
			{ TEXT("Slot_MainWeapon"), TEXT("主武器"), FVector2D(112.0f,  86.0f), Textures.MainWeapon },
			{ TEXT("Slot_Chest"),      TEXT("胸甲"),   FVector2D(112.0f, 218.0f), Textures.Chest },
			{ TEXT("Slot_Gloves"),     TEXT("护手"),   FVector2D(112.0f, 350.0f), Textures.Gloves },
			{ TEXT("Slot_Legs"),       TEXT("腿甲"),   FVector2D(112.0f, 482.0f), Textures.Legs },
			{ TEXT("Slot_Offhand"),    TEXT("副手"),   FVector2D(834.0f,  86.0f), Textures.Offhand },
			{ TEXT("Slot_Amulet"),     TEXT("项链"),   FVector2D(834.0f, 218.0f), Textures.Amulet },
			{ TEXT("Slot_RelicBelt"),  TEXT("腰带"),   FVector2D(834.0f, 350.0f), Textures.RelicBelt },
			{ TEXT("Slot_Boots"),      TEXT("战靴"),   FVector2D(834.0f, 482.0f), Textures.Boots },
			{ TEXT("Slot_RingLeft"),   TEXT("左戒"),   FVector2D(262.0f, 620.0f), Textures.RingLeft },
			{ TEXT("Slot_RingRight"),  TEXT("右戒"),   FVector2D(684.0f, 620.0f), Textures.RingRight }
		};

		const TSubclassOf<UCharacterEquipmentSlotWidget> SlotClass(EquipmentSlotBlueprint->GeneratedClass.Get());
		if (!SlotClass)
		{
			OutError = TEXT("WBP_EquipmentSlot has an invalid generated class.");
			return false;
		}
		for (const FEquipmentSlotLayout& Layout : SlotLayouts)
		{
			UCharacterEquipmentSlotWidget* SlotWidget = WidgetTree->ConstructWidget<UCharacterEquipmentSlotWidget>(
				SlotClass, FName(Layout.Name));
			if (!SlotWidget)
			{
				OutError = FString::Printf(TEXT("Could not create equipment slot instance: %s"), Layout.Name);
				return false;
			}
			SlotWidget->bIsVariable = true;
			SlotWidget->SlotPlaceholderTexture = Layout.Placeholder;
			SlotWidget->SlotRarityFrameTexture = Textures.RarityCommon;
			EscapeWidgetBuilderUtils::AddToCanvas(EquipmentArea, SlotWidget, Layout.Pos, SlotDim, 4);

			EscapeWidgetBuilderUtils::AddToCanvas(
				EquipmentArea,
				EscapeWidgetBuilderUtils::MakeStyledText(
					WidgetTree, *FString::Printf(TEXT("Text_Caption_%s"), Layout.Name),
					FText::FromString(Layout.Label), 12, EscapeUIv2::SubheadStone(), ETextJustify::Center, false, false, 30),
				Layout.Pos + FVector2D(0.0f, SlotDim.Y + 4.0f), FVector2D(SlotDim.X, 18.0f), 4);
		}

		// ---- 右侧战斗力与属性面板（496×766，1× 精致护角 + 32px 安全内距） ----
		const FVector2D AttrPos = PanelOrigin + FVector2D(1100.0f, 112.0f);
		const FVector2D AttrSize(496.0f, 766.0f);
		UCanvasPanel* AttributeArea = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Canvas_AttributeArea"));
		AttributeArea->bIsVariable = true;
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, AttributeArea, AttrPos, AttrSize, 2);

		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, AttributeArea, TEXT("Image_AttributeInset"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InsetPanel, 52.f, 52.f, 52.f, 52.f),
			FVector2D::ZeroVector, AttrSize, 0);

		// 综合战斗力铭牌（包含 BindWidget: AttackPowerNum）
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, AttributeArea, TEXT("Image_CombatPowerBanner"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.CombatPowerBanner, 64.f, 0.f, 36.f, 0.f),
			FVector2D(32.0f, 34.0f), FVector2D(432.0f, 74.0f), 1);

		EscapeWidgetBuilderUtils::AddToCanvas(
			AttributeArea,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("Text_CombatPowerLabel"), FText::FromString(TEXT("综合战斗力")), 16,
				EscapeUIv2::BodyIvory(), ETextJustify::Left, false, false, 40),
			FVector2D(84.0f, 58.0f), FVector2D(150.0f, 26.0f), 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			AttributeArea,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("AttackPowerNum"), FText::FromString(TEXT("—")), 30,
				EscapeUIv2::TitleGold(), ETextJustify::Right, false, true),
			FVector2D(234.0f, 49.0f), FVector2D(206.0f, 44.0f), 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			AttributeArea,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_AttrDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			FVector2D(32.0f, 126.0f), FVector2D(432.0f, 12.0f), 1);

		// 5 行基础战斗属性（含必需 BindWidget: LifeNum / AttackNum / DefenseNum / CirtNum / CritDamageNum）
		struct FAttrRowLayout
		{
			const TCHAR* RowName;
			const TCHAR* DisplayLabel;
			const TCHAR* ValueWidgetName;
		};
		const TArray<FAttrRowLayout> RowLayouts = {
			{ TEXT("Row_Health"),         TEXT("生命值"),   TEXT("LifeNum") },
			{ TEXT("Row_Attack"),         TEXT("攻击力"),   TEXT("AttackNum") },
			{ TEXT("Row_Defense"),        TEXT("防御力"),   TEXT("DefenseNum") },
			{ TEXT("Row_CriticalRate"),   TEXT("暴击率"),   TEXT("CirtNum") },
			{ TEXT("Row_CriticalDamage"), TEXT("暴击伤害"), TEXT("CritDamageNum") }
		};

		const TSubclassOf<UCharacterAttributeRowWidget> RowClass(AttributeRowBlueprint->GeneratedClass.Get());
		if (!RowClass)
		{
			OutError = TEXT("WBP_AttributeRow has an invalid generated class.");
			return false;
		}

		for (int32 i = 0; i < RowLayouts.Num(); ++i)
		{
			const FAttrRowLayout& Layout = RowLayouts[i];
			const float RowY = 158.0f + i * 76.0f;
			UCharacterAttributeRowWidget* RowWidget = WidgetTree->ConstructWidget<UCharacterAttributeRowWidget>(
				RowClass, FName(Layout.RowName));
			if (!RowWidget)
			{
				OutError = FString::Printf(TEXT("Could not create attribute row instance: %s"), Layout.RowName);
				return false;
			}
			RowWidget->RowSkinTexture = Textures.StatRowBg;
			RowWidget->PreviewAttributeName = FText::FromString(Layout.DisplayLabel);
			RowWidget->PreviewAttributeValue = FText::GetEmpty();
			EscapeWidgetBuilderUtils::AddToCanvas(AttributeArea, RowWidget, FVector2D(32.0f, RowY), FVector2D(432.0f, 60.0f), 1);

			UTextBlock* ValueText = EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, FName(Layout.ValueWidgetName), FText::FromString(TEXT("—")), 20,
				EscapeUIv2::LuminousIvory(), ETextJustify::Right, false, true);
			EscapeWidgetBuilderUtils::AddToCanvas(AttributeArea, ValueText, FVector2D(242.0f, RowY + 15.0f), FVector2D(196.0f, 32.0f), 2);
		}

		EscapeWidgetBuilderUtils::AddToCanvas(
			AttributeArea,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_AttrDividerBottom"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			FVector2D(32.0f, 558.0f), FVector2D(432.0f, 12.0f), 1);

		UTextBlock* EquipHint = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("Text_EquipHint"),
			FText::FromString(TEXT("点击或右键已装备槽位可卸下并放回背包\n在背包中双击或点击「装备物品」即可穿戴")),
			13, EscapeUIv2::SubheadStone(), ETextJustify::Center, true);
		EquipHint->SetLineHeightPercentage(1.45f);
		EscapeWidgetBuilderUtils::AddToCanvas(
			AttributeArea, EquipHint, FVector2D(36.0f, 592.0f), FVector2D(424.0f, 64.0f), 2);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UCharacterAttributesWidgetBuilderLibrary::BuildCharacterAttributesWidgets()
{
	FString OutError;
	const bool bSucceeded = BuildCharacterAttributesWidgetsAtPath(
		CharacterAttributesWidgetBuilder::DefaultAssetDirectory,
		OutError);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Character attributes widget build failed: %s"), *OutError);
	}
	return bSucceeded;
}

bool UCharacterAttributesWidgetBuilderLibrary::BuildCharacterAttributesWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory, CharacterAttributesWidgetBuilder::ContextLabel, OutError))
	{
		return false;
	}

	CharacterAttributesWidgetBuilder::FCharacterAttributesTextures Textures;
	if (!CharacterAttributesWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* EquipmentSlotBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_EquipmentSlot"), UCharacterEquipmentSlotWidget::StaticClass(), OutError);
	if (!EquipmentSlotBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildEquipmentSlotTree(EquipmentSlotBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			EquipmentSlotBlueprint, TEXT("WBP_EquipmentSlot"), OutError, UCharacterEquipmentSlotWidget::StaticClass())
		|| !CharacterAttributesWidgetBuilder::ConfigureEquipmentSlotDefaults(
			EquipmentSlotBlueprint, Textures.Helmet, Textures.RarityCommon, OutError))
	{
		return false;
	}

	UWidgetBlueprint* AttributeRowBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_AttributeRow"), UCharacterAttributeRowWidget::StaticClass(), OutError);
	if (!AttributeRowBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildAttributeRowTree(AttributeRowBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			AttributeRowBlueprint, TEXT("WBP_AttributeRow"), OutError, UCharacterAttributeRowWidget::StaticClass())
		|| !CharacterAttributesWidgetBuilder::ConfigureAttributeRowDefaults(
			AttributeRowBlueprint, Textures.StatRowBg, FText::FromString(TEXT("属性")), FText::FromString(TEXT("—")), OutError))
	{
		return false;
	}

	UWidgetBlueprint* MenuBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory, TEXT("WBP_CharacterAttributesMenu"), UCharacterAttributesMenuWidget::StaticClass(), OutError);
	if (!MenuBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildCharacterAttributesMenuTree(
			MenuBlueprint, EquipmentSlotBlueprint, AttributeRowBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			MenuBlueprint, TEXT("WBP_CharacterAttributesMenu"), OutError, UCharacterAttributesMenuWidget::StaticClass()))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ EquipmentSlotBlueprint, AttributeRowBlueprint, MenuBlueprint },
		AssetDirectory,
		CharacterAttributesWidgetBuilder::ContextLabel,
		OutError);
}
