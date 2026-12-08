#include "QuestJournalWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/EscapeUIStyleTokens.h"
#include "UI/QuestJournalWidget.h"
#include "UI/QuestListRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

namespace QuestJournalWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Quest/QuestJournal");
	const TCHAR* TrackerWidgetPath = TEXT("/Game/UI/Quest/QuestTrack/WBP_QuestTracker.WBP_QuestTracker");
	const TCHAR* ContextLabel = TEXT("QuestJournal");

	constexpr float ReferenceWidth = 1920.0f;
	constexpr float ReferenceHeight = 1080.0f;

	struct FQuestJournalTextures
	{
		UTexture2D* MainPanel = nullptr;
		UTexture2D* InsetPanel = nullptr;
		UTexture2D* Divider = nullptr;
		UTexture2D* RowNormal = nullptr;
		UTexture2D* RowHover = nullptr;
		UTexture2D* RowSelected = nullptr;
		UTexture2D* BadgeActive = nullptr;
	};

	bool LoadRequiredTextures(FQuestJournalTextures& OutTextures, FString& OutError)
	{
		OutTextures.MainPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelMain, OutError, ContextLabel);
		OutTextures.InsetPanel = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::PanelInset, OutError, ContextLabel);
		OutTextures.Divider = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::DividerCrescent, OutError, ContextLabel);
		OutTextures.RowNormal = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestRowNormal, OutError, ContextLabel);
		OutTextures.RowHover = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestRowHover, OutError, ContextLabel);
		OutTextures.RowSelected = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestRowSelected, OutError, ContextLabel);
		OutTextures.BadgeActive = EscapeWidgetBuilderUtils::LoadRequiredTexture(EscapeUIv2::Textures::QuestBadgeActive, OutError, ContextLabel);

		return OutTextures.MainPanel
			&& OutTextures.InsetPanel
			&& OutTextures.Divider
			&& OutTextures.RowNormal
			&& OutTextures.RowHover
			&& OutTextures.RowSelected
			&& OutTextures.BadgeActive;
	}

	bool BuildQuestRowTree(
		UWidgetBlueprint* Blueprint,
		const FQuestJournalTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_QuestRow.");
			return false;
		}

		USizeBox* RootSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_QuestRowRoot"));
		RootSizeBox->SetHeightOverride(84.0f);
		WidgetTree->RootWidget = RootSizeBox;

		UOverlay* RowOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_QuestRow"));
		RootSizeBox->SetContent(RowOverlay);

		FButtonStyle RowBtnStyle;
		RowBtnStyle.Normal = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.RowNormal, 42.f, 0.f, 48.f, 0.f);
		RowBtnStyle.Hovered = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.RowHover, 42.f, 0.f, 48.f, 0.f);
		RowBtnStyle.Pressed = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.RowSelected, 42.f, 0.f, 48.f, 0.f);
		RowBtnStyle.Disabled = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.RowNormal, 42.f, 0.f, 48.f, 0.f, FLinearColor(0.5f, 0.5f, 0.5f, 0.6f));
		RowBtnStyle.NormalPadding = FMargin(0.0f);
		RowBtnStyle.PressedPadding = FMargin(0.0f);

		UButton* SelectButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Button_SelectQuest"));
		SelectButton->bIsVariable = true;
		SelectButton->SetStyle(RowBtnStyle);
		EscapeWidgetBuilderUtils::FillOverlaySlot(RowOverlay->AddChildToOverlay(SelectButton), FMargin(0.0f, 0.0f, 0.0f, 8.0f));

		UImage* SelectedOverlay = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_SelectedBackground"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.RowSelected, 42.f, 0.f, 48.f, 0.f),
			true);
		SelectedOverlay->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::FillOverlaySlot(RowOverlay->AddChildToOverlay(SelectedOverlay), FMargin(0.0f, 0.0f, 0.0f, 8.0f));

		UHorizontalBox* ContentRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox_QuestRowContent"));
		ContentRow->SetVisibility(ESlateVisibility::HitTestInvisible);
		EscapeWidgetBuilderUtils::FillOverlaySlot(RowOverlay->AddChildToOverlay(ContentRow), FMargin(24.0f, 12.0f, 22.0f, 16.0f));

		USizeBox* BadgeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_QuestBadge"));
		BadgeBox->SetWidthOverride(30.0f);
		BadgeBox->SetHeightOverride(30.0f);
		UImage* BadgeImg = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_QuestBadge"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.BadgeActive),
			true);
		BadgeBox->SetContent(BadgeImg);
		if (UHorizontalBoxSlot* BadgeSlot = ContentRow->AddChildToHorizontalBox(BadgeBox))
		{
			BadgeSlot->SetVerticalAlignment(VAlign_Center);
			BadgeSlot->SetPadding(FMargin(0.0f, 0.0f, 14.0f, 0.0f));
		}

		UVerticalBox* TextCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox_QuestRowTexts"));
		if (UHorizontalBoxSlot* ColSlot = ContentRow->AddChildToHorizontalBox(TextCol))
		{
			ColSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ColSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* TitleText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestTitle"),
			FText::FromString(TEXT("任务名称")),
			18,
			EscapeUIv2::BodyIvory(),
			ETextJustify::Left,
			false,
			true);
		TextCol->AddChildToVerticalBox(TitleText);

		UTextBlock* StatusText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestStatus"),
			FText::FromString(TEXT("进行中")),
			13,
			EscapeUIv2::SubheadStone(),
			ETextJustify::Left,
			false,
			true);
		if (UVerticalBoxSlot* StatusSlot = TextCol->AddChildToVerticalBox(StatusText))
		{
			StatusSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		}

		UTextBlock* DistanceText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestDistance"),
			FText::FromString(TEXT("--")),
			13,
			EscapeUIv2::MutedCaption(),
			ETextJustify::Right,
			false,
			true);
		if (UHorizontalBoxSlot* DistSlot = ContentRow->AddChildToHorizontalBox(DistanceText))
		{
			DistSlot->SetVerticalAlignment(VAlign_Center);
			DistSlot->SetPadding(FMargin(10.0f, 0.0f, 0.0f, 0.0f));
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildQuestJournalTree(
		UWidgetBlueprint* Blueprint,
		const FQuestJournalTextures& Textures,
		UClass* TrackerWidgetClass,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_QuestJournal.");
			return false;
		}

		USafeZone* SafeZone = WidgetTree->ConstructWidget<USafeZone>(USafeZone::StaticClass(), TEXT("SafeZone_Root"));
		WidgetTree->RootWidget = SafeZone;

		UCanvasPanel* ViewportCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_Viewport"));
		SafeZone->SetContent(ViewportCanvas);

		UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Scrim->SetBrush(FSlateColorBrush(EscapeUIv2::HudSmoke(0.82f)));
		EscapeWidgetBuilderUtils::AddFillToCanvas(ViewportCanvas, Scrim, 0);

		UScaleBox* ReferenceScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_ReferenceCanvas"));
		ReferenceScale->SetStretch(EStretch::ScaleToFit);
		ReferenceScale->SetStretchDirection(EStretchDirection::Both);
		EscapeWidgetBuilderUtils::AddFillToCanvas(ViewportCanvas, ReferenceScale, 1);

		USizeBox* ReferenceSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ReferenceCanvas"));
		ReferenceSize->SetWidthOverride(ReferenceWidth);
		ReferenceSize->SetHeightOverride(ReferenceHeight);
		ReferenceScale->SetContent(ReferenceSize);

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_Root"));
		ReferenceSize->SetContent(RootCanvas);

		const FVector2D PanelOrigin(140.0f, 80.0f);
		const FVector2D PanelSize(1640.0f, 920.0f);

		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, RootCanvas, TEXT("Image_PanelMain"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.MainPanel, 92.f, 92.f, 92.f, 92.f),
			PanelOrigin, PanelSize, 1);

		UButton* NavAttrBtn = nullptr;
		UButton* NavInvBtn = nullptr;
		UButton* NavQuestBtn = nullptr;
		UButton* CloseBtn = nullptr;
		if (!EscapeWidgetBuilderUtils::BuildUnifiedMenuHeader(
			WidgetTree,
			RootCanvas,
			PanelOrigin,
			FText::FromString(TEXT("任务日志")),
			2,
			TEXT("Button_NavAttributes"),
			TEXT("Button_NavInventory"),
			TEXT("Button_NavQuestCurrent"),
			TEXT("Button_CloseJournal"),
			NavAttrBtn,
			NavInvBtn,
			NavQuestBtn,
			CloseBtn,
			OutError))
		{
			return false;
		}

		// 左侧任务列表栏（580×766，1× 精致护角 + 32px 安全内距彻底避让花角）
		const FVector2D LeftPos = PanelOrigin + FVector2D(44.0f, 112.0f);
		const FVector2D LeftSize(580.0f, 766.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, RootCanvas, TEXT("Image_QuestListInset"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.InsetPanel, 52.f, 52.f, 52.f, 52.f),
			LeftPos, LeftSize, 2);

		UTextBlock* ListHeader = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("Text_QuestListHeader"),
			FText::FromString(TEXT("进行中的任务")),
			14,
			EscapeUIv2::SubheadStone(),
			ETextJustify::Left,
			false,
			false,
			60);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, ListHeader, LeftPos + FVector2D(32.0f, 30.0f), FVector2D(320.0f, 24.0f), 3);

		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_QuestListDivider"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.Divider)),
			LeftPos + FVector2D(32.0f, 62.0f), FVector2D(516.0f, 10.0f), 3);

		UScrollBox* QuestListScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_QuestList"));
		QuestListScroll->bIsVariable = true;
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(QuestListScroll);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, QuestListScroll, LeftPos + FVector2D(28.0f, 84.0f), FVector2D(524.0f, 608.0f), 3);

		UVerticalBox* QuestListBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VerticalBox_QuestList"));
		QuestListBox->bIsVariable = true;
		if (UScrollBoxSlot* ListSlot = Cast<UScrollBoxSlot>(QuestListScroll->AddChild(QuestListBox)))
		{
			ListSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("Text_QuestListHint"),
				FText::FromString(TEXT("单击条目预览详情 · 右侧可切换追踪状态")),
				12, EscapeUIv2::MutedCaption(), ETextJustify::Center, false, false, 30),
			LeftPos + FVector2D(32.0f, 712.0f), FVector2D(516.0f, 24.0f), 3);

		// 右侧内嵌 WBP_QuestTracker（948×766，严格命名为 QuestTrackWidget 匹配 UQuestJournalWidget 绑定）
		UQuestTrackerWidget* EmbeddedTracker = WidgetTree->ConstructWidget<UQuestTrackerWidget>(
			TrackerWidgetClass,
			TEXT("QuestTrackWidget"));
		if (!EmbeddedTracker)
		{
			OutError = TEXT("Could not instantiate embedded WBP_QuestTracker inside WBP_QuestJournal.");
			return false;
		}
		EmbeddedTracker->bIsVariable = true;
		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EmbeddedTracker,
			PanelOrigin + FVector2D(648.0f, 112.0f),
			FVector2D(948.0f, 766.0f),
			3);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidget()
{
	FString Error;
	const bool bSucceeded = BuildQuestJournalWidgetAtPath(
		QuestJournalWidgetBuilder::DefaultAssetDirectory,
		Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("QuestJournal UI build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidgetAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory,
		QuestJournalWidgetBuilder::ContextLabel,
		OutError))
	{
		return false;
	}

	QuestJournalWidgetBuilder::FQuestJournalTextures Textures;
	if (!QuestJournalWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* TrackerBlueprint = LoadObject<UWidgetBlueprint>(
		nullptr,
		QuestJournalWidgetBuilder::TrackerWidgetPath);
	if (!TrackerBlueprint || !TrackerBlueprint->GeneratedClass
		|| !TrackerBlueprint->GeneratedClass->IsChildOf(UQuestTrackerWidget::StaticClass()))
	{
		OutError = FString::Printf(
			TEXT("Required WBP_QuestTracker is missing or invalid: %s"),
			QuestJournalWidgetBuilder::TrackerWidgetPath);
		return false;
	}

	UWidgetBlueprint* RowBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestRow"),
		UQuestListRowWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Reparent,
		TEXT("QuestRow Widget Blueprint"));
	if (!RowBlueprint
		|| !QuestJournalWidgetBuilder::BuildQuestRowTree(RowBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			RowBlueprint,
			TEXT("WBP_QuestRow"),
			OutError,
			UQuestListRowWidget::StaticClass()))
	{
		return false;
	}

	UWidgetBlueprint* JournalBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestJournal"),
		UQuestJournalWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Reparent,
		TEXT("QuestJournal Widget Blueprint"));
	if (!JournalBlueprint
		|| !QuestJournalWidgetBuilder::BuildQuestJournalTree(
			JournalBlueprint,
			Textures,
			TrackerBlueprint->GeneratedClass,
			OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			JournalBlueprint,
			TEXT("WBP_QuestJournal"),
			OutError,
			UQuestJournalWidget::StaticClass()))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::ConfigureWidgetClassProperty(
		JournalBlueprint,
		UQuestJournalWidget::StaticClass(),
		TEXT("QuestRowClass"),
		RowBlueprint->GeneratedClass,
		OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ RowBlueprint, JournalBlueprint },
		AssetDirectory,
		QuestJournalWidgetBuilder::ContextLabel,
		OutError);
}
