#include "InventoryWidgetBuilderLibrary.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/ItemToolTipWidget.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace InventoryWidgetBuilder
{
	// inventory_kit.png 的原始像素尺寸。它只通过 ScaleToFit 显示，禁止非等比拉伸。
	constexpr float MenuDesignWidth = 1518.0f;
	constexpr float MenuDesignHeight = 881.0f;
	constexpr float SlotWidth = 92.0f;
	// T_slot_frame_04_common 的源比例为 126:120；保持等比缩放，避免拉伸装饰边框。
	constexpr float SlotHeight = SlotWidth * 120.0f / 126.0f;
	constexpr float HotbarWidth = 460.0f;
	// Hotbar 不再比 Slot 高，运行时 HorizontalBox 不会把装饰框纵向拉伸。
	constexpr float HotbarHeight = SlotHeight;

	const TCHAR* FullMenuTexturePath =
		TEXT("/Game/UI/Inventory/Components/T_inventory_kit.T_inventory_kit");
	const TCHAR* FullMenuTextureDestinationPath =
		TEXT("/Game/UI/Inventory/Components");
	const TCHAR* FullMenuTextureAssetName = TEXT("T_inventory_kit");
	const TCHAR* FullMenuTextureSourcePath =
		TEXT("E:/Data/GameArtData/stella_inventory_components_v2/inventory_kit.png");
	const TCHAR* CommonSlotFrameTexturePath =
		TEXT("/Game/UI/Inventory/Components/slot_frames/T_slot_frame_04_common.T_slot_frame_04_common");
	const TCHAR* TooltipWidgetBlueprintPath =
		TEXT("/Game/UI/Inventory/WBP_ItemToolTip.WBP_ItemToolTip");

	struct FInventoryTextures
	{
		TObjectPtr<UTexture2D> FullMenu;
		TObjectPtr<UTexture2D> CommonSlotFrame;
	};

	UTexture2D* LoadRequiredTexture(const TCHAR* ObjectPath, FString& OutError)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(TEXT("Required inventory UI texture is missing: %s"), ObjectPath);
		}
		return Texture;
	}

	bool EnsureFullMenuTexture(FString& OutError)
	{
		if (LoadObject<UTexture2D>(nullptr, FullMenuTexturePath))
		{
			return true;
		}

		if (!IFileManager::Get().FileExists(FullMenuTextureSourcePath))
		{
			OutError = FString::Printf(
				TEXT("Complete inventory background is missing. Expected imported asset %s or source PNG %s."),
				FullMenuTexturePath,
				FullMenuTextureSourcePath);
			return false;
		}

		UAssetImportTask* ImportTask = NewObject<UAssetImportTask>();
		ImportTask->Filename = FullMenuTextureSourcePath;
		ImportTask->DestinationPath = FullMenuTextureDestinationPath;
		ImportTask->DestinationName = FullMenuTextureAssetName;
		ImportTask->bAutomated = true;
		ImportTask->bSave = true;
		ImportTask->bReplaceExisting = false;
		ImportTask->bReplaceExistingSettings = false;
		ImportTask->bAsync = false;

		TArray<UAssetImportTask*> ImportTasks;
		ImportTasks.Add(ImportTask);
		FAssetToolsModule::GetModule().Get().ImportAssetTasks(ImportTasks);

		if (!LoadObject<UTexture2D>(nullptr, FullMenuTexturePath))
		{
			OutError = FString::Printf(
				TEXT("Failed to import complete inventory background from %s to %s."),
				FullMenuTextureSourcePath,
				FullMenuTexturePath);
			return false;
		}

		return true;
	}

	bool LoadRequiredTextures(FInventoryTextures& OutTextures, FString& OutError)
	{
		OutTextures.FullMenu = LoadRequiredTexture(FullMenuTexturePath, OutError);
		OutTextures.CommonSlotFrame = OutTextures.FullMenu ? LoadRequiredTexture(CommonSlotFrameTexturePath, OutError) : nullptr;
		return OutTextures.CommonSlotFrame != nullptr;
	}

	UWidgetBlueprint* LoadRequiredTooltipBlueprint(FString& OutError)
	{
		UWidgetBlueprint* TooltipBlueprint = LoadObject<UWidgetBlueprint>(nullptr, TooltipWidgetBlueprintPath);
		if (!TooltipBlueprint)
		{
			OutError = FString::Printf(
				TEXT("Required inventory tooltip Widget Blueprint is missing: %s"),
				TooltipWidgetBlueprintPath);
			return nullptr;
		}

		if (TooltipBlueprint->ParentClass != UItemToolTipWidget::StaticClass()
			|| !TooltipBlueprint->GeneratedClass
			|| !TooltipBlueprint->GeneratedClass->IsChildOf(UItemToolTipWidget::StaticClass()))
		{
			OutError = FString::Printf(
				TEXT("Inventory tooltip Widget Blueprint has an incompatible parent or generated class: %s"),
				TooltipWidgetBlueprintPath);
			return nullptr;
		}

		return TooltipBlueprint;
	}

	UWidgetBlueprint* LoadOrCreateWidgetBlueprint(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError)
	{
		if (!ParentClass)
		{
			OutError = FString::Printf(TEXT("Native parent class is missing for %s."), *AssetName);
			return nullptr;
		}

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

		return Blueprint;
	}

	bool NormalizeWidgetBlueprintParent(
		UWidgetBlueprint* Blueprint,
		UClass* ExpectedParentClass,
		FString& OutError)
	{
		if (!Blueprint || !ExpectedParentClass)
		{
			OutError = TEXT("Inventory widget Blueprint parent normalization received an invalid Blueprint or native parent class.");
			return false;
		}

		if (Blueprint->ParentClass != ExpectedParentClass)
		{
			Blueprint->Modify();
			Blueprint->ParentClass = ExpectedParentClass;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}

		return true;
	}

	bool ValidateWidgetBlueprintTarget(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError)
	{
		if (!ParentClass)
		{
			OutError = FString::Printf(TEXT("Native parent class is missing for %s."), *AssetName);
			return false;
		}

		const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *AssetDirectory, *AssetName, *AssetName);
		UObject* ExistingObject = LoadObject<UObject>(nullptr, *ObjectPath);
		if (ExistingObject && !ExistingObject->IsA<UWidgetBlueprint>())
		{
			OutError = FString::Printf(
				TEXT("Inventory widget target exists with an incompatible type: %s (%s)."),
				*ObjectPath,
				*GetNameSafe(ExistingObject->GetClass()));
			return false;
		}

		return true;
	}

	UImage* MakeImage(UWidgetTree* WidgetTree, const FName Name, UTexture2D* Texture)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->SetBrushFromTexture(Texture, true);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UTextBlock* MakeText(UWidgetTree* WidgetTree, const FName Name, const FString& Text, const int32 FontSize)
	{
		UTextBlock* TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		TextBlock->SetText(FText::FromString(Text));
		TextBlock->SetColorAndOpacity(FSlateColor(FLinearColor(0.16f, 0.10f, 0.04f, 1.0f)));
		TextBlock->SetJustification(ETextJustify::Center);

		FSlateFontInfo Font = TextBlock->GetFont();
		Font.Size = FontSize;
		TextBlock->SetFont(Font);
		TextBlock->SetVisibility(ESlateVisibility::HitTestInvisible);
		return TextBlock;
	}

	void FillOverlaySlot(UOverlaySlot* Slot)
	{
		if (Slot)
		{
			Slot->SetHorizontalAlignment(HAlign_Fill);
			Slot->SetVerticalAlignment(VAlign_Fill);
		}
	}

	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D Position,
		const FVector2D Size,
		const int32 ZOrder)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
		return Slot;
	}

	FSlateBrush MakeTextureBrush(UTexture2D* Texture, const FLinearColor& Tint)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.TintColor = FSlateColor(Tint);
		return Brush;
	}

	void ConfigureFullScreenCanvasSlot(UCanvasPanelSlot* Slot)
	{
		Slot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		Slot->SetOffsets(FMargin(0.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
	}

	bool CompileWidgetBlueprint(UWidgetBlueprint* Blueprint, FString& OutError)
	{
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
		{
			OutError = FString::Printf(TEXT("%s failed to compile."), *GetNameSafe(Blueprint));
			return false;
		}
		return true;
	}

	bool CompileAndValidateWidgetBlueprintForTreeRebuild(
		UWidgetBlueprint* Blueprint,
		UClass* ExpectedParentClass,
		FString& OutError)
	{
		if (!ExpectedParentClass)
		{
			OutError = TEXT("Inventory widget Blueprint preflight received a missing native parent class.");
			return false;
		}

		if (!CompileWidgetBlueprint(Blueprint, OutError))
		{
			return false;
		}

		if (!Blueprint->GeneratedClass->IsChildOf(ExpectedParentClass))
		{
			OutError = FString::Printf(
				TEXT("%s generated class does not inherit the expected native parent %s."),
				*GetNameSafe(Blueprint),
				*GetNameSafe(ExpectedParentClass));
			return false;
		}

		return true;
	}

	bool ConfigureWidgetClassProperty(
		UWidgetBlueprint* TargetBlueprint,
		FClassProperty* ClassProperty,
		UClass* ConfiguredClass,
		const TCHAR* PropertyName,
		FString& OutError)
	{
		if (!TargetBlueprint || !TargetBlueprint->GeneratedClass || !ConfiguredClass)
		{
			OutError = FString::Printf(
				TEXT("Cannot configure %s because a generated class is missing."),
				PropertyName);
			return false;
		}

		if (!ClassProperty)
		{
			OutError = FString::Printf(
				TEXT("Validated %s property is missing during inventory widget configuration."),
				PropertyName);
			return false;
		}

		UObject* DefaultObject = TargetBlueprint->GeneratedClass->GetDefaultObject();
		if (!DefaultObject)
		{
			OutError = FString::Printf(TEXT("Generated default object is missing for %s."), *GetNameSafe(TargetBlueprint));
			return false;
		}

		DefaultObject->Modify();
		ClassProperty->SetObjectPropertyValue_InContainer(DefaultObject, ConfiguredClass);
		TargetBlueprint->MarkPackageDirty();
		return true;
	}

	bool BuildSlotTree(UWidgetBlueprint* Blueprint, UTexture2D* CommonSlotFrame, FString& OutError)
	{
		if (!Blueprint || !CommonSlotFrame)
		{
			OutError = TEXT("Inventory slot build received an invalid Blueprint or common slot frame texture.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_InventorySlot"));
		Root->SetWidthOverride(SlotWidth);
		Root->SetHeightOverride(SlotHeight);
		WidgetTree->RootWidget = Root;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_InventorySlot"));
		Root->SetContent(Overlay);

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SlotButton"));
		SlotButton->bIsVariable = true;
		FButtonStyle Style = SlotButton->GetStyle();
		Style.Normal = MakeTextureBrush(CommonSlotFrame, FLinearColor::White);
		Style.Hovered = MakeTextureBrush(CommonSlotFrame, FLinearColor(0.82f, 0.92f, 1.0f, 1.0f));
		Style.Pressed = MakeTextureBrush(CommonSlotFrame, FLinearColor(0.66f, 0.76f, 0.90f, 1.0f));
		Style.Disabled = MakeTextureBrush(CommonSlotFrame, FLinearColor(0.55f, 0.55f, 0.55f, 1.0f));
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		SlotButton->SetStyle(Style);
		FillOverlaySlot(Overlay->AddChildToOverlay(SlotButton));

		UImage* IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		IconImage->bIsVariable = true;
		IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(IconImage);
		FillOverlaySlot(IconSlot);
		IconSlot->SetPadding(FMargin(9.0f, 8.0f, 9.0f, 8.0f));

		UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CountText"));
		CountText->bIsVariable = true;
		CountText->SetText(FText::AsNumber(99));
		CountText->SetJustification(ETextJustify::Right);
		CountText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		CountText->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(CountText);
		CountSlot->SetHorizontalAlignment(HAlign_Right);
		CountSlot->SetVerticalAlignment(VAlign_Bottom);
		CountSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 5.0f));

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	UButton* AddDisabledFooterHitTarget(
		UWidgetTree* WidgetTree,
		UCanvasPanel* Canvas,
		const FName Name,
		const FVector2D Position,
		const FVector2D Size)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		// 完整底图已经包含底部按钮美术；这里只保留未来功能接入所需的透明锚点。
		FSlateBrush TransparentBrush;
		TransparentBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		FButtonStyle Style = Button->GetStyle();
		Style.Normal = TransparentBrush;
		Style.Hovered = TransparentBrush;
		Style.Pressed = TransparentBrush;
		Style.Disabled = TransparentBrush;
		Button->SetStyle(Style);
		Button->SetIsEnabled(false);
		AddToCanvas(Canvas, Button, Position, Size, 3);
		return Button;
	}

	bool BuildMenuTree(UWidgetBlueprint* Blueprint, const FInventoryTextures& Textures, FString& OutError)
	{
		if (!Blueprint || !Textures.FullMenu || !Textures.CommonSlotFrame)
		{
			OutError = TEXT("Inventory menu build received an invalid Blueprint or texture set.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FullScreenCanvas"));
		WidgetTree->RootWidget = Root;

		UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Backdrop->SetBrush(FSlateColorBrush(FLinearColor(0.01f, 0.03f, 0.08f, 0.86f)));
		ConfigureFullScreenCanvasSlot(Root->AddChildToCanvas(Backdrop));

		UScaleBox* FrameScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FrameScaleBox"));
		FrameScaleBox->SetStretch(EStretch::ScaleToFit);
		UCanvasPanelSlot* FrameScaleSlot = Root->AddChildToCanvas(FrameScaleBox);
		FrameScaleSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		FrameScaleSlot->SetOffsets(FMargin(0.0f));
		FrameScaleSlot->SetAlignment(FVector2D::ZeroVector);

		USizeBox* FrameDesignSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FrameDesignSizeBox"));
		FrameDesignSizeBox->SetWidthOverride(MenuDesignWidth);
		FrameDesignSizeBox->SetHeightOverride(MenuDesignHeight);
		FrameScaleBox->SetContent(FrameDesignSizeBox);
		if (UScaleBoxSlot* FrameContentSlot = Cast<UScaleBoxSlot>(FrameScaleBox->GetContentSlot()))
		{
			FrameContentSlot->SetHorizontalAlignment(HAlign_Center);
			FrameContentSlot->SetVerticalAlignment(VAlign_Center);
		}

		UCanvasPanel* FrameCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FrameCanvas"));
		FrameDesignSizeBox->SetContent(FrameCanvas);

		// inventory_kit 是完整静态美术层，按源尺寸放置并由外层 ScaleToFit 等比缩放。
		AddToCanvas(
			FrameCanvas,
			MakeImage(WidgetTree, TEXT("MenuFullBackgroundImage"), Textures.FullMenu),
			FVector2D::ZeroVector,
			FVector2D(MenuDesignWidth, MenuDesignHeight),
			0);
		AddToCanvas(FrameCanvas, MakeText(WidgetTree, TEXT("TitleText"), TEXT("背包"), 34), FVector2D(521.0f, 69.0f), FVector2D(476.0f, 52.0f), 2);

		UWrapBox* ItemGrid = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), TEXT("ItemGrid"));
		ItemGrid->bIsVariable = true;
		ItemGrid->SetInnerSlotPadding(FVector2D(8.0f, 8.0f));
		ItemGrid->SetHorizontalAlignment(HAlign_Center);
		AddToCanvas(FrameCanvas, ItemGrid, FVector2D(436.0f, 248.0f), FVector2D(600.0f, 480.0f), 3);

		AddDisabledFooterHitTarget(WidgetTree, FrameCanvas, TEXT("FooterSortButton"), FVector2D(323.0f, 774.0f), FVector2D(200.0f, 56.0f));
		AddDisabledFooterHitTarget(WidgetTree, FrameCanvas, TEXT("FooterSplitButton"), FVector2D(540.0f, 774.0f), FVector2D(192.0f, 56.0f));
		AddDisabledFooterHitTarget(WidgetTree, FrameCanvas, TEXT("FooterDiscardButton"), FVector2D(756.0f, 774.0f), FVector2D(189.0f, 56.0f));
		AddDisabledFooterHitTarget(WidgetTree, FrameCanvas, TEXT("FooterMarkButton"), FVector2D(972.0f, 774.0f), FVector2D(191.0f, 56.0f));
		AddDisabledFooterHitTarget(WidgetTree, FrameCanvas, TEXT("FooterCloseButton"), FVector2D(1188.0f, 774.0f), FVector2D(188.0f, 56.0f));

		if (ItemGrid->GetChildrenCount() != 0)
		{
			OutError = TEXT("Inventory menu Builder unexpectedly created fixed slot widgets.");
			return false;
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildHotbarTree(UWidgetBlueprint* Blueprint, FString& OutError)
	{
		if (!Blueprint)
		{
			OutError = TEXT("Inventory hotbar build received an invalid Blueprint.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HotbarRootSizeBox"));
		Root->SetWidthOverride(HotbarWidth);
		Root->SetHeightOverride(HotbarHeight);
		WidgetTree->RootWidget = Root;

		UHorizontalBox* HotbarGrid = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HotbarGrid"));
		HotbarGrid->bIsVariable = true;
		Root->SetContent(HotbarGrid);

		if (HotbarGrid->GetChildrenCount() != 0)
		{
			OutError = TEXT("Inventory hotbar Builder unexpectedly created fixed slot widgets.");
			return false;
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UInventoryWidgetBuilderLibrary::EnsureInventoryFullBackground()
{
	FString Error;
	const bool bSucceeded = InventoryWidgetBuilder::EnsureFullMenuTexture(Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Inventory full background import failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UInventoryWidgetBuilderLibrary::BuildInventoryWidgets()
{
	if (!EnsureInventoryFullBackground())
	{
		return false;
	}

	FString Error;
	const bool bSucceeded = BuildInventoryWidgetsAtPath(TEXT("/Game/UI/Inventory"), Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Inventory widget build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!FPackageName::IsValidLongPackageName(AssetDirectory)
		|| !AssetDirectory.StartsWith(TEXT("/Game/")))
	{
		OutError = FString::Printf(TEXT("Invalid inventory widget asset directory: %s"), *AssetDirectory);
		return false;
	}

	if (!InventoryWidgetBuilder::EnsureFullMenuTexture(OutError))
	{
		return false;
	}

	InventoryWidgetBuilder::FInventoryTextures Textures;
	if (!InventoryWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* TooltipBlueprint = InventoryWidgetBuilder::LoadRequiredTooltipBlueprint(OutError);
	if (!TooltipBlueprint)
	{
		return false;
	}

	if (!InventoryWidgetBuilder::ValidateWidgetBlueprintTarget(
		AssetDirectory,
		TEXT("WBP_InventorySlot"),
		UInventorySlotWidget::StaticClass(),
		OutError)
		|| !InventoryWidgetBuilder::ValidateWidgetBlueprintTarget(
			AssetDirectory,
			TEXT("WBP_InventoryMenu"),
			UInventoryMenuWidget::StaticClass(),
			OutError)
		|| !InventoryWidgetBuilder::ValidateWidgetBlueprintTarget(
			AssetDirectory,
			TEXT("WBP_InventoryHotbar"),
			UInventoryHotbarWidget::StaticClass(),
			OutError))
	{
		return false;
	}

	FClassProperty* MenuSlotWidgetClassProperty = FindFProperty<FClassProperty>(
		UInventoryMenuWidget::StaticClass(),
		TEXT("SlotWidgetClass"));
	if (!MenuSlotWidgetClassProperty)
	{
		OutError = TEXT("UInventoryMenuWidget.SlotWidgetClass property was not found during preflight.");
		return false;
	}

	FClassProperty* HotbarSlotWidgetClassProperty = FindFProperty<FClassProperty>(
		UInventoryHotbarWidget::StaticClass(),
		TEXT("SlotWidgetClass"));
	if (!HotbarSlotWidgetClassProperty)
	{
		OutError = TEXT("UInventoryHotbarWidget.SlotWidgetClass property was not found during preflight.");
		return false;
	}

	FClassProperty* SlotTooltipClassProperty = FindFProperty<FClassProperty>(
		UInventorySlotWidget::StaticClass(),
		TEXT("TooltipClass"));
	if (!SlotTooltipClassProperty)
	{
		OutError = TEXT("UInventorySlotWidget.TooltipClass property was not found during preflight.");
		return false;
	}

	UWidgetBlueprint* SlotBlueprint = InventoryWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventorySlot"),
		UInventorySlotWidget::StaticClass(),
		OutError);
	UWidgetBlueprint* MenuBlueprint = InventoryWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventoryMenu"),
		UInventoryMenuWidget::StaticClass(),
		OutError);
	UWidgetBlueprint* HotbarBlueprint = InventoryWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventoryHotbar"),
		UInventoryHotbarWidget::StaticClass(),
		OutError);
	if (!SlotBlueprint || !MenuBlueprint || !HotbarBlueprint)
	{
		return false;
	}

	// 三个目标均已成功加载或创建后，才统一规范化父类；任何 WidgetTree 尚未被替换。
	if (!InventoryWidgetBuilder::NormalizeWidgetBlueprintParent(
		SlotBlueprint,
		UInventorySlotWidget::StaticClass(),
		OutError)
		|| !InventoryWidgetBuilder::NormalizeWidgetBlueprintParent(
			MenuBlueprint,
			UInventoryMenuWidget::StaticClass(),
			OutError)
		|| !InventoryWidgetBuilder::NormalizeWidgetBlueprintParent(
			HotbarBlueprint,
			UInventoryHotbarWidget::StaticClass(),
			OutError))
	{
		return false;
	}

	// 生成类同样在替换 Tree 前验证；损坏资产只返回明确错误，绝不先覆盖其 Designer Tree。
	if (!InventoryWidgetBuilder::CompileAndValidateWidgetBlueprintForTreeRebuild(
		SlotBlueprint,
		UInventorySlotWidget::StaticClass(),
		OutError)
		|| !InventoryWidgetBuilder::CompileAndValidateWidgetBlueprintForTreeRebuild(
			MenuBlueprint,
			UInventoryMenuWidget::StaticClass(),
			OutError)
		|| !InventoryWidgetBuilder::CompileAndValidateWidgetBlueprintForTreeRebuild(
			HotbarBlueprint,
			UInventoryHotbarWidget::StaticClass(),
			OutError))
	{
		return false;
	}

	if (!InventoryWidgetBuilder::BuildSlotTree(SlotBlueprint, Textures.CommonSlotFrame, OutError))
	{
		return false;
	}

	// 所有 Tree 都先完成重建；随后统一编译、统一写入 Class 属性，并且只在全部成功后保存包。
	// 因此任一后续步骤失败时，不会把仅重建了一部分的资产写入磁盘。
	if (!InventoryWidgetBuilder::BuildMenuTree(MenuBlueprint, Textures, OutError))
	{
		return false;
	}

	if (!InventoryWidgetBuilder::BuildHotbarTree(HotbarBlueprint, OutError))
	{
		return false;
	}

	if (!InventoryWidgetBuilder::CompileWidgetBlueprint(SlotBlueprint, OutError)
		|| !InventoryWidgetBuilder::CompileWidgetBlueprint(MenuBlueprint, OutError)
		|| !InventoryWidgetBuilder::CompileWidgetBlueprint(HotbarBlueprint, OutError))
	{
		return false;
	}

	if (!InventoryWidgetBuilder::ConfigureWidgetClassProperty(
		SlotBlueprint,
		SlotTooltipClassProperty,
		TooltipBlueprint->GeneratedClass,
		TEXT("TooltipClass"),
		OutError)
		|| !InventoryWidgetBuilder::ConfigureWidgetClassProperty(
			MenuBlueprint,
			MenuSlotWidgetClassProperty,
			SlotBlueprint->GeneratedClass,
			TEXT("SlotWidgetClass"),
			OutError)
		|| !InventoryWidgetBuilder::ConfigureWidgetClassProperty(
			HotbarBlueprint,
			HotbarSlotWidgetClassProperty,
			SlotBlueprint->GeneratedClass,
			TEXT("SlotWidgetClass"),
			OutError))
	{
		return false;
	}

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.AddUnique(SlotBlueprint->GetOutermost());
	PackagesToSave.AddUnique(MenuBlueprint->GetOutermost());
	PackagesToSave.AddUnique(HotbarBlueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(TEXT("Could not save rebuilt inventory Widget Blueprints under: %s"), *AssetDirectory);
		return false;
	}

	return true;
}
