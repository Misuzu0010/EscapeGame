#include "QuestTrackerWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

namespace QuestTrackerWidgetBuilder
{
	const TCHAR* ContextLabel = TEXT("quest UI");

	constexpr float TrackerDisplayWidth = 248.0f;
	constexpr float TrackerDisplayHeight = 467.0f;
	constexpr float TrackerMasterWidth = 496.0f;
	constexpr float TrackerMasterHeight = 934.0f;
	constexpr float ObjectiveRowWidth = 444.0f;
	constexpr float ObjectiveRowHeight = 80.0f;
	constexpr float ObjectiveBackgroundHeight = 64.0f;

	const TCHAR* TrackerRootTexturePath =
		TEXT("/Game/UI/Quest/frames/T_tracker_root_frame.T_tracker_root_frame");
	const TCHAR* HeaderTexturePath =
		TEXT("/Game/UI/Quest/panels/T_quest_header_plate.T_quest_header_plate");
	const TCHAR* MainCardTexturePath =
		TEXT("/Game/UI/Quest/panels/T_main_quest_card.T_main_quest_card");
	const TCHAR* ObjectiveRowTexturePath =
		TEXT("/Game/UI/Quest/objective_rows/T_objective_row_normal.T_objective_row_normal");
	const TCHAR* DividerTexturePath =
		TEXT("/Game/UI/Quest/dividers/T_celestial_divider.T_celestial_divider");
	const TCHAR* FoldRowTexturePath =
		TEXT("/Game/UI/Quest/objective_rows/T_side_quest_fold_row.T_side_quest_fold_row");

	struct FQuestTrackerTextures
	{
		TObjectPtr<UTexture2D> TrackerRoot;
		TObjectPtr<UTexture2D> Header;
		TObjectPtr<UTexture2D> MainCard;
		TObjectPtr<UTexture2D> ObjectiveRow;
		TObjectPtr<UTexture2D> Divider;
		TObjectPtr<UTexture2D> FoldRow;
	};

	bool LoadRequiredTextures(FQuestTrackerTextures& OutTextures, FString& OutError)
	{
		auto LoadTex = [&OutError](const TCHAR* Path)
		{
			return EscapeWidgetBuilderUtils::LoadRequiredTexture(Path, OutError, ContextLabel);
		};

		OutTextures.TrackerRoot = LoadTex(TrackerRootTexturePath);
		if (!OutTextures.TrackerRoot) return false;
		OutTextures.Header = LoadTex(HeaderTexturePath);
		if (!OutTextures.Header) return false;
		OutTextures.MainCard = LoadTex(MainCardTexturePath);
		if (!OutTextures.MainCard) return false;
		OutTextures.ObjectiveRow = LoadTex(ObjectiveRowTexturePath);
		if (!OutTextures.ObjectiveRow) return false;
		OutTextures.Divider = LoadTex(DividerTexturePath);
		if (!OutTextures.Divider) return false;
		OutTextures.FoldRow = LoadTex(FoldRowTexturePath);
		return OutTextures.FoldRow != nullptr;
	}

