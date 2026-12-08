#if WITH_DEV_AUTOMATION_TESTS

#include "CharacterAttributesWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Equipment/EscapeEquipmentTypes.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UI/CharacterAttributeRowWidget.h"
#include "UI/CharacterAttributesMenuWidget.h"
#include "UI/CharacterEquipmentSlotWidget.h"
#include "WidgetBlueprint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCharacterAttributesWidgetBuilderContractTest,
	"EscapeGame.UI.CharacterAttributes.BuilderContractExists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FCharacterAttributesWidgetBuilderContractTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/CharacterAttributes_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UCharacterAttributesWidgetBuilderLibrary::BuildCharacterAttributesWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("CharacterAttributes builder succeeds: %s"), *Error), bBuilt);

	UWidgetBlueprint* SlotBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_EquipmentSlot.WBP_EquipmentSlot")));
	UWidgetBlueprint* RowBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_AttributeRow.WBP_AttributeRow")));
	UWidgetBlueprint* MenuBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_CharacterAttributesMenu.WBP_CharacterAttributesMenu")));
	TestNotNull(TEXT("Creates WBP_EquipmentSlot"), SlotBP);
	TestNotNull(TEXT("Creates WBP_AttributeRow"), RowBP);
	TestNotNull(TEXT("Creates WBP_CharacterAttributesMenu"), MenuBP);

	if (SlotBP && SlotBP->WidgetTree)
	{
		TestTrue(TEXT("Slot inherits UCharacterEquipmentSlotWidget"), SlotBP->ParentClass == UCharacterEquipmentSlotWidget::StaticClass());
		TestNotNull(TEXT("Slot has Button_Slot"), SlotBP->WidgetTree->FindWidget(TEXT("Button_Slot")));
		TestNotNull(TEXT("Slot has Image_LockedOverlay"), SlotBP->WidgetTree->FindWidget(TEXT("Image_LockedOverlay")));
		TestNotNull(TEXT("Slot has Image_RarityFrame"), SlotBP->WidgetTree->FindWidget(TEXT("Image_RarityFrame")));
	}

	if (MenuBP && MenuBP->WidgetTree)
	{
		TestTrue(TEXT("Menu inherits UCharacterAttributesMenuWidget"), MenuBP->ParentClass == UCharacterAttributesMenuWidget::StaticClass());
		const TArray<FName> RequiredBindWidgets = {
			TEXT("Button_Close"),
			TEXT("Button_NavInventory"),
			TEXT("Button_NavQuest"),
			TEXT("AttackPowerNum"),
			TEXT("LifeNum"),
			TEXT("AttackNum"),
			TEXT("DefenseNum"),
			TEXT("CirtNum"),
			TEXT("CritDamageNum"),
			TEXT("Image_CharacterPortrait")
		};
		for (const FName Name : RequiredBindWidgets)
		{
			UWidget* W = MenuBP->WidgetTree->FindWidget(Name);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *Name.ToString()), W);
			if (W) TestTrue(*FString::Printf(TEXT("%s is bindable"), *Name.ToString()), W->bIsVariable);
		}

		// 验证全部 11 个装备槽均已正确装配
		for (EEquipmentSlot SlotType : EscapeEquipmentHelpers::GetAllEquipableSlots())
		{
			const FName SlotName = EscapeEquipmentHelpers::GetSlotWidgetName(SlotType);
			TestNotNull(*FString::Printf(TEXT("Equipment slot %s exists"), *SlotName.ToString()),
				Cast<UCharacterEquipmentSlotWidget>(MenuBP->WidgetTree->FindWidget(SlotName)));
		}

		if (UImage* Portrait = Cast<UImage>(MenuBP->WidgetTree->FindWidget(TEXT("Image_CharacterPortrait"))))
		{
			UTexture2D* YunoTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/UI_v2/Portraits/T_Portrait_Yuno_Bust.T_Portrait_Yuno_Bust"));
			TestTrue(TEXT("Portrait uses T_Portrait_Yuno_Bust"), Portrait->GetBrush().GetResourceObject() == YunoTex);
		}
	}

	TArray<UObject*> ToDelete;
	if (IsValid(MenuBP)) ToDelete.Add(MenuBP);
	if (IsValid(RowBP)) ToDelete.Add(RowBP);
	if (IsValid(SlotBP)) ToDelete.Add(SlotBP);
	if (!ToDelete.IsEmpty()) ObjectTools::ForceDeleteObjects(ToDelete, false);
	FString DiskDir;
	if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDir))
	{
		IFileManager::Get().DeleteDirectory(*DiskDir, false, true);
	}
	return true;
}

#endif
