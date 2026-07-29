#if WITH_DEV_AUTOMATION_TESTS

#include "ResourceImporterWidgetBuilderLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "EditorUtilityWidgetBlueprint.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "ObjectTools.h"
#include "ResourceImporterEditorWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FResourceImporterWidgetBuilderTest,
	"ResourceImporter.Editor.ResourceImport.BuildsFunctionalResourceImporterWidget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FResourceImporterWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = TEXT("/Game/Automation/ResourceImporter");
	const FString AssetName = FString::Printf(
		TEXT("EUW_ResourceImporter_Automation_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UResourceImporterWidgetBuilderLibrary::BuildResourceImporterWidgetAtPath(AssetDirectory, AssetName, Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *AssetDirectory, *AssetName, *AssetName);
	UEditorUtilityWidgetBlueprint* Blueprint = LoadObject<UEditorUtilityWidgetBlueprint>(nullptr, *ObjectPath);
	TestNotNull(TEXT("Builder creates an Editor Utility Widget Blueprint"), Blueprint);

	if (Blueprint && Blueprint->WidgetTree)
	{
		TestTrue(TEXT("Widget uses its functional native parent"), Blueprint->ParentClass == UResourceImporterEditorWidget::StaticClass());
		TestNotNull(TEXT("Builder creates a root widget"), Blueprint->WidgetTree->RootWidget.Get());
		TestNotNull(TEXT("Root widget is scrollable"), Cast<UScrollBox>(Blueprint->WidgetTree->RootWidget.Get()));
		TestNotNull(TEXT("Resource type control exists"), Blueprint->WidgetTree->FindWidget(TEXT("ResourceTypeComboBox")));

		UButton* SelectFilesButton = Cast<UButton>(Blueprint->WidgetTree->FindWidget(TEXT("SelectFilesButton")));
		TestNotNull(TEXT("File selection button exists"), SelectFilesButton);
		if (SelectFilesButton)
		{
			TestTrue(TEXT("File selection button is bindable"), SelectFilesButton->bIsVariable);
		}

		UButton* SelectFolderButton = Cast<UButton>(Blueprint->WidgetTree->FindWidget(TEXT("SelectFolderButton")));
		TestNotNull(TEXT("Folder selection button exists"), SelectFolderButton);
		if (SelectFolderButton)
		{
			TestTrue(TEXT("Folder selection button is bindable"), SelectFolderButton->bIsVariable);
		}

		USizeBox* SelectedFilesContainer = Cast<USizeBox>(Blueprint->WidgetTree->FindWidget(TEXT("SelectedFilesContainer")));
		TestNotNull(TEXT("Selected files container exists"), SelectedFilesContainer);
		if (SelectedFilesContainer)
		{
			TestTrue(TEXT("Selected files container height is 220"), FMath::IsNearlyEqual(SelectedFilesContainer->GetHeightOverride(), 220.0f));
		}
		UWidget* SelectedFilesText = Blueprint->WidgetTree->FindWidget(TEXT("SelectedFilesText"));
		TestNotNull(TEXT("Selected files text exists"), SelectedFilesText);
		if (SelectedFilesText && SelectedFilesContainer)
		{
			TestTrue(TEXT("Selected files text is contained by the fixed-height container"), SelectedFilesText->GetParent() == SelectedFilesContainer);
		}

		USizeBox* ResultLogContainer = Cast<USizeBox>(Blueprint->WidgetTree->FindWidget(TEXT("ResultLogContainer")));
		TestNotNull(TEXT("Result log container exists"), ResultLogContainer);
		if (ResultLogContainer)
		{
			TestTrue(TEXT("Result log container height is 240"), FMath::IsNearlyEqual(ResultLogContainer->GetHeightOverride(), 240.0f));
		}
		UWidget* ResultLogText = Blueprint->WidgetTree->FindWidget(TEXT("ResultLogText"));
		TestNotNull(TEXT("Result log text exists"), ResultLogText);
		if (ResultLogText && ResultLogContainer)
		{
			TestTrue(TEXT("Result log text is contained by the fixed-height container"), ResultLogText->GetParent() == ResultLogContainer);
		}

		UEditableTextBox* DestinationPathTextBox = Cast<UEditableTextBox>(Blueprint->WidgetTree->FindWidget(TEXT("DestinationPathTextBox")));
		TestNotNull(TEXT("Destination control exists"), DestinationPathTextBox);
		if (DestinationPathTextBox)
		{
			TestTrue(TEXT("Destination path defaults to empty"), DestinationPathTextBox->GetText().IsEmpty());
			TestEqual(TEXT("Destination path hint guides users to a game path"), DestinationPathTextBox->GetHintText().ToString(), FString(TEXT("/Game/...")));
		}

		TestNotNull(TEXT("Import button exists"), Blueprint->WidgetTree->FindWidget(TEXT("ImportButton")));
	}

	if (Blueprint)
	{
		ObjectTools::DeleteSingleObject(Blueprint, false);
	}

	return true;
}

#endif
