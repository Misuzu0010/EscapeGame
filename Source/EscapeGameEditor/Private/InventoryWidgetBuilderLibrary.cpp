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
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/ItemToolTipWidget.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/Paths.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "WidgetBlueprint.h"

namespace InventoryWidgetBuilder
{
	const TCHAR* ContextLabel = TEXT("inventory UI");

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
	const TCHAR* FullMenuTextureRelativeSourcePath =
		TEXT("SourceArt/UI/Inventory/inventory_kit.png");
	const TCHAR* CommonSlotFrameTexturePath =
		TEXT("/Game/UI/Inventory/Components/slot_frames/T_slot_frame_04_common.T_slot_frame_04_common");
	const TCHAR* TooltipWidgetBlueprintPath =
		TEXT("/Game/UI/Inventory/WBP_ItemToolTip.WBP_ItemToolTip");

	struct FInventoryTextures
	{
		TObjectPtr<UTexture2D> FullMenu;
		TObjectPtr<UTexture2D> CommonSlotFrame;
	};

	bool EnsureFullMenuTexture(FString& OutError)
	{
		if (LoadObject<UTexture2D>(nullptr, FullMenuTexturePath))
		{
			return true;
		}

		// 仅从工程内 SourceArt 相对路径查找可选源文件，避免任何个人绝对磁盘路径依赖。
		const FString ProjectRelativeSourcePath = FPaths::ConvertRelativePathToFull(
			FPaths::Combine(FPaths::ProjectDir(), FullMenuTextureRelativeSourcePath));
		if (!IFileManager::Get().FileExists(*ProjectRelativeSourcePath))
		{
			OutError = FString::Printf(
				TEXT("Complete inventory background is missing. Expected imported asset %s or optional project-relative source PNG %s. Import T_inventory_kit into /Game/UI/Inventory/Components or place inventory_kit.png under SourceArt/UI/Inventory/."),
				FullMenuTexturePath,
				*ProjectRelativeSourcePath);
			return false;
		}

		UAssetImportTask* ImportTask = NewObject<UAssetImportTask>();
		ImportTask->Filename = ProjectRelativeSourcePath;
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
				*ProjectRelativeSourcePath,
				FullMenuTexturePath);
			return false;
		}

		return true;
	}

	bool LoadRequiredTextures(FInventoryTextures& OutTextures, FString& OutError)
	{
		OutTextures.FullMenu = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			FullMenuTexturePath,
			OutError,
			ContextLabel);
		OutTextures.CommonSlotFrame = OutTextures.FullMenu
			? EscapeWidgetBuilderUtils::LoadRequiredTexture(
				CommonSlotFrameTexturePath,
				OutError,
				ContextLabel)
			: nullptr;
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

	UImage* MakeImage(UWidgetTree* WidgetTree, const FName Name, UTexture2D* Texture)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->SetBrush(EscapeWidgetBuilderUtils::MakeTextureBrush(Texture));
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

	bool BuildSlotTree(UWidgetBlueprint* Blueprint, UTexture2D* CommonSlotFrame, FString& OutError)
	{
		if (!Blueprint || !CommonSlotFrame)
		{
			OutError = TEXT("Inventory slot build received an invalid Blueprint or common slot frame texture.");
			return false;
		}

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_InventorySlot"));
		Root->SetWidthOverride(SlotWidth);
		Root->SetHeightOverride(SlotHeight);
		WidgetTree->RootWidget = Root;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_InventorySlot"));
		Root->SetContent(Overlay);

		UButton* SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SlotButton"));
		SlotButton->bIsVariable = true;
		FButtonStyle Style = SlotButton->GetStyle();
		Style.Normal = EscapeWidgetBuilderUtils::MakeTextureBrush(CommonSlotFrame, ESlateBrushDrawType::Image, FMargin(0.0f), FLinearColor::White);
		Style.Hovered = EscapeWidgetBuilderUtils::MakeTextureBrush(CommonSlotFrame, ESlateBrushDrawType::Image, FMargin(0.0f), FLinearColor(0.82f, 0.92f, 1.0f, 1.0f));
		Style.Pressed = EscapeWidgetBuilderUtils::MakeTextureBrush(CommonSlotFrame, ESlateBrushDrawType::Image, FMargin(0.0f), FLinearColor(0.66f, 0.76f, 0.90f, 1.0f));
		Style.Disabled = EscapeWidgetBuilderUtils::MakeTextureBrush(CommonSlotFrame, ESlateBrushDrawType::Image, FMargin(0.0f), FLinearColor(0.55f, 0.55f, 0.55f, 1.0f));
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		SlotButton->SetStyle(Style);
		EscapeWidgetBuilderUtils::FillOverlaySlot(Overlay->AddChildToOverlay(SlotButton));

		UImage* IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		IconImage->bIsVariable = true;
		IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(
			Overlay->AddChildToOverlay(IconImage),
			FMargin(9.0f, 8.0f, 9.0f, 8.0f));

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
		Button->SetStyle(EscapeWidgetBuilderUtils::MakeTransparentButtonStyle(false));
		Button->SetIsEnabled(false);
		EscapeWidgetBuilderUtils::AddToCanvas(Canvas, Button, Position, Size, 3);
		return Button;
	}

	bool BuildMenuTree(UWidgetBlueprint* Blueprint, const FInventoryTextures& Textures, FString& OutError)
	{
		if (!Blueprint || !Textures.FullMenu || !Textures.CommonSlotFrame)
		{
			OutError = TEXT("Inventory menu build received an invalid Blueprint or texture set.");
			return false;
		}

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FullScreenCanvas"));
		WidgetTree->RootWidget = Root;

		UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Backdrop->SetBrush(FSlateColorBrush(FLinearColor(0.01f, 0.03f, 0.08f, 0.86f)));
		EscapeWidgetBuilderUtils::AddFillToCanvas(Root, Backdrop);

		UScaleBox* FrameScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("FrameScaleBox"));
		FrameScaleBox->SetStretch(EStretch::ScaleToFit);
		EscapeWidgetBuilderUtils::AddFillToCanvas(Root, FrameScaleBox);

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
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			MakeImage(WidgetTree, TEXT("MenuFullBackgroundImage"), Textures.FullMenu),
			FVector2D::ZeroVector,
			FVector2D(MenuDesignWidth, MenuDesignHeight),
			0);
		EscapeWidgetBuilderUtils::AddToCanvas(
			FrameCanvas,
			MakeText(WidgetTree, TEXT("TitleText"), TEXT("背包"), 34),
			FVector2D(521.0f, 69.0f),
			FVector2D(476.0f, 52.0f),
			2);

		UWrapBox* ItemGrid = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(), TEXT("ItemGrid"));
		ItemGrid->bIsVariable = true;
		ItemGrid->SetInnerSlotPadding(FVector2D(8.0f, 8.0f));
		ItemGrid->SetHorizontalAlignment(HAlign_Center);
		EscapeWidgetBuilderUtils::AddToCanvas(FrameCanvas, ItemGrid, FVector2D(436.0f, 248.0f), FVector2D(600.0f, 480.0f), 3);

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

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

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
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory,
		TEXT("inventory widget"),
		OutError))
	{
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

	if (!EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(
		AssetDirectory,
		TEXT("WBP_InventorySlot"),
		UInventorySlotWidget::StaticClass(),
		OutError,
		TEXT("Inventory"))
		|| !EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(
			AssetDirectory,
			TEXT("WBP_InventoryMenu"),
			UInventoryMenuWidget::StaticClass(),
			OutError,
			TEXT("Inventory"))
		|| !EscapeWidgetBuilderUtils::ValidateWidgetBlueprintTarget(
			AssetDirectory,
			TEXT("WBP_InventoryHotbar"),
			UInventoryHotbarWidget::StaticClass(),
			OutError,
			TEXT("Inventory")))
	{
		return false;
	}

	FClassProperty* MenuSlotWidgetClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventoryMenuWidget::StaticClass(),
		TEXT("SlotWidgetClass"),
		OutError);
	if (!MenuSlotWidgetClassProperty)
	{
		return false;
	}

	FClassProperty* HotbarSlotWidgetClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventoryHotbarWidget::StaticClass(),
		TEXT("SlotWidgetClass"),
		OutError);
	if (!HotbarSlotWidgetClassProperty)
	{
		return false;
	}

	FClassProperty* SlotTooltipClassProperty = EscapeWidgetBuilderUtils::FindRequiredClassProperty(
		UInventorySlotWidget::StaticClass(),
		TEXT("TooltipClass"),
		OutError);
	if (!SlotTooltipClassProperty)
	{
		return false;
	}

	UWidgetBlueprint* SlotBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventorySlot"),
		UInventorySlotWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Defer);
	UWidgetBlueprint* MenuBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventoryMenu"),
		UInventoryMenuWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Defer);
	UWidgetBlueprint* HotbarBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_InventoryHotbar"),
		UInventoryHotbarWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Defer);
	if (!SlotBlueprint || !MenuBlueprint || !HotbarBlueprint)
	{
		return false;
	}

	// 三个目标均已成功加载或创建后，才统一规范化父类；任何 WidgetTree 尚未被替换。
	if (!EscapeWidgetBuilderUtils::NormalizeWidgetBlueprintParent(
		SlotBlueprint,
		UInventorySlotWidget::StaticClass(),
		OutError)
		|| !EscapeWidgetBuilderUtils::NormalizeWidgetBlueprintParent(
			MenuBlueprint,
			UInventoryMenuWidget::StaticClass(),
			OutError)
		|| !EscapeWidgetBuilderUtils::NormalizeWidgetBlueprintParent(
			HotbarBlueprint,
			UInventoryHotbarWidget::StaticClass(),
			OutError))
	{
		return false;
	}

	// 生成类同样在替换 Tree 前验证；损坏资产只返回明确错误，绝不先覆盖其 Designer Tree。
	if (!EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
		SlotBlueprint,
		GetNameSafe(SlotBlueprint),
		OutError,
		UInventorySlotWidget::StaticClass())
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			MenuBlueprint,
			GetNameSafe(MenuBlueprint),
			OutError,
			UInventoryMenuWidget::StaticClass())
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			HotbarBlueprint,
			GetNameSafe(HotbarBlueprint),
			OutError,
			UInventoryHotbarWidget::StaticClass()))
	{
		return false;
	}

	if (!InventoryWidgetBuilder::BuildSlotTree(SlotBlueprint, Textures.CommonSlotFrame, OutError)
		|| !InventoryWidgetBuilder::BuildMenuTree(MenuBlueprint, Textures, OutError)
		|| !InventoryWidgetBuilder::BuildHotbarTree(HotbarBlueprint, OutError))
	{
		return false;
	}

	// 所有 Tree 都先完成重建；随后统一编译、统一写入 Class 属性，并且只在全部成功后保存包。
	// 因此任一后续步骤失败时，不会把仅重建了一部分的资产写入磁盘。
	if (!EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
		SlotBlueprint,
		GetNameSafe(SlotBlueprint),
		OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			MenuBlueprint,
			GetNameSafe(MenuBlueprint),
			OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			HotbarBlueprint,
			GetNameSafe(HotbarBlueprint),
			OutError))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::SetWidgetClassProperty(
		SlotBlueprint,
		SlotTooltipClassProperty,
		TooltipBlueprint->GeneratedClass,
		TEXT("TooltipClass"),
		OutError)
		|| !EscapeWidgetBuilderUtils::SetWidgetClassProperty(
			MenuBlueprint,
			MenuSlotWidgetClassProperty,
			SlotBlueprint->GeneratedClass,
			TEXT("SlotWidgetClass"),
			OutError)
		|| !EscapeWidgetBuilderUtils::SetWidgetClassProperty(
			HotbarBlueprint,
			HotbarSlotWidgetClassProperty,
			SlotBlueprint->GeneratedClass,
			TEXT("SlotWidgetClass"),
			OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ SlotBlueprint, MenuBlueprint, HotbarBlueprint },
		AssetDirectory,
		TEXT("rebuilt inventory"),
		OutError);
}
