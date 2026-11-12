#include "EditorTools/CharacterAttributesWidgetBuilderLibrary.h"

#if WITH_EDITOR

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "EditorTools/CharacterAttributeRowWidget.h"
#include "EditorTools/CharacterEquipmentSlotWidget.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "EditorTools/CharacterAttributesMenuWidget.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Math/Box2D.h"
#include "Misc/PackageName.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

#endif

namespace CharacterAttributesWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Attributes");

#if WITH_EDITOR

	// Match the source background exactly. The outer ScaleBox preserves this aspect ratio.
	constexpr float DesignWidth = 1536.0f;
	constexpr float DesignHeight = 1079.0f;

	const TCHAR* MenuBackgroundTexturePath =
		TEXT("/Game/UI/Attributes/T_stella_attributes.T_stella_attributes");
	const TCHAR* AttributePanelTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_panel_00001_.T_attribute_panel_00001_");
	const TCHAR* CloseButtonTexturePath =
		TEXT("/Game/UI/Attributes/T_close_button_00001_.T_close_button_00001_");
	const TCHAR* CommonRarityTexturePath =
		TEXT("/Game/UI/Attributes/T_rarity_common_00001_.T_rarity_common_00001_");
	const TCHAR* HelmetSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_helmet_00001_.T_equipment_slot_helmet_00001_");
	const TCHAR* MainWeaponSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_main_weapon_00001_.T_equipment_slot_main_weapon_00001_");
	const TCHAR* ChestSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_chest_00001_.T_equipment_slot_chest_00001_");
	const TCHAR* GlovesSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_gloves_00001_.T_equipment_slot_gloves_00001_");
	const TCHAR* LegsSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_legs_00001_.T_equipment_slot_legs_00001_");
	const TCHAR* OffhandSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_offhand_00001_.T_equipment_slot_offhand_00001_");
	const TCHAR* AmuletSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_amulet_00001_.T_equipment_slot_amulet_00001_");
	const TCHAR* RelicBeltSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_relic_belt_00001_.T_equipment_slot_relic_belt_00001_");
	const TCHAR* BootsSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_boots_00001_.T_equipment_slot_boots_00001_");
	const TCHAR* RingLeftSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_ring_left_00001_.T_equipment_slot_ring_left_00001_");
	const TCHAR* RingRightSlotTexturePath =
		TEXT("/Game/UI/Attributes/T_equipment_slot_ring_right_00001_.T_equipment_slot_ring_right_00001_");
	const TCHAR* CriticalRateRowTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_row_critical_rate_00001_.T_attribute_row_critical_rate_00001_");
	const TCHAR* CriticalDamageRowTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_row_critical_damage_00001_.T_attribute_row_critical_damage_00001_");
	const TCHAR* HealthRowTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_row_health_00001_.T_attribute_row_health_00001_");
	const TCHAR* AttackRowTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_row_attack_00001_.T_attribute_row_attack_00001_");
	const TCHAR* DefenseRowTexturePath =
		TEXT("/Game/UI/Attributes/T_attribute_row_defense_00001_.T_attribute_row_defense_00001_");

	struct FCharacterAttributesTextures
	{
		TObjectPtr<UTexture2D> MenuBackground;
		TObjectPtr<UTexture2D> AttributePanel;
		TObjectPtr<UTexture2D> CloseButton;
		TObjectPtr<UTexture2D> CommonRarity;
		TObjectPtr<UTexture2D> Helmet;
		TObjectPtr<UTexture2D> MainWeapon;
		TObjectPtr<UTexture2D> Chest;
		TObjectPtr<UTexture2D> Gloves;
		TObjectPtr<UTexture2D> Legs;
		TObjectPtr<UTexture2D> Offhand;
		TObjectPtr<UTexture2D> Amulet;
		TObjectPtr<UTexture2D> RelicBelt;
		TObjectPtr<UTexture2D> Boots;
		TObjectPtr<UTexture2D> RingLeft;
		TObjectPtr<UTexture2D> RingRight;
		TObjectPtr<UTexture2D> CriticalRateRow;
		TObjectPtr<UTexture2D> CriticalDamageRow;
		TObjectPtr<UTexture2D> HealthRow;
		TObjectPtr<UTexture2D> AttackRow;
		TObjectPtr<UTexture2D> DefenseRow;
	};

	struct FEquipmentSlotLayout
	{
		const TCHAR* InstanceName;
		FVector2D Position;
		FVector2D Size;
		TObjectPtr<UTexture2D> PlaceholderTexture;
	};

	struct FAttributeRowLayout
	{
		const TCHAR* InstanceName;
		FVector2D Position;
		FVector2D Size;
		TObjectPtr<UTexture2D> RowSkinTexture;
		const TCHAR* PreviewName;
	};

	UTexture2D* LoadRequiredTexture(const TCHAR* ObjectPath, FString& OutError)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(TEXT("Required character attributes texture is missing: %s"), ObjectPath);
		}
		return Texture;
	}

	bool LoadRequiredTextures(FCharacterAttributesTextures& OutTextures, FString& OutError)
	{
		OutTextures.MenuBackground = LoadRequiredTexture(MenuBackgroundTexturePath, OutError);
		if (!OutTextures.MenuBackground) return false;
		OutTextures.AttributePanel = LoadRequiredTexture(AttributePanelTexturePath, OutError);
		if (!OutTextures.AttributePanel) return false;
		OutTextures.CloseButton = LoadRequiredTexture(CloseButtonTexturePath, OutError);
		if (!OutTextures.CloseButton) return false;
		OutTextures.CommonRarity = LoadRequiredTexture(CommonRarityTexturePath, OutError);
		if (!OutTextures.CommonRarity) return false;
		OutTextures.Helmet = LoadRequiredTexture(HelmetSlotTexturePath, OutError);
		if (!OutTextures.Helmet) return false;
		OutTextures.MainWeapon = LoadRequiredTexture(MainWeaponSlotTexturePath, OutError);
		if (!OutTextures.MainWeapon) return false;
		OutTextures.Chest = LoadRequiredTexture(ChestSlotTexturePath, OutError);
		if (!OutTextures.Chest) return false;
		OutTextures.Gloves = LoadRequiredTexture(GlovesSlotTexturePath, OutError);
		if (!OutTextures.Gloves) return false;
		OutTextures.Legs = LoadRequiredTexture(LegsSlotTexturePath, OutError);
		if (!OutTextures.Legs) return false;
		OutTextures.Offhand = LoadRequiredTexture(OffhandSlotTexturePath, OutError);
		if (!OutTextures.Offhand) return false;
		OutTextures.Amulet = LoadRequiredTexture(AmuletSlotTexturePath, OutError);
		if (!OutTextures.Amulet) return false;
		OutTextures.RelicBelt = LoadRequiredTexture(RelicBeltSlotTexturePath, OutError);
		if (!OutTextures.RelicBelt) return false;
		OutTextures.Boots = LoadRequiredTexture(BootsSlotTexturePath, OutError);
		if (!OutTextures.Boots) return false;
		OutTextures.RingLeft = LoadRequiredTexture(RingLeftSlotTexturePath, OutError);
		if (!OutTextures.RingLeft) return false;
		OutTextures.RingRight = LoadRequiredTexture(RingRightSlotTexturePath, OutError);
		if (!OutTextures.RingRight) return false;
		OutTextures.CriticalRateRow = LoadRequiredTexture(CriticalRateRowTexturePath, OutError);
		if (!OutTextures.CriticalRateRow) return false;
		OutTextures.CriticalDamageRow = LoadRequiredTexture(CriticalDamageRowTexturePath, OutError);
		if (!OutTextures.CriticalDamageRow) return false;
		OutTextures.HealthRow = LoadRequiredTexture(HealthRowTexturePath, OutError);
		if (!OutTextures.HealthRow) return false;
		OutTextures.AttackRow = LoadRequiredTexture(AttackRowTexturePath, OutError);
		if (!OutTextures.AttackRow) return false;
		OutTextures.DefenseRow = LoadRequiredTexture(DefenseRowTexturePath, OutError);
		return OutTextures.DefenseRow != nullptr;
	}

	UWidgetBlueprint* LoadOrCreateWidgetBlueprint(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError)
	{
		const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *AssetDirectory, *AssetName, *AssetName);
		UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
		if (!Blueprint)
		{
			UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
			Factory->ParentClass = ParentClass;

			IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
			Blueprint = Cast<UWidgetBlueprint>(AssetTools.CreateAsset(
				AssetName,
				AssetDirectory,
				UWidgetBlueprint::StaticClass(),
				Factory));
		}

		if (!Blueprint)
		{
			OutError = FString::Printf(TEXT("Could not create Widget Blueprint: %s"), *ObjectPath);
			return nullptr;
		}

		if (Blueprint->ParentClass != ParentClass)
		{
			Blueprint->Modify();
			Blueprint->ParentClass = ParentClass;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}

		return Blueprint;
	}

	FSlateBrush MakeTextureBrush(UTexture2D* Texture)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.SetResourceObject(Texture);
		if (Texture)
		{
			Brush.SetImageSize(FVector2D(Texture->GetSizeX(), Texture->GetSizeY()));
		}
		return Brush;
	}

	FSlateBrush MakeCroppedTextureBrush(
		UTexture2D* Texture,
		const FVector2D& SourcePosition,
		const FVector2D& SourceSize)
	{
		FSlateBrush Brush = MakeTextureBrush(Texture);
		if (!Texture)
		{
			return Brush;
		}

		const float TextureWidth = static_cast<float>(Texture->GetSizeX());
		const float TextureHeight = static_cast<float>(Texture->GetSizeY());
		const FVector2f UVMin(
			static_cast<float>(SourcePosition.X) / TextureWidth,
			static_cast<float>(SourcePosition.Y) / TextureHeight);
		const FVector2f UVMax(
			static_cast<float>(SourcePosition.X + SourceSize.X) / TextureWidth,
			static_cast<float>(SourcePosition.Y + SourceSize.Y) / TextureHeight);
		Brush.SetImageSize(SourceSize);
		Brush.SetUVRegion(FBox2f(UVMin, UVMax));
		return Brush;
	}

	UImage* MakeImage(UWidgetTree* WidgetTree, const FName Name, UTexture2D* Texture = nullptr)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->bIsVariable = true;
		if (Texture)
		{
			Image->SetBrush(MakeTextureBrush(Texture));
		}
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UImage* MakeCroppedImage(
		UWidgetTree* WidgetTree,
		const FName Name,
		UTexture2D* Texture,
		const FVector2D& SourcePosition,
		const FVector2D& SourceSize)
	{
		UImage* Image = MakeImage(WidgetTree, Name);
		Image->SetBrush(MakeCroppedTextureBrush(Texture, SourcePosition, SourceSize));
		return Image;
	}

	UTextBlock* MakeText(
		UWidgetTree* WidgetTree,
		const FName Name,
		const FText& PreviewText,
		const int32 FontSize,
		const ETextJustify::Type Justification)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->bIsVariable = true;
		Text->SetText(PreviewText);
		Text->SetJustification(Justification);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.87f, 0.68f, 1.0f)));

		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		return Text;
	}

	void FillOverlaySlot(UOverlaySlot* Slot, const FMargin& Padding = FMargin(0.0f))
	{
		if (!Slot)
		{
			return;
		}

		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
		Slot->SetPadding(Padding);
	}

	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D& Position,
		const FVector2D& Size,
		const int32 ZOrder = 0)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
		return Slot;
	}

	void AddFillToCanvas(UCanvasPanel* Canvas, UWidget* Widget, const int32 ZOrder = 0)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetOffsets(FMargin(0.0f));
		Slot->SetZOrder(ZOrder);
	}

	FButtonStyle MakeTransparentButtonStyle()
	{
		FButtonStyle Style;
		Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		return Style;
	}

	bool BuildEquipmentSlotTree(UWidgetBlueprint* Blueprint, FString& OutError)
	{
		if (!Blueprint)
		{
			OutError = TEXT("Equipment-slot build received an invalid Widget Blueprint.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_Slot"));
		WidgetTree->RootWidget = Root;

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			TEXT("Button_Slot"));
		SlotButton->bIsVariable = true;
		SlotButton->SetStyle(MakeTransparentButtonStyle());
		Root->SetContent(SlotButton);

		UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_SlotContent"));
		Content->bIsVariable = true;
		SlotButton->SetContent(Content);
		if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Content->Slot))
		{
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
			ContentSlot->SetVerticalAlignment(VAlign_Fill);
			ContentSlot->SetPadding(FMargin(0.0f));
		}

		FillOverlaySlot(Content->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_RarityFrame"))));
		FillOverlaySlot(Content->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_SlotTypePlaceholder"))));

		UImage* ItemIcon = MakeImage(WidgetTree, TEXT("Image_ItemIcon"));
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
		FillOverlaySlot(Content->AddChildToOverlay(ItemIcon));

		UImage* SelectionHighlight = MakeImage(WidgetTree, TEXT("Image_SelectionHighlight"));
		SelectionHighlight->SetVisibility(ESlateVisibility::Collapsed);
		FillOverlaySlot(Content->AddChildToOverlay(SelectionHighlight));
		return true;
	}

	bool BuildAttributeRowTree(UWidgetBlueprint* Blueprint, FString& OutError)
	{
		if (!Blueprint)
		{
			OutError = TEXT("Attribute-row build received an invalid Widget Blueprint.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_AttributeRow"));
		Root->bIsVariable = true;
		WidgetTree->RootWidget = Root;

		FillOverlaySlot(Root->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_RowSkin"))));

		UTextBlock* AttributeName = MakeText(
			WidgetTree,
			TEXT("Text_AttributeName"),
			FText::FromString(TEXT("Attribute")),
			12,
			ETextJustify::Center);
		FillOverlaySlot(Root->AddChildToOverlay(AttributeName), FMargin(194.0f, 20.0f, 14.0f, 78.0f));

		UTextBlock* AttributeValue = MakeText(
			WidgetTree,
			TEXT("Text_AttributeValue"),
			FText::FromString(TEXT("—")),
			18,
			ETextJustify::Center);
		FillOverlaySlot(Root->AddChildToOverlay(AttributeValue), FMargin(194.0f, 57.0f, 14.0f, 30.0f));
		return true;
	}

	bool CompileWidgetBlueprint(UWidgetBlueprint* Blueprint, const FString& AssetName, FString& OutError)
	{
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
		{
			OutError = FString::Printf(TEXT("Widget Blueprint failed to compile: %s"), *AssetName);
			return false;
		}
		return true;
	}

	bool ConfigureEquipmentSlotDefaults(
		UWidgetBlueprint* Blueprint,
		UTexture2D* PlaceholderTexture,
		UTexture2D* RarityFrameTexture,
		FString& OutError)
	{
		UCharacterEquipmentSlotWidget* DefaultWidget = Blueprint && Blueprint->GeneratedClass
			? Cast<UCharacterEquipmentSlotWidget>(Blueprint->GeneratedClass->GetDefaultObject())
			: nullptr;
		if (!DefaultWidget)
		{
			OutError = TEXT("Could not access the equipment-slot Widget Blueprint default object.");
			return false;
		}

		DefaultWidget->Modify();
		DefaultWidget->SlotPlaceholderTexture = PlaceholderTexture;
		DefaultWidget->SlotRarityFrameTexture = RarityFrameTexture;
		Blueprint->MarkPackageDirty();
		return true;
	}

	bool ConfigureAttributeRowDefaults(
		UWidgetBlueprint* Blueprint,
		UTexture2D* RowSkinTexture,
		const FText& PreviewName,
		const FText& PreviewValue,
		FString& OutError)
	{
		UCharacterAttributeRowWidget* DefaultWidget = Blueprint && Blueprint->GeneratedClass
			? Cast<UCharacterAttributeRowWidget>(Blueprint->GeneratedClass->GetDefaultObject())
			: nullptr;
		if (!DefaultWidget)
		{
			OutError = TEXT("Could not access the attribute-row Widget Blueprint default object.");
			return false;
		}

		DefaultWidget->Modify();
		DefaultWidget->RowSkinTexture = RowSkinTexture;
		DefaultWidget->PreviewAttributeName = PreviewName;
		DefaultWidget->PreviewAttributeValue = PreviewValue;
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
		if (!Blueprint
			|| !EquipmentSlotBlueprint
			|| !EquipmentSlotBlueprint->GeneratedClass
			|| !AttributeRowBlueprint
			|| !AttributeRowBlueprint->GeneratedClass)
		{
			OutError = TEXT("Character attributes menu build received an invalid Widget Blueprint dependency.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("Canvas_Root"));
		RootCanvas->bIsVariable = true;
		WidgetTree->RootWidget = RootCanvas;

		UBorder* Dimmer = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			TEXT("Border_Dimmer"));
		Dimmer->bIsVariable = true;
		Dimmer->SetBrushColor(FLinearColor(0.005f, 0.01f, 0.025f, 0.82f));
		Dimmer->SetVisibility(ESlateVisibility::HitTestInvisible);
		AddFillToCanvas(RootCanvas, Dimmer, 0);

		UScaleBox* MenuScale = WidgetTree->ConstructWidget<UScaleBox>(
			UScaleBox::StaticClass(),
			TEXT("ScaleBox_MenuScale"));
		MenuScale->bIsVariable = true;
		MenuScale->SetStretch(EStretch::ScaleToFit);
		MenuScale->SetStretchDirection(EStretchDirection::Both);
		AddFillToCanvas(RootCanvas, MenuScale, 1);

		USizeBox* DesignCanvasSize = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_DesignCanvas"));
		DesignCanvasSize->bIsVariable = true;
		DesignCanvasSize->SetWidthOverride(DesignWidth);
		DesignCanvasSize->SetHeightOverride(DesignHeight);
		MenuScale->SetContent(DesignCanvasSize);
		if (UScaleBoxSlot* DesignCanvasSlot = Cast<UScaleBoxSlot>(DesignCanvasSize->Slot))
		{
			DesignCanvasSlot->SetHorizontalAlignment(HAlign_Center);
			DesignCanvasSlot->SetVerticalAlignment(VAlign_Center);
		}

		UCanvasPanel* DesignLayout = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("Canvas_DesignLayout"));
		DesignLayout->bIsVariable = true;
		DesignCanvasSize->SetContent(DesignLayout);

		AddToCanvas(
			DesignLayout,
			MakeImage(WidgetTree, TEXT("Image_MenuBackground"), Textures.MenuBackground),
			FVector2D::ZeroVector,
			FVector2D(DesignWidth, DesignHeight),
			0);

		UCanvasPanel* EquipmentArea = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("Canvas_EquipmentArea"));
		EquipmentArea->bIsVariable = true;
		AddToCanvas(
			DesignLayout,
			EquipmentArea,
			FVector2D::ZeroVector,
			FVector2D(1073.0f, DesignHeight),
			2);

		AddToCanvas(
			EquipmentArea,
			MakeImage(WidgetTree, TEXT("Image_CentralOrnament")),
			FVector2D(272.0f, 125.0f),
			FVector2D(640.0f, 800.0f),
			0);
		AddToCanvas(
			EquipmentArea,
			MakeImage(WidgetTree, TEXT("Image_CharacterPortrait")),
			FVector2D(360.0f, 235.0f),
			FVector2D(460.0f, 520.0f),
			1);

		const TArray<FEquipmentSlotLayout> SlotLayouts = {
			{ TEXT("Slot_Helmet"), FVector2D(560.0f, 85.0f), FVector2D(140.0f, 146.0f), Textures.Helmet },
			{ TEXT("Slot_MainWeapon"), FVector2D(146.0f, 189.0f), FVector2D(133.0f, 156.0f), Textures.MainWeapon },
			{ TEXT("Slot_Chest"), FVector2D(139.0f, 378.0f), FVector2D(137.0f, 151.0f), Textures.Chest },
			{ TEXT("Slot_Gloves"), FVector2D(139.0f, 548.0f), FVector2D(136.0f, 140.0f), Textures.Gloves },
			{ TEXT("Slot_Legs"), FVector2D(139.0f, 709.0f), FVector2D(137.0f, 149.0f), Textures.Legs },
			{ TEXT("Slot_Offhand"), FVector2D(912.0f, 187.0f), FVector2D(125.0f, 167.0f), Textures.Offhand },
			{ TEXT("Slot_Amulet"), FVector2D(913.0f, 379.0f), FVector2D(124.0f, 148.0f), Textures.Amulet },
			{ TEXT("Slot_RelicBelt"), FVector2D(912.0f, 548.0f), FVector2D(124.0f, 141.0f), Textures.RelicBelt },
			{ TEXT("Slot_Boots"), FVector2D(913.0f, 709.0f), FVector2D(122.0f, 148.0f), Textures.Boots },
			{ TEXT("Slot_RingLeft"), FVector2D(371.0f, 812.0f), FVector2D(133.0f, 137.0f), Textures.RingLeft },
			{ TEXT("Slot_RingRight"), FVector2D(748.0f, 813.0f), FVector2D(133.0f, 137.0f), Textures.RingRight }
		};
		const TSubclassOf<UCharacterEquipmentSlotWidget> EquipmentSlotClass(
			EquipmentSlotBlueprint->GeneratedClass.Get());
		if (!EquipmentSlotClass)
		{
			OutError = TEXT("The equipment-slot Widget Blueprint has an invalid generated class.");
			return false;
		}

		for (const FEquipmentSlotLayout& Layout : SlotLayouts)
		{
			UCharacterEquipmentSlotWidget* SlotWidget = WidgetTree->ConstructWidget<UCharacterEquipmentSlotWidget>(
				EquipmentSlotClass,
				FName(Layout.InstanceName));
			if (!SlotWidget)
			{
				OutError = FString::Printf(TEXT("Could not create equipment slot instance: %s"), Layout.InstanceName);
				return false;
			}

			SlotWidget->SlotPlaceholderTexture = Layout.PlaceholderTexture;
			SlotWidget->SlotRarityFrameTexture = Textures.CommonRarity;
			AddToCanvas(
				EquipmentArea,
				SlotWidget,
				Layout.Position,
				Layout.Size,
				3);
		}

		UCanvasPanel* AttributeArea = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("Canvas_AttributeArea"));
		AttributeArea->bIsVariable = true;
		AddToCanvas(
			DesignLayout,
			AttributeArea,
			FVector2D(1073.0f, 120.0f),
			FVector2D(392.0f, 840.0f),
			2);

		UCanvasPanel* AttributePanelChrome = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("Canvas_AttributePanelChrome"));
		AttributePanelChrome->bIsVariable = true;
		AddToCanvas(
			AttributeArea,
			AttributePanelChrome,
			FVector2D::ZeroVector,
			FVector2D(392.0f, 840.0f),
			0);

		// attribute_panel_00001_ is an exact composition of the five row source images.
		// Draw only its frame and parchment chrome here; the child widgets below own the rows.
		AddToCanvas(
			AttributePanelChrome,
			MakeCroppedImage(
				WidgetTree,
				TEXT("Image_AttributePanelChromeTop"),
				Textures.AttributePanel,
				FVector2D(0.0f, 0.0f),
				FVector2D(392.0f, 123.0f)),
			FVector2D(0.0f, 0.0f),
			FVector2D(392.0f, 123.0f),
			0);
		AddToCanvas(
			AttributePanelChrome,
			MakeCroppedImage(
				WidgetTree,
				TEXT("Image_AttributePanelChromeLeft"),
				Textures.AttributePanel,
				FVector2D(0.0f, 123.0f),
				FVector2D(38.0f, 669.0f)),
			FVector2D(0.0f, 123.0f),
			FVector2D(38.0f, 669.0f),
			0);
		AddToCanvas(
			AttributePanelChrome,
			MakeCroppedImage(
				WidgetTree,
				TEXT("Image_AttributePanelChromeRight"),
				Textures.AttributePanel,
				FVector2D(353.0f, 123.0f),
				FVector2D(39.0f, 669.0f)),
			FVector2D(353.0f, 123.0f),
			FVector2D(39.0f, 669.0f),
			0);
		AddToCanvas(
			AttributePanelChrome,
			MakeCroppedImage(
				WidgetTree,
				TEXT("Image_AttributePanelChromeBottom"),
				Textures.AttributePanel,
				FVector2D(0.0f, 792.0f),
				FVector2D(392.0f, 48.0f)),
			FVector2D(0.0f, 792.0f),
			FVector2D(392.0f, 48.0f),
			0);

		const TArray<FAttributeRowLayout> AttributeRowLayouts = {
			{ TEXT("Row_CriticalRate"), FVector2D(38.0f, 123.0f), FVector2D(315.0f, 132.0f), Textures.CriticalRateRow, TEXT("Critical Rate") },
			{ TEXT("Row_CriticalDamage"), FVector2D(38.0f, 253.0f), FVector2D(315.0f, 136.0f), Textures.CriticalDamageRow, TEXT("Critical Damage") },
			{ TEXT("Row_Health"), FVector2D(38.0f, 387.0f), FVector2D(315.0f, 135.0f), Textures.HealthRow, TEXT("Health") },
			{ TEXT("Row_Attack"), FVector2D(38.0f, 520.0f), FVector2D(315.0f, 135.0f), Textures.AttackRow, TEXT("Attack") },
			{ TEXT("Row_Defense"), FVector2D(38.0f, 653.0f), FVector2D(315.0f, 139.0f), Textures.DefenseRow, TEXT("Defense") }
		};
		const TSubclassOf<UCharacterAttributeRowWidget> AttributeRowClass(
			AttributeRowBlueprint->GeneratedClass.Get());
		if (!AttributeRowClass)
		{
			OutError = TEXT("The attribute-row Widget Blueprint has an invalid generated class.");
			return false;
		}

		for (const FAttributeRowLayout& Layout : AttributeRowLayouts)
		{
			UCharacterAttributeRowWidget* RowWidget = WidgetTree->ConstructWidget<UCharacterAttributeRowWidget>(
				AttributeRowClass,
				FName(Layout.InstanceName));
			if (!RowWidget)
			{
				OutError = FString::Printf(TEXT("Could not create attribute row instance: %s"), Layout.InstanceName);
				return false;
			}

			RowWidget->RowSkinTexture = Layout.RowSkinTexture;
			RowWidget->PreviewAttributeName = FText::FromString(Layout.PreviewName);
			RowWidget->PreviewAttributeValue = FText::FromString(TEXT("—"));
			AddToCanvas(
				AttributeArea,
				RowWidget,
				Layout.Position,
				Layout.Size,
				1);
		}

		UBorder* IdentityPanel = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			TEXT("Panel_Identity"));
		IdentityPanel->bIsVariable = true;
		IdentityPanel->SetVisibility(ESlateVisibility::Collapsed);
		AddToCanvas(
			DesignLayout,
			IdentityPanel,
			FVector2D(439.0f, 956.0f),
			FVector2D(570.0f, 106.0f),
			3);

		UButton* CloseButton = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			TEXT("Button_Close"));
		CloseButton->bIsVariable = true;
		CloseButton->SetStyle(MakeTransparentButtonStyle());
		UImage* CloseIcon = MakeImage(WidgetTree, TEXT("Image_CloseIcon"), Textures.CloseButton);
		CloseButton->SetContent(CloseIcon);
		if (UButtonSlot* CloseIconSlot = Cast<UButtonSlot>(CloseIcon->Slot))
		{
			CloseIconSlot->SetHorizontalAlignment(HAlign_Fill);
			CloseIconSlot->SetVerticalAlignment(VAlign_Fill);
			CloseIconSlot->SetPadding(FMargin(0.0f));
		}
		AddToCanvas(
			DesignLayout,
			CloseButton,
			FVector2D(1408.0f, 40.0f),
			FVector2D(84.0f, 84.0f),
			5);
		return true;
	}

