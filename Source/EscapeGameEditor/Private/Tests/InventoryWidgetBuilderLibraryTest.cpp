#if WITH_DEV_AUTOMATION_TESTS

#include "InventoryWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Curves/CurveFloat.h"
#include "Engine/Texture2D.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/ItemToolTipWidget.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace InventoryWidgetBuilderTest
{
	void CleanupTestAssets(const FString& AssetDirectory, const TArray<UObject*>& ObjectsToDelete)
	{
		TArray<UObject*> ValidObjects;
		for (UObject* Obj : ObjectsToDelete)
		{
			if (IsValid(Obj))
			{
				ValidObjects.Add(Obj);
			}
		}
		if (!ValidObjects.IsEmpty())
		{
			ObjectTools::ForceDeleteObjects(ValidObjects, false);
		}
		FString DiskDirectory;
		if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDirectory))
		{
			IFileManager::Get().DeleteDirectory(*DiskDirectory, false, true);
		}
	}

	bool IsWidgetVariable(const UWidgetBlueprint* Blueprint, const FName WidgetName)
	{
		if (!Blueprint || !Blueprint->WidgetTree)
		{
			return false;
		}

		const UWidget* Widget = Blueprint->WidgetTree->FindWidget(WidgetName);
		return Widget && Widget->bIsVariable;
	}

	int32 CountWidgetsNamed(const UWidgetBlueprint* Blueprint, const FName WidgetName)
	{
		if (!Blueprint || !Blueprint->WidgetTree)
		{
			return 0;
		}

		TArray<UWidget*> AllWidgets;
		Blueprint->WidgetTree->GetAllWidgets(AllWidgets);

		int32 NameCount = 0;
		for (const UWidget* Widget : AllWidgets)
		{
			if (Widget && Widget->GetFName() == WidgetName)
			{
				++NameCount;
			}
		}

		return NameCount;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInventoryWidgetBuilderTest,
	"EscapeGame.Editor.InventoryWidgetBuilder.BuildsDynamicInventoryWidgets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FInventoryWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/InventoryWidgetBuilder/%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString TooltipPath = TEXT("/Game/UI/Inventory/WBP_ItemToolTip.WBP_ItemToolTip");
	UWidgetBlueprint* TooltipBlueprintBeforeBuild = LoadObject<UWidgetBlueprint>(nullptr, *TooltipPath);
	UWidgetTree* TooltipTreeBeforeBuild = TooltipBlueprintBeforeBuild ? TooltipBlueprintBeforeBuild->WidgetTree : nullptr;
	UWidget* TooltipRootBeforeBuild = TooltipTreeBeforeBuild ? TooltipTreeBeforeBuild->RootWidget : nullptr;
	TestNotNull(TEXT("Existing WBP_ItemToolTip is available before the builder runs"), TooltipBlueprintBeforeBuild);
	TestNotNull(TEXT("Existing WBP_ItemToolTip has a WidgetTree before the builder runs"), TooltipTreeBeforeBuild);
	TestTrue(
		TEXT("Builder imports the complete inventory background texture when needed"),
		UInventoryWidgetBuilderLibrary::EnsureInventoryFullBackground());

	FString Error;
	const bool bBuilt = UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	const FString SlotPath = AssetDirectory + TEXT("/WBP_InventorySlot.WBP_InventorySlot");
	const FString MenuPath = AssetDirectory + TEXT("/WBP_InventoryMenu.WBP_InventoryMenu");
	const FString HotbarPath = AssetDirectory + TEXT("/WBP_InventoryHotbar.WBP_InventoryHotbar");

	UWidgetBlueprint* SlotBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *SlotPath);
	UWidgetBlueprint* MenuBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *MenuPath);
	UWidgetBlueprint* HotbarBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *HotbarPath);
	UWidgetBlueprint* TooltipBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *TooltipPath);

	TestNotNull(TEXT("Builder creates WBP_InventorySlot"), SlotBlueprint);
	TestNotNull(TEXT("Builder creates WBP_InventoryMenu"), MenuBlueprint);
	TestNotNull(TEXT("Builder creates WBP_InventoryHotbar"), HotbarBlueprint);
	TestNotNull(TEXT("Existing WBP_ItemToolTip is available for the slot contract"), TooltipBlueprint);
	if (TooltipBlueprint)
	{
		TestTrue(
			TEXT("Existing tooltip uses UItemToolTipWidget as its parent"),
			TooltipBlueprint->ParentClass == UItemToolTipWidget::StaticClass());
		TestTrue(
			TEXT("Builder does not replace the existing tooltip WidgetTree"),
			TooltipBlueprint->WidgetTree == TooltipTreeBeforeBuild);
		if (TooltipBlueprint->WidgetTree)
		{
			TestTrue(
				TEXT("Builder does not replace the existing tooltip root widget"),
				TooltipBlueprint->WidgetTree->RootWidget == TooltipRootBeforeBuild);
		}
	}

	if (SlotBlueprint)
	{
		TestTrue(
			TEXT("Slot uses UInventorySlotWidget as its parent"),
			SlotBlueprint->ParentClass == UInventorySlotWidget::StaticClass());
		TestTrue(TEXT("Slot has a WidgetTree"), SlotBlueprint->WidgetTree != nullptr);
		if (SlotBlueprint->WidgetTree)
		{
			USizeBox* SlotSizeBox = Cast<USizeBox>(SlotBlueprint->WidgetTree->FindWidget(TEXT("SizeBox_InventorySlot")));
			TestNotNull(TEXT("Slot has a fixed design size container"), SlotSizeBox);
			if (SlotSizeBox)
			{
				TestEqual(TEXT("Slot keeps its fixed width"), SlotSizeBox->GetWidthOverride(), 92.0f);
				TestEqual(TEXT("Slot keeps the frame aspect-ratio height"), SlotSizeBox->GetHeightOverride(), 92.0f * 120.0f / 126.0f);
			}

			TestNotNull(TEXT("Slot IconImage exists"), SlotBlueprint->WidgetTree->FindWidget(TEXT("IconImage")));
			TestNotNull(TEXT("Slot CountText exists"), SlotBlueprint->WidgetTree->FindWidget(TEXT("CountText")));
			TestNotNull(TEXT("Slot SlotButton exists"), SlotBlueprint->WidgetTree->FindWidget(TEXT("SlotButton")));
			TestTrue(TEXT("IconImage is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("IconImage")));
			TestTrue(TEXT("CountText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("CountText")));
			TestTrue(TEXT("SlotButton is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("SlotButton")));

			UImage* IconImage = Cast<UImage>(SlotBlueprint->WidgetTree->FindWidget(TEXT("IconImage")));
			UOverlaySlot* IconSlot = IconImage ? Cast<UOverlaySlot>(IconImage->Slot) : nullptr;
			TestNotNull(TEXT("IconImage has a safe-content overlay slot"), IconSlot);
			if (IconSlot)
			{
				const FMargin IconPadding = IconSlot->GetPadding();
				TestEqual(TEXT("IconImage has left frame safety padding"), IconPadding.Left, 9.0f);
				TestEqual(TEXT("IconImage has top frame safety padding"), IconPadding.Top, 8.0f);
				TestEqual(TEXT("IconImage has right frame safety padding"), IconPadding.Right, 9.0f);
				TestEqual(TEXT("IconImage has bottom frame safety padding"), IconPadding.Bottom, 8.0f);
			}

			UTextBlock* CountText = Cast<UTextBlock>(SlotBlueprint->WidgetTree->FindWidget(TEXT("CountText")));
			UOverlaySlot* CountSlot = CountText ? Cast<UOverlaySlot>(CountText->Slot) : nullptr;
			TestNotNull(TEXT("CountText has a fixed lower-right overlay slot"), CountSlot);
			if (CountSlot)
			{
				TestTrue(TEXT("CountText stays aligned to the right"), CountSlot->GetHorizontalAlignment() == HAlign_Right);
				TestTrue(TEXT("CountText stays aligned to the bottom"), CountSlot->GetVerticalAlignment() == VAlign_Bottom);
				const FMargin CountPadding = CountSlot->GetPadding();
				TestEqual(TEXT("CountText has fixed right padding"), CountPadding.Right, 8.0f);
				TestEqual(TEXT("CountText has fixed bottom padding"), CountPadding.Bottom, 5.0f);
			}
		}
	}

	if (MenuBlueprint)
	{
		TestTrue(
			TEXT("Menu uses UInventoryMenuWidget as its parent"),
			MenuBlueprint->ParentClass == UInventoryMenuWidget::StaticClass());
		TestTrue(TEXT("Menu has a WidgetTree"), MenuBlueprint->WidgetTree != nullptr);
		if (MenuBlueprint->WidgetTree)
		{
			USizeBox* FrameDesignSizeBox = Cast<USizeBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("FrameDesignSizeBox")));
			TestNotNull(TEXT("FrameDesignSizeBox exists"), FrameDesignSizeBox);
			if (FrameDesignSizeBox)
			{
				TestEqual(TEXT("Complete menu background keeps its native design width"), FrameDesignSizeBox->GetWidthOverride(), 1518.0f);
				TestEqual(TEXT("Complete menu background keeps its native design height"), FrameDesignSizeBox->GetHeightOverride(), 881.0f);
			}

			UWrapBox* ItemGrid = Cast<UWrapBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("ItemGrid")));
			TestNotNull(TEXT("ItemGrid is a WrapBox"), ItemGrid);
			if (ItemGrid)
			{
				TestTrue(TEXT("ItemGrid is bindable"), ItemGrid->bIsVariable);
				TestTrue(TEXT("ItemGrid centers its six-slot layout"), ItemGrid->GetHorizontalAlignment() == HAlign_Center);
				TestEqual(TEXT("ItemGrid keeps horizontal slot spacing"), ItemGrid->GetInnerSlotPadding().X, 8.0);
				TestEqual(TEXT("ItemGrid keeps vertical slot spacing"), ItemGrid->GetInnerSlotPadding().Y, 8.0);
				TestEqual(TEXT("Builder does not pre-create fixed inventory slots"), ItemGrid->GetChildrenCount(), 0);
			}

			UScaleBox* FrameScaleBox = Cast<UScaleBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("FrameScaleBox")));
			TestNotNull(TEXT("FrameScaleBox exists"), FrameScaleBox);
			if (FrameScaleBox)
			{
				TestEqual(TEXT("Decorated menu frame scales to fit"), FrameScaleBox->GetStretch(), EStretch::ScaleToFit);
				UCanvasPanelSlot* FrameScaleSlot = Cast<UCanvasPanelSlot>(FrameScaleBox->Slot);
				TestNotNull(TEXT("Decorated menu frame has a full-screen canvas slot"), FrameScaleSlot);
				if (FrameScaleSlot)
				{
					const FAnchors FrameAnchors = FrameScaleSlot->GetAnchors();
					TestEqual(TEXT("Decorated menu frame starts at the viewport left edge"), FrameAnchors.Minimum.X, 0.0);
					TestEqual(TEXT("Decorated menu frame starts at the viewport top edge"), FrameAnchors.Minimum.Y, 0.0);
					TestEqual(TEXT("Decorated menu frame reaches the viewport right edge"), FrameAnchors.Maximum.X, 1.0);
					TestEqual(TEXT("Decorated menu frame reaches the viewport bottom edge"), FrameAnchors.Maximum.Y, 1.0);
				}
				UScaleBoxSlot* FrameContentSlot = Cast<UScaleBoxSlot>(FrameScaleBox->GetContentSlot());
				TestNotNull(TEXT("Decorated menu frame has a ScaleBox content slot"), FrameContentSlot);
				if (FrameContentSlot)
				{
					TestTrue(TEXT("Decorated menu frame is horizontally centered"), FrameContentSlot->GetHorizontalAlignment() == HAlign_Center);
					TestTrue(TEXT("Decorated menu frame is vertically centered"), FrameContentSlot->GetVerticalAlignment() == VAlign_Center);
				}
			}

			UWidget* Backdrop = MenuBlueprint->WidgetTree->FindWidget(TEXT("Backdrop"));
			UCanvasPanelSlot* BackdropSlot = Backdrop ? Cast<UCanvasPanelSlot>(Backdrop->Slot) : nullptr;
			TestNotNull(TEXT("Backdrop has a full-screen canvas slot"), BackdropSlot);
			if (BackdropSlot)
			{
				const FAnchors BackdropAnchors = BackdropSlot->GetAnchors();
				TestEqual(TEXT("Backdrop starts at the viewport left edge"), BackdropAnchors.Minimum.X, 0.0);
				TestEqual(TEXT("Backdrop starts at the viewport top edge"), BackdropAnchors.Minimum.Y, 0.0);
				TestEqual(TEXT("Backdrop reaches the viewport right edge"), BackdropAnchors.Maximum.X, 1.0);
				TestEqual(TEXT("Backdrop reaches the viewport bottom edge"), BackdropAnchors.Maximum.Y, 1.0);
			}

			UImage* MenuFullBackgroundImage = Cast<UImage>(MenuBlueprint->WidgetTree->FindWidget(TEXT("MenuFullBackgroundImage")));
			UTexture2D* MenuFullBackgroundTexture = LoadObject<UTexture2D>(
				nullptr,
				TEXT("/Game/UI/Inventory/Components/T_inventory_kit.T_inventory_kit"));
			TestNotNull(TEXT("MenuFullBackgroundImage exists"), MenuFullBackgroundImage);
			TestNotNull(TEXT("Complete menu background texture exists"), MenuFullBackgroundTexture);
			if (MenuFullBackgroundImage && MenuFullBackgroundTexture)
			{
				TestTrue(
					TEXT("MenuFullBackgroundImage uses T_inventory_kit"),
					MenuFullBackgroundImage->GetBrush().GetResourceObject() == MenuFullBackgroundTexture);
				TestEqual(TEXT("Complete menu brush keeps source width"), MenuFullBackgroundImage->GetBrush().ImageSize.X, 1518.0f);
				TestEqual(TEXT("Complete menu brush keeps source height"), MenuFullBackgroundImage->GetBrush().ImageSize.Y, 881.0f);

				UCanvasPanelSlot* BackgroundSlot = Cast<UCanvasPanelSlot>(MenuFullBackgroundImage->Slot);
				TestNotNull(TEXT("Complete menu background has a canvas slot"), BackgroundSlot);
				if (BackgroundSlot)
				{
					TestEqual(TEXT("Complete menu background width matches source art"), BackgroundSlot->GetSize().X, 1518.0);
					TestEqual(TEXT("Complete menu background height matches source art"), BackgroundSlot->GetSize().Y, 881.0);
				}
			}

			const TArray<FName> ReplacedStaticWidgetNames = {
				TEXT("MenuFrameImage"),
				TEXT("SidebarWeightBar"),
				TEXT("SidebarSortVisual"),
				TEXT("SidebarRarityVisual"),
				TEXT("SidebarRecentVisual"),
				TEXT("SidebarLockedVisual"),
				TEXT("CategoryWeaponsVisual"),
				TEXT("CategoryConsumablesVisual"),
				TEXT("CategoryMaterialsVisual"),
				TEXT("CategoryQuestItemsVisual"),
				TEXT("CategoryMiscVisual"),
				TEXT("SearchFieldVisual"),
				TEXT("FilterButtonVisual"),
				TEXT("DetailPanelVisual")
			};
			for (const FName WidgetName : ReplacedStaticWidgetNames)
			{
				TestNull(
					*FString::Printf(TEXT("Complete background replaces %s"), *WidgetName.ToString()),
					MenuBlueprint->WidgetTree->FindWidget(WidgetName));
			}

			const TArray<FName> FooterButtonNames = {
				TEXT("FooterSortButton"),
				TEXT("FooterSplitButton"),
				TEXT("FooterDiscardButton"),
				TEXT("FooterMarkButton"),
				TEXT("FooterCloseButton")
			};
			const TArray<FVector2D> ExpectedFooterPositions = {
				FVector2D(323.0f, 774.0f),
				FVector2D(540.0f, 774.0f),
				FVector2D(756.0f, 774.0f),
				FVector2D(972.0f, 774.0f),
				FVector2D(1188.0f, 774.0f)
			};
			const TArray<FVector2D> ExpectedFooterSizes = {
				FVector2D(200.0f, 56.0f),
				FVector2D(192.0f, 56.0f),
				FVector2D(189.0f, 56.0f),
				FVector2D(191.0f, 56.0f),
				FVector2D(188.0f, 56.0f)
			};

			for (int32 FooterIndex = 0; FooterIndex < FooterButtonNames.Num(); ++FooterIndex)
			{
				const FName FooterButtonName = FooterButtonNames[FooterIndex];
				UButton* FooterButton = Cast<UButton>(MenuBlueprint->WidgetTree->FindWidget(FooterButtonName));
				TestNotNull(*FString::Printf(TEXT("%s exists"), *FooterButtonName.ToString()), FooterButton);
				if (FooterButton)
				{
					TestFalse(*FString::Printf(TEXT("%s is disabled until a future UI contract exists"), *FooterButtonName.ToString()), FooterButton->GetIsEnabled());
					TestFalse(*FString::Printf(TEXT("%s has no business click binding"), *FooterButtonName.ToString()), FooterButton->OnClicked.IsBound());
					TestNull(
						*FString::Printf(TEXT("%s does not redraw a second static button texture"), *FooterButtonName.ToString()),
						FooterButton->GetStyle().Disabled.GetResourceObject());
					TestNull(
						*FString::Printf(TEXT("%s has no normal-state texture"), *FooterButtonName.ToString()),
						FooterButton->GetStyle().Normal.GetResourceObject());
					TestNull(
						*FString::Printf(TEXT("%s has no hover-state texture"), *FooterButtonName.ToString()),
						FooterButton->GetStyle().Hovered.GetResourceObject());
					TestNull(
						*FString::Printf(TEXT("%s has no pressed-state texture"), *FooterButtonName.ToString()),
						FooterButton->GetStyle().Pressed.GetResourceObject());

					UCanvasPanelSlot* FooterSlot = Cast<UCanvasPanelSlot>(FooterButton->Slot);
					TestNotNull(*FString::Printf(TEXT("%s has a canvas slot"), *FooterButtonName.ToString()), FooterSlot);
					if (FooterSlot)
					{
						TestEqual(*FString::Printf(TEXT("%s horizontal position matches the complete background"), *FooterButtonName.ToString()), FooterSlot->GetPosition().X, ExpectedFooterPositions[FooterIndex].X);
						TestEqual(*FString::Printf(TEXT("%s vertical position matches the complete background"), *FooterButtonName.ToString()), FooterSlot->GetPosition().Y, ExpectedFooterPositions[FooterIndex].Y);
						TestEqual(*FString::Printf(TEXT("%s width matches the complete background"), *FooterButtonName.ToString()), FooterSlot->GetSize().X, ExpectedFooterSizes[FooterIndex].X);
						TestEqual(*FString::Printf(TEXT("%s height matches the complete background"), *FooterButtonName.ToString()), FooterSlot->GetSize().Y, ExpectedFooterSizes[FooterIndex].Y);
					}
				}
			}

			if (ItemGrid)
			{
				UCanvasPanelSlot* ItemGridSlot = Cast<UCanvasPanelSlot>(ItemGrid->Slot);
				TestNotNull(TEXT("ItemGrid has a canvas slot"), ItemGridSlot);
				if (ItemGridSlot)
				{
					TestEqual(TEXT("ItemGrid keeps the verified horizontal position"), ItemGridSlot->GetPosition().X, 436.0);
					TestEqual(TEXT("ItemGrid keeps the verified vertical position"), ItemGridSlot->GetPosition().Y, 248.0);
					TestEqual(TEXT("ItemGrid keeps six-slot design width"), ItemGridSlot->GetSize().X, 600.0);
					TestEqual(TEXT("ItemGrid keeps five-row design height"), ItemGridSlot->GetSize().Y, 480.0);
				}
			}
		}
	}

	if (HotbarBlueprint)
	{
		TestTrue(
			TEXT("Hotbar uses UInventoryHotbarWidget as its parent"),
			HotbarBlueprint->ParentClass == UInventoryHotbarWidget::StaticClass());
		TestTrue(TEXT("Hotbar has a WidgetTree"), HotbarBlueprint->WidgetTree != nullptr);
		if (HotbarBlueprint->WidgetTree)
		{
			USizeBox* HotbarRootSizeBox = Cast<USizeBox>(HotbarBlueprint->WidgetTree->FindWidget(TEXT("HotbarRootSizeBox")));
			TestNotNull(TEXT("Hotbar has a fixed-size root"), HotbarRootSizeBox);
			if (HotbarRootSizeBox)
			{
				TestEqual(TEXT("Hotbar width keeps five slot widths"), HotbarRootSizeBox->GetWidthOverride(), 460.0f);
				TestEqual(TEXT("Hotbar height matches the non-stretched slot frame"), HotbarRootSizeBox->GetHeightOverride(), 92.0f * 120.0f / 126.0f);
			}

			UHorizontalBox* HotbarGrid = Cast<UHorizontalBox>(HotbarBlueprint->WidgetTree->FindWidget(TEXT("HotbarGrid")));
			TestNotNull(TEXT("HotbarGrid is a HorizontalBox"), HotbarGrid);
			if (HotbarGrid)
			{
				TestTrue(TEXT("HotbarGrid is bindable"), HotbarGrid->bIsVariable);
				TestEqual(TEXT("Builder does not pre-create fixed hotbar slots"), HotbarGrid->GetChildrenCount(), 0);
			}
		}
	}

	FClassProperty* MenuSlotClassProperty = FindFProperty<FClassProperty>(
		UInventoryMenuWidget::StaticClass(),
		TEXT("SlotWidgetClass"));
	FClassProperty* HotbarSlotClassProperty = FindFProperty<FClassProperty>(
		UInventoryHotbarWidget::StaticClass(),
		TEXT("SlotWidgetClass"));
	FClassProperty* TooltipClassProperty = FindFProperty<FClassProperty>(
		UInventorySlotWidget::StaticClass(),
		TEXT("TooltipClass"));
	TestNotNull(TEXT("Inventory menu SlotWidgetClass property exists"), MenuSlotClassProperty);
	TestNotNull(TEXT("Inventory hotbar SlotWidgetClass property exists"), HotbarSlotClassProperty);
	TestNotNull(TEXT("Inventory slot TooltipClass property exists"), TooltipClassProperty);

	if (SlotBlueprint && SlotBlueprint->GeneratedClass && TooltipBlueprint && TooltipBlueprint->GeneratedClass && TooltipClassProperty)
	{
		const UClass* ConfiguredTooltipClass = Cast<UClass>(TooltipClassProperty->GetPropertyValue_InContainer(
			SlotBlueprint->GeneratedClass->GetDefaultObject()).Get());
		TestTrue(
			TEXT("Slot TooltipClass points to WBP_ItemToolTip"),
			ConfiguredTooltipClass == TooltipBlueprint->GeneratedClass);
	}

	if (SlotBlueprint && SlotBlueprint->GeneratedClass && MenuBlueprint && MenuBlueprint->GeneratedClass && MenuSlotClassProperty)
	{
		const UClass* ConfiguredMenuSlotClass = Cast<UClass>(MenuSlotClassProperty->GetPropertyValue_InContainer(
			MenuBlueprint->GeneratedClass->GetDefaultObject()).Get());
		TestTrue(
			TEXT("Menu SlotWidgetClass points to WBP_InventorySlot"),
			ConfiguredMenuSlotClass == SlotBlueprint->GeneratedClass);
	}

	if (SlotBlueprint && SlotBlueprint->GeneratedClass && HotbarBlueprint && HotbarBlueprint->GeneratedClass && HotbarSlotClassProperty)
	{
		const UClass* ConfiguredHotbarSlotClass = Cast<UClass>(HotbarSlotClassProperty->GetPropertyValue_InContainer(
			HotbarBlueprint->GeneratedClass->GetDefaultObject()).Get());
		TestTrue(
			TEXT("Hotbar SlotWidgetClass points to WBP_InventorySlot"),
			ConfiguredHotbarSlotClass == SlotBlueprint->GeneratedClass);
	}

	Error.Empty();
	const bool bRebuilt = UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("Builder is idempotent: %s"), *Error), bRebuilt);

	// 第二次重建后按对象路径重新获取三个资产，并分别确认三棵 Tree 没有追加控件。
	SlotBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *SlotPath);
	MenuBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *MenuPath);
	HotbarBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *HotbarPath);
	TestNotNull(TEXT("Slot is retrievable after a second build"), SlotBlueprint);
	TestNotNull(TEXT("Menu is retrievable after a second build"), MenuBlueprint);
	TestNotNull(TEXT("Hotbar is retrievable after a second build"), HotbarBlueprint);
	if (SlotBlueprint && SlotBlueprint->WidgetTree)
	{
		TestEqual(
			TEXT("Second build creates exactly one SlotButton"),
			InventoryWidgetBuilderTest::CountWidgetsNamed(SlotBlueprint, TEXT("SlotButton")),
			1);
		TestEqual(
			TEXT("Second build creates exactly one IconImage"),
			InventoryWidgetBuilderTest::CountWidgetsNamed(SlotBlueprint, TEXT("IconImage")),
			1);
		TestEqual(
			TEXT("Second build creates exactly one CountText"),
			InventoryWidgetBuilderTest::CountWidgetsNamed(SlotBlueprint, TEXT("CountText")),
			1);
	}
	if (MenuBlueprint && MenuBlueprint->WidgetTree)
	{
		UWrapBox* ItemGrid = Cast<UWrapBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("ItemGrid")));
		TestNotNull(TEXT("ItemGrid remains after a second build"), ItemGrid);
		if (ItemGrid)
		{
			TestEqual(TEXT("Second build keeps ItemGrid empty"), ItemGrid->GetChildrenCount(), 0);
		}
		TestEqual(
			TEXT("Second build creates exactly one ItemGrid"),
			InventoryWidgetBuilderTest::CountWidgetsNamed(MenuBlueprint, TEXT("ItemGrid")),
			1);
	}
	if (HotbarBlueprint && HotbarBlueprint->WidgetTree)
	{
		UHorizontalBox* HotbarGrid = Cast<UHorizontalBox>(HotbarBlueprint->WidgetTree->FindWidget(TEXT("HotbarGrid")));
		TestNotNull(TEXT("HotbarGrid remains after a second build"), HotbarGrid);
		if (HotbarGrid)
		{
			TestEqual(TEXT("Second build keeps HotbarGrid empty"), HotbarGrid->GetChildrenCount(), 0);
		}
		TestEqual(
			TEXT("Second build creates exactly one HotbarGrid"),
			InventoryWidgetBuilderTest::CountWidgetsNamed(HotbarBlueprint, TEXT("HotbarGrid")),
			1);
	}

	InventoryWidgetBuilderTest::CleanupTestAssets(AssetDirectory, {HotbarBlueprint, MenuBlueprint, SlotBlueprint});

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInventoryWidgetBuilderInvalidDirectoryTest,
	"EscapeGame.Editor.InventoryWidgetBuilder.RejectsInvalidAssetDirectory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FInventoryWidgetBuilderInvalidDirectoryTest::RunTest(const FString& Parameters)
{
	FString Error;
	TestFalse(
		TEXT("Builder rejects a directory outside /Game"),
		UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(TEXT("Content/UI/Inventory"), Error));
	TestFalse(TEXT("Invalid directory provides an error"), Error.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInventoryWidgetBuilderIncompatibleTargetTest,
	"EscapeGame.Editor.InventoryWidgetBuilder.RejectsIncompatibleTargetType",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FInventoryWidgetBuilderIncompatibleTargetTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/InventoryWidgetBuilderIncompatibleTarget/%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString IncompatiblePackageName = AssetDirectory + TEXT("/WBP_InventorySlot");
	UPackage* Package = CreatePackage(*IncompatiblePackageName);
	TestNotNull(TEXT("Creates an incompatible target test package"), Package);
	if (!Package)
	{
		return false;
	}

	UObject* IncompatibleTarget = NewObject<UCurveFloat>(
		Package,
		TEXT("WBP_InventorySlot"),
		RF_Public | RF_Standalone);
	TestNotNull(TEXT("Creates a non-WidgetBlueprint target object"), IncompatibleTarget);

	FString Error;
	TestFalse(
		TEXT("Builder rejects a target object that is not a Widget Blueprint"),
		UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error));
	TestTrue(
		TEXT("Incompatible target error identifies the object type problem"),
		Error.Contains(TEXT("incompatible type")));

	InventoryWidgetBuilderTest::CleanupTestAssets(AssetDirectory, {IncompatibleTarget});

	return true;
}

#endif
