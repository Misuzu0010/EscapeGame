#if WITH_DEV_AUTOMATION_TESTS

#include "InventoryWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Curves/CurveFloat.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Inventory/UI/InventoryMenuWidget.h"
#include "Inventory/UI/InventorySlotWidget.h"
#include "Inventory/UI/ItemToolTipWidget.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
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
		if (!Blueprint || !Blueprint->WidgetTree) return false;
		const UWidget* Widget = Blueprint->WidgetTree->FindWidget(WidgetName);
		return Widget && Widget->bIsVariable;
	}

	int32 CountWidgetsNamed(const UWidgetBlueprint* Blueprint, const FName WidgetName)
	{
		if (!Blueprint || !Blueprint->WidgetTree) return 0;
		TArray<UWidget*> AllWidgets;
		Blueprint->WidgetTree->GetAllWidgets(AllWidgets);
		int32 Count = 0;
		for (const UWidget* Widget : AllWidgets)
		{
			if (Widget && Widget->GetFName() == WidgetName) ++Count;
		}
		return Count;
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

	TestTrue(TEXT("UI_v2 panel texture is available"), UInventoryWidgetBuilderLibrary::EnsureInventoryFullBackground());

	FString Error;
	const bool bBuilt = UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	const FString TooltipPath = AssetDirectory + TEXT("/WBP_ItemToolTip.WBP_ItemToolTip");
	const FString SlotPath = AssetDirectory + TEXT("/WBP_InventorySlot.WBP_InventorySlot");
	const FString MenuPath = AssetDirectory + TEXT("/WBP_InventoryMenu.WBP_InventoryMenu");
	const FString HotbarPath = AssetDirectory + TEXT("/WBP_HotBar.WBP_HotBar");

	UWidgetBlueprint* TooltipBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *TooltipPath);
	UWidgetBlueprint* SlotBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *SlotPath);
	UWidgetBlueprint* MenuBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *MenuPath);
	UWidgetBlueprint* HotbarBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *HotbarPath);

	TestNotNull(TEXT("Builder creates WBP_ItemToolTip"), TooltipBlueprint);
	TestNotNull(TEXT("Builder creates WBP_InventorySlot"), SlotBlueprint);
	TestNotNull(TEXT("Builder creates WBP_InventoryMenu"), MenuBlueprint);
	TestNotNull(TEXT("Builder creates canonical WBP_HotBar"), HotbarBlueprint);

	if (TooltipBlueprint && TooltipBlueprint->WidgetTree)
	{
		TestTrue(TEXT("Tooltip inherits UItemToolTipWidget"), TooltipBlueprint->ParentClass == UItemToolTipWidget::StaticClass());
		TestTrue(TEXT("Tooltip NameText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(TooltipBlueprint, TEXT("NameText")));
		TestTrue(TEXT("Tooltip DescriptionText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(TooltipBlueprint, TEXT("DescriptionText")));
		TestTrue(TEXT("Tooltip TypeText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(TooltipBlueprint, TEXT("TypeText")));
	}

	if (SlotBlueprint && SlotBlueprint->WidgetTree)
	{
		TestTrue(TEXT("Slot inherits UInventorySlotWidget"), SlotBlueprint->ParentClass == UInventorySlotWidget::StaticClass());
		USizeBox* SlotSizeBox = Cast<USizeBox>(SlotBlueprint->WidgetTree->FindWidget(TEXT("SizeBox_InventorySlot")));
		TestNotNull(TEXT("Slot has fixed size box"), SlotSizeBox);
		if (SlotSizeBox)
		{
			TestEqual(TEXT("Slot width is 96"), SlotSizeBox->GetWidthOverride(), 96.0f);
			TestEqual(TEXT("Slot height is 96"), SlotSizeBox->GetHeightOverride(), 96.0f);
		}
		TestTrue(TEXT("IconImage is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("IconImage")));
		TestTrue(TEXT("CountText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("CountText")));
		TestTrue(TEXT("SlotButton is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("SlotButton")));
		TestTrue(TEXT("Image_RarityFrame is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("Image_RarityFrame")));
		TestTrue(TEXT("Image_MarkStar is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("Image_MarkStar")));
		TestTrue(TEXT("KeyBadgeContainer is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("KeyBadgeContainer")));
		TestTrue(TEXT("KeyBadgeText is bindable"), InventoryWidgetBuilderTest::IsWidgetVariable(SlotBlueprint, TEXT("KeyBadgeText")));
	}

	if (MenuBlueprint && MenuBlueprint->WidgetTree)
	{
		TestTrue(TEXT("Menu inherits UInventoryMenuWidget"), MenuBlueprint->ParentClass == UInventoryMenuWidget::StaticClass());
		USizeBox* DesignSize = Cast<USizeBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("FrameDesignSizeBox")));
		TestNotNull(TEXT("FrameDesignSizeBox exists"), DesignSize);
		if (DesignSize)
		{
			TestEqual(TEXT("Menu reference width is 1920"), DesignSize->GetWidthOverride(), 1920.0f);
			TestEqual(TEXT("Menu reference height is 1080"), DesignSize->GetHeightOverride(), 1080.0f);
		}
		UWrapBox* ItemGrid = Cast<UWrapBox>(MenuBlueprint->WidgetTree->FindWidget(TEXT("ItemGrid")));
		TestNotNull(TEXT("ItemGrid is a WrapBox"), ItemGrid);
		if (ItemGrid)
		{
			TestTrue(TEXT("ItemGrid is bindable"), ItemGrid->bIsVariable);
			TestEqual(TEXT("ItemGrid starts empty"), ItemGrid->GetChildrenCount(), 0);
			TestNotNull(TEXT("ItemGrid is inside InventoryGridScroll"), Cast<UScrollBox>(ItemGrid->GetParent()));
		}
		TestNotNull(TEXT("FooterEquipmentButton exists"), MenuBlueprint->WidgetTree->FindWidget(TEXT("FooterEquipmentButton")));
		TestNotNull(TEXT("FooterCloseButton exists"), MenuBlueprint->WidgetTree->FindWidget(TEXT("FooterCloseButton")));
		TestNotNull(TEXT("InventorySearchInput exists"), MenuBlueprint->WidgetTree->FindWidget(TEXT("InventorySearchInput")));
		TestNotNull(TEXT("InventoryUseButton exists"), MenuBlueprint->WidgetTree->FindWidget(TEXT("InventoryUseButton")));
	}

	if (HotbarBlueprint && HotbarBlueprint->WidgetTree)
	{
		TestTrue(TEXT("HotBar inherits UInventoryHotbarWidget"), HotbarBlueprint->ParentClass == UInventoryHotbarWidget::StaticClass());
		UHorizontalBox* HotbarGrid = Cast<UHorizontalBox>(HotbarBlueprint->WidgetTree->FindWidget(TEXT("HotbarGrid")));
		TestNotNull(TEXT("HotbarGrid exists"), HotbarGrid);
		if (HotbarGrid)
		{
			TestTrue(TEXT("HotbarGrid is bindable"), HotbarGrid->bIsVariable);
			TestEqual(TEXT("HotbarGrid starts empty"), HotbarGrid->GetChildrenCount(), 0);
		}
	}

	FClassProperty* MenuSlotProp = FindFProperty<FClassProperty>(UInventoryMenuWidget::StaticClass(), TEXT("SlotWidgetClass"));
	FClassProperty* HotbarSlotProp = FindFProperty<FClassProperty>(UInventoryHotbarWidget::StaticClass(), TEXT("SlotWidgetClass"));
	FClassProperty* TooltipProp = FindFProperty<FClassProperty>(UInventorySlotWidget::StaticClass(), TEXT("TooltipClass"));
	if (SlotBlueprint && TooltipBlueprint && TooltipProp)
	{
		TestTrue(TEXT("Slot TooltipClass points to WBP_ItemToolTip"),
			Cast<UClass>(TooltipProp->GetPropertyValue_InContainer(SlotBlueprint->GeneratedClass->GetDefaultObject()).Get()) == TooltipBlueprint->GeneratedClass);
	}
	if (SlotBlueprint && MenuBlueprint && MenuSlotProp)
	{
		TestTrue(TEXT("Menu SlotWidgetClass points to WBP_InventorySlot"),
			Cast<UClass>(MenuSlotProp->GetPropertyValue_InContainer(MenuBlueprint->GeneratedClass->GetDefaultObject()).Get()) == SlotBlueprint->GeneratedClass);
	}
	if (SlotBlueprint && HotbarBlueprint && HotbarSlotProp)
	{
		TestTrue(TEXT("HotBar SlotWidgetClass points to WBP_InventorySlot"),
			Cast<UClass>(HotbarSlotProp->GetPropertyValue_InContainer(HotbarBlueprint->GeneratedClass->GetDefaultObject()).Get()) == SlotBlueprint->GeneratedClass);
	}

	// 幂等性校验
	Error.Empty();
	TestTrue(*FString::Printf(TEXT("Builder is idempotent: %s"), *Error),
		UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error));
	MenuBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *MenuPath);
	TestEqual(TEXT("Second build keeps single ItemGrid"), InventoryWidgetBuilderTest::CountWidgetsNamed(MenuBlueprint, TEXT("ItemGrid")), 1);

	InventoryWidgetBuilderTest::CleanupTestAssets(AssetDirectory, { HotbarBlueprint, MenuBlueprint, SlotBlueprint, TooltipBlueprint });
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
	TestFalse(TEXT("Builder rejects directory outside /Game"),
		UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(TEXT("Content/UI/Inventory"), Error));
	TestFalse(TEXT("Invalid directory returns error"), Error.IsEmpty());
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
	UPackage* Package = CreatePackage(*(AssetDirectory + TEXT("/WBP_InventorySlot")));
	if (!Package) return false;

	UObject* IncompatibleTarget = NewObject<UCurveFloat>(Package, TEXT("WBP_InventorySlot"), RF_Public | RF_Standalone);
	FString Error;
	TestFalse(TEXT("Builder rejects non-WidgetBlueprint target"),
		UInventoryWidgetBuilderLibrary::BuildInventoryWidgetsAtPath(AssetDirectory, Error));
	TestTrue(TEXT("Error mentions incompatible type"), Error.Contains(TEXT("incompatible type")));

	InventoryWidgetBuilderTest::CleanupTestAssets(AssetDirectory, { IncompatibleTarget });
	return true;
}

#endif
