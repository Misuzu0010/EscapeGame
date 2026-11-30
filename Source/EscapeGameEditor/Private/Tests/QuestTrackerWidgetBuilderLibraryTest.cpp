#if WITH_DEV_AUTOMATION_TESTS

#include "QuestTrackerWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace QuestTrackerWidgetBuilderTest
{
	void TestCanvasRect(
		FAutomationTestBase& Test,
		UWidgetTree* WidgetTree,
		const FName WidgetName,
		const FVector2D ExpectedPosition,
		const FVector2D ExpectedSize)
	{
		UWidget* Widget = WidgetTree ? WidgetTree->FindWidget(WidgetName) : nullptr;
		Test.TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), Widget);

		UCanvasPanelSlot* Slot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
		Test.TestNotNull(
			*FString::Printf(TEXT("%s uses CanvasPanelSlot"), *WidgetName.ToString()),
			Slot);
		if (Slot)
		{
			Test.TestTrue(
				*FString::Printf(TEXT("%s position matches reference"), *WidgetName.ToString()),
				Slot->GetPosition().Equals(ExpectedPosition));
			Test.TestTrue(
				*FString::Printf(TEXT("%s size matches reference"), *WidgetName.ToString()),
				Slot->GetSize().Equals(ExpectedSize));
		}
	}
}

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
				TEXT("Objective row width is 444"),
				FMath::IsNearlyEqual(RowRoot->GetWidthOverride(), 444.0f));
			TestTrue(
				TEXT("Objective row height is 80"),
				FMath::IsNearlyEqual(RowRoot->GetHeightOverride(), 80.0f));
		}

		UImage* ObjectiveBackground = Cast<UImage>(
			RowBlueprint->WidgetTree->FindWidget(TEXT("Image_ObjectiveBackground")));
		TestNotNull(TEXT("Objective background exists"), ObjectiveBackground);
		UCanvasPanelSlot* BackgroundSlot = ObjectiveBackground
			? Cast<UCanvasPanelSlot>(ObjectiveBackground->Slot)
			: nullptr;
		TestNotNull(TEXT("Objective background uses CanvasPanelSlot"), BackgroundSlot);
		if (BackgroundSlot)
		{
			TestTrue(
				TEXT("Objective background position is 0,0"),
				BackgroundSlot->GetPosition().Equals(FVector2D::ZeroVector));
			TestTrue(
				TEXT("Objective background size is 444x64"),
				BackgroundSlot->GetSize().Equals(FVector2D(444.0f, 64.0f)));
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
				TEXT("Tracker display width is 248"),
				FMath::IsNearlyEqual(TrackerRoot->GetWidthOverride(), 248.0f));
			TestTrue(
				TEXT("Tracker display height is 467"),
				FMath::IsNearlyEqual(TrackerRoot->GetHeightOverride(), 467.0f));
		}

		UScaleBox* DisplayScaleBox = Cast<UScaleBox>(
			TrackerBlueprint->WidgetTree->FindWidget(TEXT("ScaleBox_QuestTrackerDisplay")));
		TestNotNull(TEXT("Tracker has display ScaleBox"), DisplayScaleBox);
		if (DisplayScaleBox)
		{
			TestTrue(
				TEXT("ScaleBox uses ScaleToFit"),
				DisplayScaleBox->GetStretch() == EStretch::ScaleToFit);
			TestTrue(
				TEXT("ScaleBox preserves aspect ratio"),
				DisplayScaleBox->GetStretchDirection() == EStretchDirection::Both);
		}

		USizeBox* MasterSizeBox = Cast<USizeBox>(
			TrackerBlueprint->WidgetTree->FindWidget(TEXT("SizeBox_QuestTrackerMaster")));
		TestNotNull(TEXT("Tracker has 496x934 master SizeBox"), MasterSizeBox);
		if (MasterSizeBox)
		{
			TestTrue(
				TEXT("Master width is 496"),
				FMath::IsNearlyEqual(MasterSizeBox->GetWidthOverride(), 496.0f));
			TestTrue(
				TEXT("Master height is 934"),
				FMath::IsNearlyEqual(MasterSizeBox->GetHeightOverride(), 934.0f));
		}

		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Image_TrackerRoot"),
			FVector2D(0.0f, 0.0f),
			FVector2D(496.0f, 934.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Image_Header"),
			FVector2D(8.0f, 0.0f),
			FVector2D(480.0f, 210.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Text_QuestTitle"),
			FVector2D(72.0f, 84.0f),
			FVector2D(352.0f, 30.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Text_QuestState"),
			FVector2D(168.0f, 118.0f),
			FVector2D(160.0f, 24.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Image_MainCard"),
			FVector2D(20.0f, 228.0f),
			FVector2D(456.0f, 290.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Text_QuestDescription"),
			FVector2D(45.0f, 260.0f),
			FVector2D(406.0f, 220.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("ScrollBox_Objectives"),
			FVector2D(26.0f, 526.0f),
			FVector2D(444.0f, 240.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Image_Divider"),
			FVector2D(36.0f, 766.0f),
			FVector2D(424.0f, 34.0f));
		QuestTrackerWidgetBuilderTest::TestCanvasRect(
			*this,
			TrackerBlueprint->WidgetTree,
			TEXT("Image_FoldRow"),
			FVector2D(27.0f, 814.0f),
			FVector2D(442.0f, 69.0f));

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

	TArray<UObject*> ObjectsToDelete;
	if (IsValid(TrackerBlueprint))
	{
		ObjectsToDelete.Add(TrackerBlueprint);
	}
	if (IsValid(RowBlueprint))
	{
		ObjectsToDelete.Add(RowBlueprint);
	}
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
