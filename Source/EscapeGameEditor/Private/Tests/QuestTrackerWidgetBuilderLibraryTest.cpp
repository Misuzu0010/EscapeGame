#if WITH_DEV_AUTOMATION_TESTS

#include "QuestJournalWidgetBuilderLibrary.h"
#include "QuestTrackerWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UI/QuestJournalWidget.h"
#include "UI/QuestListRowWidget.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuestTrackerWidgetBuilderTest,
	"EscapeGame.Editor.QuestTrackerWidgetBuilder.BuildsRequiredHierarchy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FQuestTrackerWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/QuestTrackerWidgetBuilder_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	UWidgetBlueprint* RowBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_QuestObjectiveRow.WBP_QuestObjectiveRow")));
	UWidgetBlueprint* TrackerBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_QuestTracker.WBP_QuestTracker")));
	TestNotNull(TEXT("Builder creates WBP_QuestObjectiveRow"), RowBlueprint);
	TestNotNull(TEXT("Builder creates WBP_QuestTracker"), TrackerBlueprint);

	if (RowBlueprint && RowBlueprint->WidgetTree)
	{
		TestTrue(TEXT("Objective row inherits UQuestObjectiveRowWidget"), RowBlueprint->ParentClass == UQuestObjectiveRowWidget::StaticClass());
		const TArray<FName> RequiredRowWidgets = {
			TEXT("Image_ObjectivePin"),
			TEXT("Text_ObjectiveDescription"),
			TEXT("Text_ObjectiveProgress"),
			TEXT("Text_ObjectiveCompletion")
		};
		for (const FName WidgetName : RequiredRowWidgets)
		{
			UWidget* W = RowBlueprint->WidgetTree->FindWidget(WidgetName);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), W);
			if (W) TestTrue(*FString::Printf(TEXT("%s is bindable"), *WidgetName.ToString()), W->bIsVariable);
		}
	}

	if (TrackerBlueprint && TrackerBlueprint->WidgetTree)
	{
		TestTrue(TEXT("Tracker inherits UQuestTrackerWidget"), TrackerBlueprint->ParentClass == UQuestTrackerWidget::StaticClass());
		const TArray<FName> RequiredTrackerWidgets = {
			TEXT("HUDHeaderBacking"),
			TEXT("JournalPanelBacking"),
			TEXT("Text_HeaderCaption"),
			TEXT("Text_QuestTitle"),
			TEXT("Text_QuestDescription"),
			TEXT("Text_QuestState"),
			TEXT("VerticalBox_ObjectiveList"),
			TEXT("Button_TrackQuest"),
			TEXT("Text_TrackQuestLabel")
		};
		for (const FName WidgetName : RequiredTrackerWidgets)
		{
			UWidget* W = TrackerBlueprint->WidgetTree->FindWidget(WidgetName);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), W);
			if (W) TestTrue(*FString::Printf(TEXT("%s is bindable"), *WidgetName.ToString()), W->bIsVariable);
		}

		UVerticalBox* ObjectiveList = Cast<UVerticalBox>(TrackerBlueprint->WidgetTree->FindWidget(TEXT("VerticalBox_ObjectiveList")));
		TestNotNull(TEXT("VerticalBox_ObjectiveList is UVerticalBox"), ObjectiveList);
		if (ObjectiveList)
		{
			TestEqual(TEXT("No pre-created objective rows"), ObjectiveList->GetChildrenCount(), 0);
		}

		FClassProperty* RowClassProp = FindFProperty<FClassProperty>(UQuestTrackerWidget::StaticClass(), TEXT("QuestObjectiveRowClass"));
		TestNotNull(TEXT("QuestObjectiveRowClass exists"), RowClassProp);
		if (RowClassProp && TrackerBlueprint->GeneratedClass && RowBlueprint)
		{
			TestTrue(TEXT("Tracker configures QuestObjectiveRowClass"),
				Cast<UClass>(RowClassProp->GetObjectPropertyValue_InContainer(TrackerBlueprint->GeneratedClass->GetDefaultObject())) == RowBlueprint->GeneratedClass);
		}
	}

	TArray<UObject*> ToDelete;
	if (IsValid(TrackerBlueprint)) ToDelete.Add(TrackerBlueprint);
	if (IsValid(RowBlueprint)) ToDelete.Add(RowBlueprint);
	if (!ToDelete.IsEmpty()) ObjectTools::ForceDeleteObjects(ToDelete, false);
	FString DiskDir;
	if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDir))
	{
		IFileManager::Get().DeleteDirectory(*DiskDir, false, true);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuestJournalWidgetBuilderTest,
	"EscapeGame.Editor.QuestJournalWidgetBuilder.BuildsJournalAndRow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FQuestJournalWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/QuestJournalWidgetBuilder_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidgetAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("QuestJournal builder succeeds: %s"), *Error), bBuilt);

	UWidgetBlueprint* RowBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_QuestRow.WBP_QuestRow")));
	UWidgetBlueprint* JournalBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_QuestJournal.WBP_QuestJournal")));
	TestNotNull(TEXT("Builder creates WBP_QuestRow"), RowBP);
	TestNotNull(TEXT("Builder creates WBP_QuestJournal"), JournalBP);

	if (RowBP && RowBP->WidgetTree)
	{
		TestTrue(TEXT("WBP_QuestRow inherits UQuestListRowWidget"), RowBP->ParentClass == UQuestListRowWidget::StaticClass());
		TestNotNull(TEXT("Button_SelectQuest exists"), RowBP->WidgetTree->FindWidget(TEXT("Button_SelectQuest")));
		TestNotNull(TEXT("Image_SelectedBackground exists"), RowBP->WidgetTree->FindWidget(TEXT("Image_SelectedBackground")));
		TestNotNull(TEXT("Image_QuestBadge exists"), RowBP->WidgetTree->FindWidget(TEXT("Image_QuestBadge")));
		TestNotNull(TEXT("Text_QuestTitle exists"), RowBP->WidgetTree->FindWidget(TEXT("Text_QuestTitle")));
		TestNotNull(TEXT("Text_QuestStatus exists"), RowBP->WidgetTree->FindWidget(TEXT("Text_QuestStatus")));
		TestNotNull(TEXT("Text_QuestDistance exists"), RowBP->WidgetTree->FindWidget(TEXT("Text_QuestDistance")));
	}

	if (JournalBP && JournalBP->WidgetTree)
	{
		TestTrue(TEXT("WBP_QuestJournal inherits UQuestJournalWidget"), JournalBP->ParentClass == UQuestJournalWidget::StaticClass());
		TestNotNull(TEXT("Button_CloseJournal exists"), JournalBP->WidgetTree->FindWidget(TEXT("Button_CloseJournal")));
		TestNotNull(TEXT("Button_NavAttributes exists"), JournalBP->WidgetTree->FindWidget(TEXT("Button_NavAttributes")));
		TestNotNull(TEXT("Button_NavInventory exists"), JournalBP->WidgetTree->FindWidget(TEXT("Button_NavInventory")));
		TestNotNull(TEXT("VerticalBox_QuestList exists"), JournalBP->WidgetTree->FindWidget(TEXT("VerticalBox_QuestList")));
		TestNotNull(TEXT("QuestTrackWidget exists"), Cast<UQuestTrackerWidget>(JournalBP->WidgetTree->FindWidget(TEXT("QuestTrackWidget"))));

		FClassProperty* RowClassProp = FindFProperty<FClassProperty>(UQuestJournalWidget::StaticClass(), TEXT("QuestRowClass"));
		if (RowClassProp && JournalBP->GeneratedClass && RowBP)
		{
			TestTrue(TEXT("Journal configures QuestRowClass = WBP_QuestRow"),
				Cast<UClass>(RowClassProp->GetObjectPropertyValue_InContainer(JournalBP->GeneratedClass->GetDefaultObject())) == RowBP->GeneratedClass);
		}
	}

	TArray<UObject*> ToDelete;
	if (IsValid(JournalBP)) ToDelete.Add(JournalBP);
	if (IsValid(RowBP)) ToDelete.Add(RowBP);
	if (!ToDelete.IsEmpty()) ObjectTools::ForceDeleteObjects(ToDelete, false);
	FString DiskDir;
	if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDir))
	{
		IFileManager::Get().DeleteDirectory(*DiskDir, false, true);
	}
	return true;
}

#endif