#endif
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
#if WITH_EDITOR
	OutError.Reset();
	if (!FPackageName::IsValidLongPackageName(AssetDirectory)
		|| !AssetDirectory.StartsWith(TEXT("/Game/")))
	{
		OutError = FString::Printf(TEXT("Invalid character attributes asset directory: %s"), *AssetDirectory);
		return false;
	}

	CharacterAttributesWidgetBuilder::FCharacterAttributesTextures Textures;
	if (!CharacterAttributesWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* EquipmentSlotBlueprint = CharacterAttributesWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_EquipmentSlot"),
		UCharacterEquipmentSlotWidget::StaticClass(),
		OutError);
	if (!EquipmentSlotBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildEquipmentSlotTree(EquipmentSlotBlueprint, OutError)
		|| !CharacterAttributesWidgetBuilder::CompileWidgetBlueprint(
			EquipmentSlotBlueprint,
			TEXT("WBP_EquipmentSlot"),
			OutError)
		|| !CharacterAttributesWidgetBuilder::ConfigureEquipmentSlotDefaults(
			EquipmentSlotBlueprint,
			Textures.Helmet,
			Textures.CommonRarity,
			OutError))
	{
		return false;
	}

	UWidgetBlueprint* AttributeRowBlueprint = CharacterAttributesWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_AttributeRow"),
		UCharacterAttributeRowWidget::StaticClass(),
		OutError);
	if (!AttributeRowBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildAttributeRowTree(AttributeRowBlueprint, OutError)
		|| !CharacterAttributesWidgetBuilder::CompileWidgetBlueprint(
			AttributeRowBlueprint,
			TEXT("WBP_AttributeRow"),
			OutError)
		|| !CharacterAttributesWidgetBuilder::ConfigureAttributeRowDefaults(
			AttributeRowBlueprint,
			Textures.CriticalRateRow,
			FText::FromString(TEXT("Critical Rate")),
			FText::FromString(TEXT("—")),
			OutError))
	{
		return false;
	}

	UWidgetBlueprint* MenuBlueprint = CharacterAttributesWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_CharacterAttributesMenu"),
		UCharacterAttributesMenuWidget::StaticClass(),
		OutError);
	if (!MenuBlueprint
		|| !CharacterAttributesWidgetBuilder::BuildCharacterAttributesMenuTree(
			MenuBlueprint,
			EquipmentSlotBlueprint,
			AttributeRowBlueprint,
			Textures,
			OutError)
		|| !CharacterAttributesWidgetBuilder::CompileWidgetBlueprint(
			MenuBlueprint,
			TEXT("WBP_CharacterAttributesMenu"),
			OutError))
	{
		return false;
	}

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(EquipmentSlotBlueprint->GetOutermost());
	PackagesToSave.Add(AttributeRowBlueprint->GetOutermost());
	PackagesToSave.Add(MenuBlueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(TEXT("Could not save character attributes Widget Blueprints under: %s"), *AssetDirectory);
		return false;
	}

	return true;
#else
	OutError = TEXT("Character attributes Widget Builder is only available in Unreal Editor builds.");
	return false;
#endif
}
