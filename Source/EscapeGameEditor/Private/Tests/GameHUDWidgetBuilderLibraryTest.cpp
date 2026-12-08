#if WITH_DEV_AUTOMATION_TESTS

#include "GameHUDWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "HAL/FileManager.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UI/GameHUDWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGameHUDWidgetBuilderTest,
	"EscapeGame.Editor.GameHUDWidgetBuilder.BuildsCombatHUDHierarchy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FGameHUDWidgetBuilderTest::RunTest(const FString& Parameters)
{
	const FString AssetDirectory = FString::Printf(
		TEXT("/Game/Automation/GameHUDWidgetBuilder_%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Error;
	const bool bBuilt = UGameHUDWidgetBuilderLibrary::BuildGameHUDWidgetsAtPath(AssetDirectory, Error);
	TestTrue(*FString::Printf(TEXT("GameHUD builder succeeds: %s"), *Error), bBuilt);

	UWidgetBlueprint* HUDBP = LoadObject<UWidgetBlueprint>(nullptr, *(AssetDirectory + TEXT("/WBP_HUD.WBP_HUD")));
	TestNotNull(TEXT("Builder creates WBP_HUD"), HUDBP);

	if (HUDBP && HUDBP->WidgetTree)
	{
		TestTrue(TEXT("WBP_HUD inherits UGameHUDWidget"), HUDBP->ParentClass == UGameHUDWidget::StaticClass());
		const TArray<FName> RequiredBindings = {
			TEXT("HealthProgressBar"),
			TEXT("HealthGhostProgressBar"),
			TEXT("HealthText"),
			TEXT("StaminaProgressBar"),
			TEXT("StaminaText"),
			TEXT("PostureProgressBar"),
			TEXT("PostureText"),
			TEXT("Image_CrestActiveGlow"),
			TEXT("CompassCardinalText"),
			TEXT("HotbarWidget"),
			TEXT("QuestTrackWidget"),
			TEXT("InteractPromptContainer"),
			TEXT("InteractKeyText"),
			TEXT("InteractPromptText"),
			TEXT("BossBarContainer"),
			TEXT("BossNameText"),
			TEXT("BossHealthProgressBar"),
			TEXT("BossHealthGhostProgressBar"),
			TEXT("BossPostureProgressBar")
		};
		for (const FName WidgetName : RequiredBindings)
		{
			UWidget* W = HUDBP->WidgetTree->FindWidget(WidgetName);
			TestNotNull(*FString::Printf(TEXT("%s exists"), *WidgetName.ToString()), W);
			if (W) TestTrue(*FString::Printf(TEXT("%s is bindable"), *WidgetName.ToString()), W->bIsVariable);
		}

		TestNotNull(TEXT("HotbarWidget is UInventoryHotbarWidget"),
			Cast<UInventoryHotbarWidget>(HUDBP->WidgetTree->FindWidget(TEXT("HotbarWidget"))));
		TestNotNull(TEXT("QuestTrackWidget is UQuestTrackerWidget"),
			Cast<UQuestTrackerWidget>(HUDBP->WidgetTree->FindWidget(TEXT("QuestTrackWidget"))));

		// 回归防线：确保 2× 纹理 9-Slice 归一化 Margin 严格落在 (0, 0.5)，杜绝异步纹理编译 32px 占位尺寸导致的 UV 翻转。
		UImage* HPFrame = Cast<UImage>(HUDBP->WidgetTree->FindWidget(TEXT("Image_HPBarFrame")));
		TestNotNull(TEXT("Image_HPBarFrame exists"), HPFrame);
		if (HPFrame)
		{
			const FMargin& FrameMargin = HPFrame->GetBrush().Margin;
			TestTrue(TEXT("Image_HPBarFrame Margin.Left in (0, 0.5)"), FrameMargin.Left > 0.0f && FrameMargin.Left < 0.5f);
			TestTrue(TEXT("Image_HPBarFrame Margin.Right in (0, 0.5)"), FrameMargin.Right > 0.0f && FrameMargin.Right < 0.5f);
		}
	}

	if (IsValid(HUDBP))
	{
		ObjectTools::ForceDeleteObjects({ HUDBP }, false);
	}
	FString DiskDir;
	if (FPackageName::TryConvertLongPackageNameToFilename(AssetDirectory, DiskDir))
	{
		IFileManager::Get().DeleteDirectory(*DiskDir, false, true);
	}
	return true;
}

#endif
