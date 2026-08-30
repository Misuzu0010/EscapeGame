#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "EditorTools/DialogueWidgetBuilderLibrary.h"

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
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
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
		const FString ObjectPath = FString::Printf(
			TEXT("%s/%s.%s"),
			*AssetDirectory,
			AssetName,
			AssetName);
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

	void TestCanvasGeometry(
		FAutomationTestBase& Test,
		UWidgetBlueprint* Blueprint,
		const TCHAR* WidgetName,
		const FVector2D& ExpectedPosition,
		const FVector2D& ExpectedSize)
	{
		if (!Blueprint || !Blueprint->WidgetTree)
		{
			return;
		}

		UWidget* Widget = Blueprint->WidgetTree->FindWidget(WidgetName);
		Test.TestNotNull(*FString::Printf(TEXT("%s exists for geometry validation"), WidgetName), Widget);
		if (!Widget)
		{
			return;
		}

		const UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
		Test.TestNotNull(*FString::Printf(TEXT("%s is a direct CanvasPanel child"), WidgetName), CanvasSlot);
		if (!CanvasSlot)
		{
			return;
		}

		const FVector2D Position = CanvasSlot->GetPosition();
		const FVector2D Size = CanvasSlot->GetSize();
		Test.TestTrue(
			*FString::Printf(TEXT("%s X is reference-normalized"), WidgetName),
			FMath::IsNearlyEqual(Position.X, ExpectedPosition.X, 0.02f));
		Test.TestTrue(
			*FString::Printf(TEXT("%s Y is reference-normalized"), WidgetName),
			FMath::IsNearlyEqual(Position.Y, ExpectedPosition.Y, 0.02f));
		Test.TestTrue(
			*FString::Printf(TEXT("%s width is reference-normalized"), WidgetName),
			FMath::IsNearlyEqual(Size.X, ExpectedSize.X, 0.02f));
		Test.TestTrue(
			*FString::Printf(TEXT("%s height is reference-normalized"), WidgetName),
			FMath::IsNearlyEqual(Size.Y, ExpectedSize.Y, 0.02f));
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
				*FString::Printf(TEXT("%s uses the required texture"), WidgetName),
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

	UWidgetBlueprint* DialogueBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(
		*this,
		AssetDirectory,
		TEXT("WBP_Dialogue"));
	UWidgetBlueprint* OptionBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(
		*this,
		AssetDirectory,
		TEXT("WBP_DialogueOption"));
	if (DialogueBlueprint && OptionBlueprint)
	{
		TArray<UPackage*> PackagesToReload;
		PackagesToReload.Add(OptionBlueprint->GetOutermost());
		PackagesToReload.Add(DialogueBlueprint->GetOutermost());
		FText ReloadError;
		const bool bReloaded = UPackageTools::ReloadPackages(
			PackagesToReload,
			ReloadError,
			EReloadPackagesInteractionMode::AssumePositive);
		TestTrue(
			*FString::Printf(TEXT("Saved Widget Blueprints reload: %s"), *ReloadError.ToString()),
			bReloaded);

		DialogueBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(
			*this,
			AssetDirectory,
			TEXT("WBP_Dialogue"));
		OptionBlueprint = DialogueWidgetBuilderTest::LoadWidgetBlueprint(
			*this,
			AssetDirectory,
			TEXT("WBP_DialogueOption"));
	}

	if (DialogueBlueprint && DialogueBlueprint->WidgetTree)
	{
		TestTrue(
			TEXT("WBP_Dialogue uses UDialogueWidget"),
			DialogueBlueprint->ParentClass == UDialogueWidget::StaticClass());
		TestNotNull(
			TEXT("Dialogue root uses a SafeZone"),
			Cast<USafeZone>(DialogueBlueprint->WidgetTree->RootWidget.Get()));
		UScaleBox* ReferenceScale = DialogueWidgetBuilderTest::FindRequiredWidget<UScaleBox>(
			*this,
			DialogueBlueprint,
			TEXT("ScaleBox_ReferenceCanvas"));
		TestNotNull(TEXT("Reference canvas scales to the available 16:9 viewport"), ReferenceScale);
		if (ReferenceScale)
		{
			TestTrue(
				TEXT("Reference canvas preserves the 16:9 aspect ratio"),
				ReferenceScale->GetStretch() == EStretch::ScaleToFit);
			TestTrue(
				TEXT("Reference canvas can scale up and down"),
				ReferenceScale->GetStretchDirection() == EStretchDirection::Both);
		}
		USizeBox* ReferenceCanvas = DialogueWidgetBuilderTest::FindRequiredWidget<USizeBox>(
			*this,
			DialogueBlueprint,
			TEXT("SizeBox_ReferenceCanvas"));
		if (ReferenceCanvas)
		{
			TestTrue(
				TEXT("Reference canvas width is 1920"),
				FMath::IsNearlyEqual(ReferenceCanvas->GetWidthOverride(), 1920.0f));
			TestTrue(
				TEXT("Reference canvas height is 1080"),
				FMath::IsNearlyEqual(ReferenceCanvas->GetHeightOverride(), 1080.0f));
		}

		UVerticalBox* OptionsBox = DialogueWidgetBuilderTest::FindRequiredWidget<UVerticalBox>(
			*this,
			DialogueBlueprint,
			TEXT("OptionsBox"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(
			*this,
			DialogueBlueprint,
			TEXT("SpeakerNameTextBlock"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(
			*this,
			DialogueBlueprint,
			TEXT("SpeakerContextTextBlock"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UImage>(
			*this,
			DialogueBlueprint,
			TEXT("Image_SpeakerPortrait"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UScrollBox>(
			*this,
			DialogueBlueprint,
			TEXT("ScrollBox_Options"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(
			*this,
			DialogueBlueprint,
			TEXT("Button_History"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(
			*this,
			DialogueBlueprint,
			TEXT("Button_Skip"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UImage>(
			*this,
			DialogueBlueprint,
			TEXT("Image_ContinueIndicator"),
			true);

		if (OptionsBox)
		{
			TestEqual(TEXT("Dynamic options start empty"), OptionsBox->GetChildrenCount(), 0);
			TestNotNull(TEXT("OptionsBox is wrapped by ScrollBox_Options"), Cast<UScrollBox>(OptionsBox->GetParent()));
			if (const UWidget* Parent = OptionsBox->GetParent())
			{
				TestEqual(TEXT("Options scroll wrapper keeps its contract name"), Parent->GetName(), FString(TEXT("ScrollBox_Options")));
			}
		}

		DialogueWidgetBuilderTest::TestCanvasGeometry(
			*this,
			DialogueBlueprint,
			TEXT("Image_DialoguePanelBase"),
			FVector2D(46.08f, 730.08f),
			FVector2D(1824.0f, 294.84f));
		DialogueWidgetBuilderTest::TestCanvasGeometry(
			*this,
			DialogueBlueprint,
			TEXT("Overlay_Portrait"),
			FVector2D(69.12f, 609.12f),
			FVector2D(391.68f, 154.98f));
		DialogueWidgetBuilderTest::TestCanvasGeometry(
			*this,
			DialogueBlueprint,
			TEXT("Overlay_Nameplate"),
			FVector2D(510.72f, 684.72f),
			FVector2D(387.84f, 37.8f));
		DialogueWidgetBuilderTest::TestCanvasGeometry(
			*this,
			DialogueBlueprint,
			TEXT("SizeBox_OptionsViewport"),
			FVector2D(1092.48f, 532.44f),
			FVector2D(695.04f, 158.76f));
		DialogueWidgetBuilderTest::TestCanvasGeometry(
			*this,
			DialogueBlueprint,
			TEXT("HorizontalBox_DialogueTools"),
			FVector2D(1532.16f, 710.64f),
			FVector2D(243.84f, 47.52f));

		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_DialoguePanelBase"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_DialoguePanel.T_DialogueUI_DialoguePanel"));
		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_PortraitFrame"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_PortraitFrame.T_DialogueUI_PortraitFrame"));
		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_Nameplate"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_Nameplate.T_DialogueUI_Nameplate"));
		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_HistoryButton"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_HistoryButton.T_DialogueUI_HistoryButton"));
		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_SkipButton"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_SkipButton.T_DialogueUI_SkipButton"));
		DialogueWidgetBuilderTest::TestImageTexture(
			*this,
			DialogueBlueprint,
			TEXT("Image_ContinueIndicator"),
			TEXT("/Game/UI/Dialogue/T_DialogueUI_ContinueIndicator.T_DialogueUI_ContinueIndicator"));
		if (UImage* DialoguePanel = Cast<UImage>(
			DialogueBlueprint->WidgetTree->FindWidget(TEXT("Image_DialoguePanelBase"))))
		{
			TestTrue(
				TEXT("Dialogue panel uses a nine-slice brush"),
				DialoguePanel->GetBrush().DrawAs == ESlateBrushDrawType::Box);
		}

		FClassProperty* OptionClassProperty = FindFProperty<FClassProperty>(
			UDialogueWidget::StaticClass(),
			TEXT("OptionWidgetClass"));
		TestNotNull(TEXT("UDialogueWidget.OptionWidgetClass exists"), OptionClassProperty);
		if (OptionClassProperty && DialogueBlueprint->GeneratedClass && OptionBlueprint)
		{
			const UClass* ConfiguredOptionClass = Cast<UClass>(
				OptionClassProperty->GetObjectPropertyValue_InContainer(
					DialogueBlueprint->GeneratedClass->GetDefaultObject()));
			TestTrue(
				TEXT("WBP_Dialogue configures WBP_DialogueOption as its option class"),
				ConfiguredOptionClass == OptionBlueprint->GeneratedClass);
		}
	}

	if (OptionBlueprint && OptionBlueprint->WidgetTree)
	{
		TestTrue(
			TEXT("WBP_DialogueOption uses UDialogueOptionWidget"),
			OptionBlueprint->ParentClass == UDialogueOptionWidget::StaticClass());
		UButton* OptionButton = DialogueWidgetBuilderTest::FindRequiredWidget<UButton>(
			*this,
			OptionBlueprint,
			TEXT("OptionButton"),
			true);
		DialogueWidgetBuilderTest::FindRequiredWidget<UTextBlock>(
			*this,
			OptionBlueprint,
			TEXT("OptionTextBlock"),
			true);
		USizeBox* OptionRow = DialogueWidgetBuilderTest::FindRequiredWidget<USizeBox>(
			*this,
			OptionBlueprint,
			TEXT("SizeBox_OptionRow"));
		if (OptionRow)
		{
			TestTrue(
				TEXT("Option row width matches the options viewport"),
				FMath::IsNearlyEqual(OptionRow->GetWidthOverride(), 695.04f, 0.02f));
			TestTrue(
				TEXT("Exactly three option rows fit in the viewport"),
				FMath::IsNearlyEqual(OptionRow->GetHeightOverride(), 52.92f, 0.02f));
		}

		if (OptionButton)
		{
			const FButtonStyle& Style = OptionButton->GetStyle();
			TestTrue(
				TEXT("Option state brushes use nine-slice drawing"),
				Style.Normal.DrawAs == ESlateBrushDrawType::Box
				&& Style.Hovered.DrawAs == ESlateBrushDrawType::Box
				&& Style.Pressed.DrawAs == ESlateBrushDrawType::Box
				&& Style.Disabled.DrawAs == ESlateBrushDrawType::Box);
			UTexture2D* NormalTexture = LoadObject<UTexture2D>(
				nullptr,
				TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_01.T_DialogueUI_OptionVariant_01"));
			UTexture2D* HoveredTexture = LoadObject<UTexture2D>(
				nullptr,
				TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_02.T_DialogueUI_OptionVariant_02"));
			UTexture2D* PressedTexture = LoadObject<UTexture2D>(
				nullptr,
				TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_03.T_DialogueUI_OptionVariant_03"));
			UTexture2D* DisabledTexture = LoadObject<UTexture2D>(
				nullptr,
				TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_04.T_DialogueUI_OptionVariant_04"));

			TestTrue(TEXT("Option normal brush uses variant 01"), Style.Normal.GetResourceObject() == NormalTexture);
			TestTrue(TEXT("Option hovered brush uses variant 02"), Style.Hovered.GetResourceObject() == HoveredTexture);
			TestTrue(TEXT("Option pressed brush uses variant 03"), Style.Pressed.GetResourceObject() == PressedTexture);
			TestTrue(TEXT("Option disabled brush uses variant 04"), Style.Disabled.GetResourceObject() == DisabledTexture);
		}
	}

	TArray<UObject*> ObjectsToDelete;
	if (DialogueBlueprint)
	{
		ObjectsToDelete.Add(DialogueBlueprint);
	}
	if (OptionBlueprint)
	{
		ObjectsToDelete.Add(OptionBlueprint);
	}
	if (!ObjectsToDelete.IsEmpty())
	{
		const int32 DeletedCount = ObjectTools::ForceDeleteObjects(ObjectsToDelete, false);
		TestEqual(
			TEXT("Temporary dialogue Widget Blueprint assets are deleted"),
			DeletedCount,
			ObjectsToDelete.Num());
	}

	return true;
}

#endif
