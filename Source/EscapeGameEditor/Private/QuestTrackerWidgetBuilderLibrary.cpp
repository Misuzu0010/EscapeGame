#include "QuestTrackerWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/EscapeUIStyleTokens.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

namespace QuestTrackerWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Quest/QuestTrack");
	const TCHAR* ContextLabel = TEXT("QuestTracker");

	struct FQuestTrackerTextures
	{
		UTexture2D* HUDRibbon = nullptr;
		UTexture2D* JournalInset = nullptr;
		UTexture2D* Divider = nullptr;
		UTexture2D* ObjectiveRow = nullptr;
		UTexture2D* StarPinActive = nullptr;
	};

	bool LoadRequiredTextures(FQuestTrackerTextures& OutTextures, FString& OutError)
	{
		OutTextures.HUDRibbon = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestRibbon, OutError, ContextLabel);
		OutTextures.JournalInset = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelInset, OutError, ContextLabel);
		OutTextures.Divider = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::DividerCrescent, OutError, ContextLabel);
		OutTextures.ObjectiveRow = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestObjectiveRow, OutError, ContextLabel);
		OutTextures.StarPinActive = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestStarPinActive, OutError, ContextLabel);

		return OutTextures.HUDRibbon
			&& OutTextures.JournalInset
			&& OutTextures.Divider
			&& OutTextures.ObjectiveRow
			&& OutTextures.StarPinActive;
	}

	bool BuildObjectiveRowTree(
		UWidgetBlueprint* Blueprint,
		const FQuestTrackerTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_QuestObjectiveRow.");
			return false;
		}

		USizeBox* RootSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ObjectiveRowRoot"));
		RootSizeBox->SetMinDesiredHeight(48.0f);
		WidgetTree->RootWidget = RootSizeBox;

		UOverlay* RowOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_ObjectiveRow"));
		RootSizeBox->SetContent(RowOverlay);

		UImage* Background = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_ObjectiveBackground"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.ObjectiveRow, 32.f, 0.f, 72.f, 0.f));
		EscapeWidgetBuilderUtils::FillOverlaySlot(RowOverlay->AddChildToOverlay(Background), FMargin(0.0f, 2.0f, 0.0f, 6.0f));

		UHorizontalBox* RowContent = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox_ObjectiveContent"));
		RowContent->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(RowOverlay->AddChildToOverlay(RowContent), FMargin(16.0f, 8.0f, 16.0f, 10.0f));

		USizeBox* PinBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ObjectivePin"));
		PinBox->SetWidthOverride(18.0f);
		PinBox->SetHeightOverride(18.0f);
		UImage* PinImage = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_ObjectivePin"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.StarPinActive),
			true);
		PinBox->SetContent(PinImage);
		if (UHorizontalBoxSlot* PinSlot = RowContent->AddChildToHorizontalBox(PinBox))
		{
			PinSlot->SetVerticalAlignment(VAlign_Center);
			PinSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		UTextBlock* DescriptionText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_ObjectiveDescription"),
			FText::FromString(TEXT("任务目标描述")),
			15,
			EscapeUIv2::BodyIvory(),
			ETextJustify::Left,
			true,
			true);
		if (UHorizontalBoxSlot* DescSlot = RowContent->AddChildToHorizontalBox(DescriptionText))
		{
			DescSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			DescSlot->SetVerticalAlignment(VAlign_Center);
			DescSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		UTextBlock* ProgressText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_ObjectiveProgress"),
			FText::FromString(TEXT("0 / 1")),
			14,
			EscapeUIv2::TitleGold(),
			ETextJustify::Right,
			false,
			true);
		if (UHorizontalBoxSlot* ProgSlot = RowContent->AddChildToHorizontalBox(ProgressText))
		{
			ProgSlot->SetVerticalAlignment(VAlign_Center);
			ProgSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}

		UTextBlock* CompletionText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_ObjectiveCompletion"),
			FText::GetEmpty(),
			14,
			EscapeUIv2::TitleGold(),
			ETextJustify::Right,
			false,
			true);
		if (UHorizontalBoxSlot* DoneSlot = RowContent->AddChildToHorizontalBox(CompletionText))
		{
			DoneSlot->SetVerticalAlignment(VAlign_Center);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildQuestTrackerTree(
		UWidgetBlueprint* Blueprint,
		const FQuestTrackerTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_QuestTracker.");
			return false;
		}

		USizeBox* RootSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_QuestTrackerRoot"));
		RootSizeBox->SetMinDesiredWidth(340.0f);
		WidgetTree->RootWidget = RootSizeBox;

		UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_QuestTrackerRoot"));
		RootSizeBox->SetContent(RootOverlay);

		// Journal 右栏预览模式背板（1× 精致护角比例 948×766，HUD 模式自动 Collapsed）
		UScaleBox* JournalBackingBox = EscapeWidgetBuilderUtils::MakeNineSlice2xBox(
			WidgetTree,
			TEXT("JournalPanelBacking"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.JournalInset, 52.f, 52.f, 52.f, 52.f),
			FVector2D(948.0f, 766.0f),
			true);
		if (UWidget* JournalBackingImg = WidgetTree->FindWidget(TEXT("JournalPanelBacking")))
		{
			JournalBackingImg->SetVisibility(ESlateVisibility::Collapsed);
		}
		EscapeWidgetBuilderUtils::FillOverlaySlot(RootOverlay->AddChildToOverlay(JournalBackingBox));

		UVerticalBox* MainColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox_TrackerContent"));
		MainColumn->bIsVariable = true;
		EscapeWidgetBuilderUtils::FillOverlaySlot(RootOverlay->AddChildToOverlay(MainColumn), FMargin(0.0f));

		// 一体化任务卡片（HUD 模式下统一暗烟底衬 + 贯通左右顶底的微细边线与左古金脊，完整包覆标题、说明与全部目标行，彻底杜绝脱节空隙与亮云冲淡 0/1；Journal 模式自动折叠底衬并 Fill 占满右栏）
		UOverlay* UnifiedCard = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_UnifiedQuestCard"));
		UnifiedCard->bIsVariable = true;
		if (UVerticalBoxSlot* CardSlot = MainColumn->AddChildToVerticalBox(UnifiedCard))
		{
			CardSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			CardSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		UOverlay* HUDBodyBacking = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("HUDBodyBacking"));
		HUDBodyBacking->bIsVariable = true;
		HUDBodyBacking->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(UnifiedCard->AddChildToOverlay(HUDBodyBacking));

		UBorder* HUDScrimFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HUDCardScrim"));
		HUDScrimFill->SetBrush(FSlateColorBrush(EscapeUIv2::HudSmoke(0.80f)));
		HUDScrimFill->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(HUDBodyBacking->AddChildToOverlay(HUDScrimFill));

		// 极细 1px 顶/底/右暗金边线，使卡片在亮云背景上保持利落边界
		USizeBox* TopRuleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_HUDTopRule"));
		TopRuleSize->SetHeightOverride(1.0f);
		UBorder* TopRule = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HUDTopRule"));
		TopRule->SetBrush(FSlateColorBrush(EscapeUIv2::BorderStandard(0.40f)));
		TopRule->SetVisibility(ESlateVisibility::HitTestInvisible);
		TopRuleSize->SetContent(TopRule);
		if (UOverlaySlot* TopRuleSlot = HUDBodyBacking->AddChildToOverlay(TopRuleSize))
		{
			TopRuleSlot->SetHorizontalAlignment(HAlign_Fill);
			TopRuleSlot->SetVerticalAlignment(VAlign_Top);
		}

		USizeBox* BottomRuleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_HUDBottomRule"));
		BottomRuleSize->SetHeightOverride(1.0f);
		UBorder* BottomRule = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HUDBottomRule"));
		BottomRule->SetBrush(FSlateColorBrush(EscapeUIv2::BorderStandard(0.40f)));
		BottomRule->SetVisibility(ESlateVisibility::HitTestInvisible);
		BottomRuleSize->SetContent(BottomRule);
		if (UOverlaySlot* BottomRuleSlot = HUDBodyBacking->AddChildToOverlay(BottomRuleSize))
		{
			BottomRuleSlot->SetHorizontalAlignment(HAlign_Fill);
			BottomRuleSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		USizeBox* RightRuleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_HUDRightRule"));
		RightRuleSize->SetWidthOverride(1.0f);
		UBorder* RightRule = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HUDRightRule"));
		RightRule->SetBrush(FSlateColorBrush(EscapeUIv2::BorderStandard(0.40f)));
		RightRule->SetVisibility(ESlateVisibility::HitTestInvisible);
		RightRuleSize->SetContent(RightRule);
		if (UOverlaySlot* RightRuleSlot = HUDBodyBacking->AddChildToOverlay(RightRuleSize))
		{
			RightRuleSlot->SetHorizontalAlignment(HAlign_Right);
			RightRuleSlot->SetVerticalAlignment(VAlign_Fill);
		}

		USizeBox* LeftAccentSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_HUDLeftAccent"));
		LeftAccentSize->SetWidthOverride(2.0f);
		UBorder* LeftAccent = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_HUDLeftAccent"));
		LeftAccent->SetBrush(FSlateColorBrush(EscapeUIv2::TitleGold(0.90f)));
		LeftAccent->SetVisibility(ESlateVisibility::HitTestInvisible);
		LeftAccentSize->SetContent(LeftAccent);
		if (UOverlaySlot* AccentSlot = HUDBodyBacking->AddChildToOverlay(LeftAccentSize))
		{
			AccentSlot->SetHorizontalAlignment(HAlign_Left);
			AccentSlot->SetVerticalAlignment(VAlign_Fill);
		}

		UVerticalBox* QuestBody = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox_QuestBody"));
		EscapeWidgetBuilderUtils::FillOverlaySlot(UnifiedCard->AddChildToOverlay(QuestBody));

		UOverlay* HeaderOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_TrackerHeader"));
		if (UVerticalBoxSlot* HeaderSlot = QuestBody->AddChildToVerticalBox(HeaderOverlay))
		{
			HeaderSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		UImage* HUDRibbon = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("HUDHeaderBacking"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.HUDRibbon, 36.f, 0.f, 140.f, 0.f),
			true);
		HUDRibbon->SetRenderOpacity(0.55f);
		EscapeWidgetBuilderUtils::FillOverlaySlot(HeaderOverlay->AddChildToOverlay(HUDRibbon));

		UVerticalBox* HeaderTextBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox_HeaderText"));
		EscapeWidgetBuilderUtils::FillOverlaySlot(HeaderOverlay->AddChildToOverlay(HeaderTextBox), FMargin(16.0f, 10.0f, 14.0f, 6.0f));

		UHorizontalBox* CaptionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox_HeaderCaption"));
		if (UVerticalBoxSlot* CapSlot = HeaderTextBox->AddChildToVerticalBox(CaptionRow))
		{
			CapSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		}

		UTextBlock* HeaderCaption = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_HeaderCaption"),
			FText::FromString(TEXT("当前追踪")),
			13,
			EscapeUIv2::SubheadStone(),
			ETextJustify::Left,
			false,
			true,
			60);
		if (UHorizontalBoxSlot* CapLeft = CaptionRow->AddChildToHorizontalBox(HeaderCaption))
		{
			CapLeft->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CapLeft->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* QuestStateText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestState"),
			FText::FromString(TEXT("进行中")),
			13,
			EscapeUIv2::LuminousTeal(),
			ETextJustify::Right,
			false,
			true,
			40);
		if (UHorizontalBoxSlot* StateSlot = CaptionRow->AddChildToHorizontalBox(QuestStateText))
		{
			StateSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* QuestTitleText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestTitle"),
			FText::FromString(TEXT("星月引路")),
			21,
			EscapeUIv2::TitleGold(),
			ETextJustify::Left,
			true,
			true,
			40);
		HeaderTextBox->AddChildToVerticalBox(QuestTitleText);

		// 氧化古铜星月分隔线（紧致过渡至任务说明）
		USizeBox* DividerBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_Divider"));
		DividerBox->SetHeightOverride(8.0f);
		UImage* DividerImage = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_Divider"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider));
		DividerBox->SetContent(DividerImage);
		if (UVerticalBoxSlot* DivSlot = QuestBody->AddChildToVerticalBox(DividerBox))
		{
			DivSlot->SetHorizontalAlignment(HAlign_Fill);
			DivSlot->SetPadding(FMargin(14.0f, 4.0f, 14.0f, 4.0f));
		}

		// 任务说明与奖励摘要
		UTextBlock* DescriptionText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestDescription"),
			FText::FromString(TEXT("探索遗迹回廊，寻回失落的圣所钥匙。")),
			15,
			EscapeUIv2::BodyIvory(),
			ETextJustify::Left,
			true,
			true);
		DescriptionText->SetLineHeightPercentage(1.45f);
		if (UVerticalBoxSlot* DescSlot = QuestBody->AddChildToVerticalBox(DescriptionText))
		{
			DescSlot->SetHorizontalAlignment(HAlign_Fill);
			DescSlot->SetPadding(FMargin(16.0f, 4.0f, 14.0f, 8.0f));
		}

		// Journal 模式阶段目标分区标题（HUD 模式默认 Collapsed）
		UTextBlock* ObjectivesCaption = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_ObjectivesCaption"),
			FText::FromString(TEXT("阶段目标")),
			13,
			EscapeUIv2::SubheadStone(),
			ETextJustify::Left,
			false,
			true,
			60);
		ObjectivesCaption->SetVisibility(ESlateVisibility::Collapsed);
		if (UVerticalBoxSlot* ObjCapSlot = QuestBody->AddChildToVerticalBox(ObjectivesCaption))
		{
			ObjCapSlot->SetHorizontalAlignment(HAlign_Fill);
			ObjCapSlot->SetPadding(FMargin(16.0f, 12.0f, 16.0f, 6.0f));
		}

		// 动态目标滚动列表（严禁预填子行；HUD 模式限高 180px 且贴紧包覆于统一暗烟卡片内，Journal 模式解除限高并 Fill）
		USizeBox* ObjectivesScrollBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ObjectivesScroll"));
		ObjectivesScrollBox->bIsVariable = true;
		ObjectivesScrollBox->SetMaxDesiredHeight(180.0f);
		if (UVerticalBoxSlot* ScrollWrapSlot = QuestBody->AddChildToVerticalBox(ObjectivesScrollBox))
		{
			ScrollWrapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			ScrollWrapSlot->SetHorizontalAlignment(HAlign_Fill);
			ScrollWrapSlot->SetPadding(FMargin(10.0f, 0.0f, 10.0f, 10.0f));
		}

		UScrollBox* ObjectivesScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_Objectives"));
		ObjectivesScroll->bIsVariable = true;
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(ObjectivesScroll);
		ObjectivesScrollBox->SetContent(ObjectivesScroll);

		UVerticalBox* ObjectiveList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_ObjectiveList"));
		ObjectiveList->bIsVariable = true;
		if (UScrollBoxSlot* ListSlot = Cast<UScrollBoxSlot>(ObjectivesScroll->AddChild(ObjectiveList)))
		{
			ListSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		// 底部追踪/取消追踪按钮（固定克制宽度 240×46 右对齐，彻底杜绝全宽拉条与花角碰撞）
		USizeBox* TrackBtnBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_TrackQuestButton"));
		TrackBtnBox->SetWidthOverride(240.0f);
		TrackBtnBox->SetHeightOverride(46.0f);
		if (UVerticalBoxSlot* BtnBoxSlot = MainColumn->AddChildToVerticalBox(TrackBtnBox))
		{
			BtnBoxSlot->SetHorizontalAlignment(HAlign_Right);
			BtnBoxSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
		}

		UButton* TrackButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_TrackQuest"));
		TrackButton->bIsVariable = true;
		TrackButton->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());
		TrackBtnBox->SetContent(TrackButton);

		UTextBlock* TrackLabel = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_TrackQuestLabel"),
			FText::FromString(TEXT("追踪任务")),
			16,
			EscapeUIv2::TitleGold(),
			ETextJustify::Center,
			false,
			true,
			40);
		TrackButton->SetContent(TrackLabel);
		if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(TrackLabel->Slot))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgets()
{
	FString Error;
	const bool bSucceeded = BuildQuestTrackerWidgetsAtPath(
		QuestTrackerWidgetBuilder::DefaultAssetDirectory,
		Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("QuestTracker UI build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory,
		QuestTrackerWidgetBuilder::ContextLabel,
		OutError))
	{
		return false;
	}

	QuestTrackerWidgetBuilder::FQuestTrackerTextures Textures;
	if (!QuestTrackerWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* ObjectiveRowBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestObjectiveRow"),
		UQuestObjectiveRowWidget::StaticClass(),
		OutError);
	if (!ObjectiveRowBlueprint
		|| !QuestTrackerWidgetBuilder::BuildObjectiveRowTree(ObjectiveRowBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			ObjectiveRowBlueprint,
			TEXT("WBP_QuestObjectiveRow"),
			OutError,
			UQuestObjectiveRowWidget::StaticClass()))
	{
		return false;
	}

	UWidgetBlueprint* TrackerBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestTracker"),
		UQuestTrackerWidget::StaticClass(),
		OutError);
	if (!TrackerBlueprint
		|| !QuestTrackerWidgetBuilder::BuildQuestTrackerTree(TrackerBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			TrackerBlueprint,
			TEXT("WBP_QuestTracker"),
			OutError,
			UQuestTrackerWidget::StaticClass()))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::ConfigureWidgetClassProperty(
		TrackerBlueprint,
		UQuestTrackerWidget::StaticClass(),
		TEXT("QuestObjectiveRowClass"),
		ObjectiveRowBlueprint->GeneratedClass,
		OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ ObjectiveRowBlueprint, TrackerBlueprint },
		AssetDirectory,
		QuestTrackerWidgetBuilder::ContextLabel,
		OutError);
}