	UImage* MakeImage(
		UWidgetTree* WidgetTree,
		const FName Name,
		UTexture2D* Texture)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->SetBrushFromTexture(Texture, true);
		return Image;
	}

	UTextBlock* MakeText(
		UWidgetTree* WidgetTree,
		const FName Name,
		const FString& PreviewText,
		const int32 FontSize,
		const ETextJustify::Type Justification,
		const bool bAutoWrap)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->bIsVariable = true;
		Text->SetText(FText::FromString(PreviewText));
		Text->SetJustification(Justification);
		Text->SetAutoWrapText(bAutoWrap);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.78f, 0.57f, 1.0f)));

		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		return Text;
	}

	bool BuildObjectiveRowTree(
		UWidgetBlueprint* Blueprint,
		UTexture2D* ObjectiveRowTexture,
		FString& OutError)
	{
		if (!Blueprint || !ObjectiveRowTexture)
		{
			OutError = TEXT("Objective row build received an invalid Blueprint or texture.");
			return false;
		}

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_ObjectiveRow"));
		Root->SetWidthOverride(ObjectiveRowWidth);
		Root->SetHeightOverride(ObjectiveRowHeight);
		WidgetTree->RootWidget = Root;

		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_ObjectiveRow"));
		Root->SetContent(Canvas);

		EscapeWidgetBuilderUtils::AddToCanvas(
			Canvas,
			MakeImage(WidgetTree, TEXT("Image_ObjectiveBackground"), ObjectiveRowTexture),
			FVector2D::ZeroVector,
			FVector2D(ObjectiveRowWidth, ObjectiveBackgroundHeight),
			0);

		UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			TEXT("HorizontalBox_ObjectiveContent"));
		EscapeWidgetBuilderUtils::AddToCanvas(
			Canvas,
			Content,
			FVector2D(34.0f, 8.0f),
			FVector2D(376.0f, 48.0f),
			1);

		UTextBlock* Completion = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveCompletion"),
			TEXT(""),
			18,
			ETextJustify::Center,
			false);
		UHorizontalBoxSlot* CompletionSlot = Content->AddChildToHorizontalBox(Completion);
		CompletionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		CompletionSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		CompletionSlot->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Description = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveDescription"),
			TEXT("Objective"),
			18,
			ETextJustify::Left,
			false);
		UHorizontalBoxSlot* DescriptionSlot = Content->AddChildToHorizontalBox(Description);
		DescriptionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DescriptionSlot->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Progress = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveProgress"),
			TEXT("0 / 0"),
			18,
			ETextJustify::Right,
			false);
		UHorizontalBoxSlot* ProgressSlot = Content->AddChildToHorizontalBox(Progress);
		ProgressSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ProgressSlot->SetPadding(FMargin(12.0f, 0.0f, 0.0f, 0.0f));
		ProgressSlot->SetVerticalAlignment(VAlign_Center);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildTrackerTree(
		UWidgetBlueprint* Blueprint,
		const FQuestTrackerTextures& Textures,
		FString& OutError)
	{
		if (!Blueprint
			|| !Textures.TrackerRoot
			|| !Textures.Header
			|| !Textures.MainCard
			|| !Textures.Divider
			|| !Textures.FoldRow)
		{
			OutError = TEXT("Tracker build received an invalid Blueprint or texture set.");
			return false;
		}

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

		USizeBox* DisplayRoot = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestTrackerDisplay"));
		DisplayRoot->SetWidthOverride(TrackerDisplayWidth);
		DisplayRoot->SetHeightOverride(TrackerDisplayHeight);
		WidgetTree->RootWidget = DisplayRoot;

		UScaleBox* DisplayScaleBox = WidgetTree->ConstructWidget<UScaleBox>(
			UScaleBox::StaticClass(),
			TEXT("ScaleBox_QuestTrackerDisplay"));
		DisplayScaleBox->SetStretch(EStretch::ScaleToFit);
		DisplayScaleBox->SetStretchDirection(EStretchDirection::Both);
		DisplayRoot->SetContent(DisplayScaleBox);

		USizeBox* MasterRoot = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestTrackerMaster"));
		MasterRoot->SetWidthOverride(TrackerMasterWidth);
		MasterRoot->SetHeightOverride(TrackerMasterHeight);
		DisplayScaleBox->AddChild(MasterRoot);

		UCanvasPanel* MasterCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_QuestTrackerMaster"));
		MasterRoot->SetContent(MasterCanvas);

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_TrackerRoot"), Textures.TrackerRoot),
			FVector2D::ZeroVector,
			FVector2D(TrackerMasterWidth, TrackerMasterHeight),
			0);

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_Header"), Textures.Header),
			FVector2D(8.0f, 0.0f),
			FVector2D(480.0f, 210.0f),
			1);

		UTextBlock* Title = MakeText(
			WidgetTree,
			TEXT("Text_QuestTitle"),
			TEXT("Quest Title"),
			24,
			ETextJustify::Center,
			false);
		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			Title,
			FVector2D(72.0f, 84.0f),
			FVector2D(352.0f, 30.0f),
			2);

		UTextBlock* State = MakeText(
			WidgetTree,
			TEXT("Text_QuestState"),
			TEXT("Active"),
			16,
			ETextJustify::Center,
			false);
		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			State,
			FVector2D(168.0f, 118.0f),
			FVector2D(160.0f, 24.0f),
			2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_MainCard"), Textures.MainCard),
			FVector2D(20.0f, 228.0f),
			FVector2D(456.0f, 290.0f),
			1);

		UTextBlock* Description = MakeText(
			WidgetTree,
			TEXT("Text_QuestDescription"),
			TEXT("Quest description"),
			18,
			ETextJustify::Left,
			true);
		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			Description,
			FVector2D(45.0f, 260.0f),
			FVector2D(406.0f, 220.0f),
			2);

		UScrollBox* ObjectiveScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(),
			TEXT("ScrollBox_Objectives"));
		ObjectiveScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			ObjectiveScroll,
			FVector2D(26.0f, 526.0f),
			FVector2D(444.0f, 240.0f),
			1);

		UVerticalBox* ObjectiveList = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("VerticalBox_ObjectiveList"));
		ObjectiveList->bIsVariable = true;
		ObjectiveScroll->AddChild(ObjectiveList);

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_Divider"), Textures.Divider),
			FVector2D(36.0f, 766.0f),
			FVector2D(424.0f, 34.0f),
			1);

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_FoldRow"), Textures.FoldRow),
			FVector2D(27.0f, 814.0f),
			FVector2D(442.0f, 69.0f),
			1);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgets()
{
	FString Error;
	const bool bSucceeded = BuildQuestTrackerWidgetsAtPath(TEXT("/Game/UI/Quest"), Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Quest tracker widget build failed: %s"), *Error);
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

	UWidgetBlueprint* RowBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestObjectiveRow"),
		UQuestObjectiveRowWidget::StaticClass(),
		OutError);
	if (!RowBlueprint
		|| !QuestTrackerWidgetBuilder::BuildObjectiveRowTree(
			RowBlueprint,
			Textures.ObjectiveRow,
			OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			RowBlueprint,
			TEXT("WBP_QuestObjectiveRow"),
			OutError))
	{
		return false;
	}

	UWidgetBlueprint* TrackerBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestTracker"),
		UQuestTrackerWidget::StaticClass(),
		OutError);
	if (!TrackerBlueprint
		|| !QuestTrackerWidgetBuilder::BuildTrackerTree(TrackerBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			TrackerBlueprint,
			TEXT("WBP_QuestTracker"),
			OutError))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::ConfigureWidgetClassProperty(
		TrackerBlueprint,
		UQuestTrackerWidget::StaticClass(),
		TEXT("QuestObjectiveRowClass"),
		RowBlueprint->GeneratedClass,
		OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ RowBlueprint, TrackerBlueprint },
		AssetDirectory,
		TEXT("quest tracker"),
		OutError);
}
