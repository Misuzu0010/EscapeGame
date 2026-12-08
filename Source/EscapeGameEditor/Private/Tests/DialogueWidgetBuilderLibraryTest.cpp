#if WITH_DEV_AUTOMATION_TESTS

#include "DialogueWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "PackageTools.h"
#include "UI/DialogueOptionWidget.h"
#include "UI/DialogueWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace DialogueWidgetBuilderTest
{
	UWidgetBlueprint* LoadWidgetBlueprint(
		FAutomationTestBase& Test,
		const FString& AssetDirectory,
		const TCHAR* AssetName)
	{
		const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *AssetDirectory, AssetName, AssetName);
		UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
		Test.TestNotNull(*FString::Printf(TEXT("%s was created"), AssetName), Blueprint);
		return Blueprint;
	}

	template <typename WidgetType>
	WidgetType* FindRequiredWidget(
		FAutomationTestBase& Test,
		UWidgetBlueprint* Blueprint,
		const TCHAR* WidgetName,
		const bool bMustBeVariable = false)
	{
		if (!Blueprint || !Blueprint->WidgetTree)
		{
			return nullptr;
		}
		WidgetType* Widget = Cast<WidgetType>(Blueprint->WidgetTree->FindWidget(WidgetName));
		Test.TestNotNull(*FString::Printf(TEXT("%s has the required type"), WidgetName), Widget);
		if (Widget && bMustBeVariable)
		{
			Test.TestTrue(*FString::Printf(TEXT("%s is bindable"), WidgetName), Widget->bIsVariable);
		}
		return Widget;
	}

	void TestImageTexture(
		FAutomationTestBase& Test,
		UWidgetBlueprint* Blueprint,
		const TCHAR* WidgetName,
		const TCHAR* TexturePath)
	{
		UImage* Image = FindRequiredWidget<UImage>(Test, Blueprint, WidgetName);
		UTexture2D* ExpectedTexture = LoadObject<UTexture2D>(nullptr, TexturePath);
		Test.TestNotNull(*FString::Printf(TEXT("Texture exists for %s"), WidgetName), ExpectedTexture);
		if (Image && ExpectedTexture)
		{
			Test.TestTrue(
				*FString::Printf(TEXT("%s uses UI_v2 texture"), WidgetName),
				Image->GetBrush().GetResourceObject() == ExpectedTexture);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDialogueWidgetBuilderTest,
	"EscapeGame.Editor.DialogueUI.BuildsReferenceNormalizedWidgetTrees",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDialogueWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/DialogueUI/DialogueWidgetBuilder_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UDialogueWidgetBuilderLibrary::BuildDialogueWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	UWidgetBlueprint* DialogueBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(*this, AssetDirectory, TEXT("WBP_Dialogue"));
	UWidgetBlueprint* OptionBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(*this, AssetDirectory, TEXT("WBP_DialogueOption"));

	if (DialogueBlueprint && OptionBlueprint)
	{
		TArray<UPackage*> PackagesToReload = { OptionBlueprint->GetOutermost(), DialogueBlueprint->GetOutermost() };
		FText ReloadError;
		TestTrue(
			*FString::Printf(TEXT("Saved Widget Blueprints reload: %s"), *ReloadError.ToString()),
			UPackageTools::ReloadPackages(PackagesToReload, ReloadError, EReloadPackagesInteractionMode::AssumePositive));

		DialogueBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(*this, AssetDirectory, TEXT("WBP_Dialogue"));
		OptionBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(*this, AssetDirectory, TEXT("WBP_DialogueOption"));
	}

	if (DialogueBlueprint && DialogueBlueprint->WidgetTree)
	{
		TestTrue(TEXT("WBP_Dialogue uses UDialogueWidget"), DialogueBlueprint->ParentClass == UDialogueWidget::StaticClass());
		TestNotNull(TEXT("Dialogue root uses a SafeZone"), Cast<USafeZone>(DialogueBlueprint->WidgetTree->RootWidget.Get()));

		USizeBox* ReferenceCanvas = DialogueWidgetBuilderTest::FindRequiredWidget<USizeBox>(*this, DialogueBlueprint, TEXT("SizeBox_ReferenceCanvas"));
		if (ReferenceCanvas)
		{
			TestTrue(TEXT("Reference width is 1920"), FMath::IsNearlyEqual(ReferenceCanvas->GetWidthOverride(), 1920.0f));
			TestTrue(TEXT("Reference height is 1080"), FMath::IsNearlyEqual(ReferenceCanvas->GetHeightOverride(), 1080.0f));
		}

		UVerticalBox* OptionsBox = DialogueWidgetBuilderTest::FindRequiredWidget<UVerticalBox>(*this, DialogueBlueprint, TEXT("OptionsBox"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(*this, DialogueBlueprint, TEXT("SpeakerNameTextBlock"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(*this, DialogueBlueprint, TEXT("SpeakerContextTextBlock"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UImage>(*this, DialogueBlueprint, TEXT("Image_SpeakerPortrait"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UScrollBox>(*this, DialogueBlueprint, TEXT("ScrollBox_Options"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(*this, DialogueBlueprint, TEXT("Button_History"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(*this, DialogueBlueprint, TEXT("Button_Skip"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UImage>(*this, DialogueBlueprint, TEXT("Image_ContinueIndicator"), true);

		if (OptionsBox)
		{
			TestEqual(TEXT("Dynamic options start empty"), OptionsBox->GetChildrenCount(), 0);
			TestNotNull(TEXT("OptionsBox is wrapped by ScrollBox_Options"), Cast<UScrollBox>(OptionsBox->GetParent()));
		}

		DialogueWidgetBuilderTest::TestImageTexture(*this, DialogueBlueprint, TEXT("Image_DialoguePanelBase"),
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Panel_Main_9Slice.T_Dlg_Panel_Main_9Slice"));
		DialogueWidgetBuilderTest::TestImageTexture(*this, DialogueBlueprint, TEXT("Image_PortraitFrame"),
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Portrait_Frame.T_Dlg_Portrait_Frame"));
		DialogueWidgetBuilderTest::TestImageTexture(*this, DialogueBlueprint, TEXT("Image_Nameplate"),
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Speaker_Nameplate.T_Dlg_Speaker_Nameplate"));
		DialogueWidgetBuilderTest::TestImageTexture(*this, DialogueBlueprint, TEXT("Image_ContinueIndicator"),
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Continue_Indicator.T_Dlg_Continue_Indicator"));

		if (UImage* DialoguePanel = Cast<UImage>(DialogueBlueprint->WidgetTree->FindWidget(TEXT("Image_DialoguePanelBase"))))
		{
			TestTrue(TEXT("Dialogue panel uses nine-slice Box drawing"), DialoguePanel->GetBrush().DrawAs == ESlateBrushDrawType::Box);
		}

		FClassProperty* OptionClassProperty = FindFProperty<FClassProperty>(UDialogueWidget::StaticClass(), TEXT("OptionWidgetClass"));
		TestNotNull(TEXT("UDialogueWidget.OptionWidgetClass exists"), OptionClassProperty);
		if (OptionClassProperty && DialogueBlueprint->GeneratedClass && OptionBlueprint)
		{
			const UClass* ConfiguredOptionClass = Cast<UClass>(
				OptionClassProperty->GetObjectPropertyValue_InContainer(DialogueBlueprint->GeneratedClass->GetDefaultObject()));
			TestTrue(TEXT("WBP_Dialogue configures WBP_DialogueOption"), ConfiguredOptionClass == OptionBlueprint->GeneratedClass);
		}
	}

	if (OptionBlueprint && OptionBlueprint->WidgetTree)
	{
		TestTrue(TEXT("WBP_DialogueOption uses UDialogueOptionWidget"), OptionBlueprint->ParentClass == UDialogueOptionWidget::StaticClass());
		UButton* OptionButton = DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(*this, OptionBlueprint, TEXT("OptionButton"), true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(*this, OptionBlueprint, TEXT("OptionTextBlock"), true);
		if (OptionButton)
		{
			const FButtonStyle& Style = OptionButton->GetStyle();
			TestTrue(TEXT("Option state brushes use nine-slice Box drawing"),
				Style.Normal.DrawAs == ESlateBrushDrawType::Box
				&& Style.Hovered.DrawAs == ESlateBrushDrawType::Box
				&& Style.Disabled.DrawAs == ESlateBrushDrawType::Box);
			UTexture2D* NormalTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Normal.T_Dlg_Option_Normal"));
			UTexture2D* HoverTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Hover.T_Dlg_Option_Hover"));
			UTexture2D* DisabledTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Disabled.T_Dlg_Option_Disabled"));
			TestTrue(TEXT("Option normal uses UI_v2 normal"), Style.Normal.GetResourceObject() == NormalTex);
			TestTrue(TEXT("Option hovered uses UI_v2 hover"), Style.Hovered.GetResourceObject() == HoverTex);
			TestTrue(TEXT("Option disabled uses UI_v2 disabled"), Style.Disabled.GetResourceObject() == DisabledTex);
		}
	}

	TArray<UObject*> ObjectsToDelete;
	if (DialogueBlueprint) ObjectsToDelete.Add(DialogueBlueprint);
	if (OptionBlueprint) ObjectsToDelete.Add(OptionBlueprint);
	if (!ObjectsToDelete.IsEmpty())
	{
		ObjectTools::ForceDeleteObjects(ObjectsToDelete, false);
	}
	FString DiskDirectory;
	if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDirectory))
	{
		IFileManager::Get().DeleteDirectory(*DiskDirectory, false, true);
	}
	return true;
}

#endif
