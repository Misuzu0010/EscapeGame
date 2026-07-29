#if WITH_DEV_AUTOMATION_TESTS

#include "QuestTrackerWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Misc/AutomationTest.h"
#include "ObjectTools.h"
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
	const FString AssetDirectory = TEXT("/Game/Automation/QuestTrackerWidgetBuilder");
	FString Error;
	const bool bBuilt = UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgetsAtPath(
		AssetDirectory,
		Error);
	TestTrue(*FString::Printf(TEXT("Builder succeeds: %s"), *Error), bBuilt);

	const FString RowObjectPath = FString::Printf(
		TEXT("%s/WBP_QuestObjectiveRow.WBP_QuestObjectiveRow"),
		*AssetDirectory);
	const FString TrackerObjectPath = FString::Printf(
		TEXT("%s/WBP_QuestTracker.WBP_QuestTracker"),
		*AssetDirectory);

	UWidgetBlueprint* RowBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *RowObjectPath);
	UWidgetBlueprint* TrackerBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *TrackerObjectPath);
	TestNotNull(TEXT("Builder creates WBP_QuestObjectiveRow"), RowBlueprint);
	TestNotNull(TEXT("Builder creates WBP_QuestTracker"), TrackerBlueprint);

	if (RowBlueprint && RowBlueprint->WidgetTree)
	{
		TestTrue(
			TEXT("Objective row uses UQuestObjectiveRowWidget as its parent"),
			RowBlueprint->ParentClass == UQuestObjectiveRowWidget::StaticClass());

		USizeBox* RowRoot = Cast<USizeBox>(RowBlueprint->WidgetTree->RootWidget.Get());
		TestNotNull(TEXT("Objective row root is a SizeBox"), RowRoot);
		if (RowRoot)
		{
			TestTrue(
				TEXT("Objective row width is 594"),
				FMath::IsNearlyEqual(RowRoot->GetWidthOverride(), 594.0f));
			TestTrue(
				TEXT("Objective row height is 85"),
				FMath::IsNearlyEqual(RowRoot->GetHeightOverride(), 85.0f));
		}

		const TArray<FName> RequiredRowWidgets = {
			TEXT("Text_ObjectiveDescription"),
			TEXT("Text_ObjectiveProgress"),
			TEXT("Text_ObjectiveCompletion")
		};

		for (const FName WidgetName : RequiredRowWidgets)
		{
			UWidget* Widget = RowBlueprint->WidgetTree->FindWidget(WidgetName);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), Widget);
			if (Widget)
			{
				TestTrue(
					*FString::Printf(TEXT("%s is bindable"), *WidgetName.ToString()),
					Widget->bIsVariable);
			}
		}
	}

	if (TrackerBlueprint && TrackerBlueprint->WidgetTree)
	{
		TestTrue(
			TEXT("Tracker uses UQuestTrackerWidget as its parent"),
			TrackerBlueprint->ParentClass == UQuestTrackerWidget::StaticClass());

		USizeBox* TrackerRoot = Cast<USizeBox>(TrackerBlueprint->WidgetTree->RootWidget.Get());
		TestNotNull(TEXT("Tracker root is a SizeBox"), TrackerRoot);
		if (TrackerRoot)
		{
			TestTrue(
				TEXT("Tracker width is 496"),
				FMath::IsNearlyEqual(TrackerRoot->GetWidthOverride(), 496.0f));
			TestTrue(
				TEXT("Tracker height is 934"),
				FMath::IsNearlyEqual(TrackerRoot->GetHeightOverride(), 934.0f));
		}

		const TArray<FName> RequiredTrackerWidgets = {
			TEXT("Text_QuestTitle"),
			TEXT("Text_QuestDescription"),
			TEXT("Text_QuestState"),
			TEXT("VerticalBox_ObjectiveList")
		};

		for (const FName WidgetName : RequiredTrackerWidgets)
		{
			UWidget* Widget = TrackerBlueprint->WidgetTree->FindWidget(WidgetName);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), Widget);
			if (Widget)
			{
				TestTrue(
					*FString::Printf(TEXT("%s is bindable"), *WidgetName.ToString()),
					Widget->bIsVariable);
			}
		}

		UVerticalBox* ObjectiveList = Cast<UVerticalBox>(
			TrackerBlueprint->WidgetTree->FindWidget(TEXT("VerticalBox_ObjectiveList")));
		TestNotNull(TEXT("Objective list is a VerticalBox"), ObjectiveList);
		if (ObjectiveList)
		{
			TestEqual(
				TEXT("Builder does not pre-create fixed objective rows"),
				ObjectiveList->GetChildrenCount(),
				0);
		}

		TArray<UWidget*> AllWidgets;
		TrackerBlueprint->WidgetTree->GetAllWidgets(AllWidgets);
		const bool bContainsFixedObjectiveRow = AllWidgets.ContainsByPredicate(
			[](const UWidget* Widget)
			{
				return Widget && Widget->IsA(UQuestObjectiveRowWidget::StaticClass());
			});
		TestFalse(TEXT("Tracker tree contains no fixed objective row widgets"), bContainsFixedObjectiveRow);

		FClassProperty* RowClassProperty = FindFProperty<FClassProperty>(
			UQuestTrackerWidget::StaticClass(),
			TEXT("QuestObjectiveRowClass"));
		TestNotNull(TEXT("QuestObjectiveRowClass property exists"), RowClassProperty);
		if (RowClassProperty && TrackerBlueprint->GeneratedClass && RowBlueprint)
		{
			const UClass* ConfiguredRowClass = Cast<UClass>(
				RowClassProperty->GetObjectPropertyValue_InContainer(
					TrackerBlueprint->GeneratedClass->GetDefaultObject()));
			TestTrue(
				TEXT("Tracker configures the generated objective row class"),
				ConfiguredRowClass == RowBlueprint->GeneratedClass);
		}
	}

	if (TrackerBlueprint)
	{
		ObjectTools::DeleteSingleObject(TrackerBlueprint, false);
	}
	if (RowBlueprint)
	{
		ObjectTools::DeleteSingleObject(RowBlueprint, false);
	}

	return true;
}

#endif
