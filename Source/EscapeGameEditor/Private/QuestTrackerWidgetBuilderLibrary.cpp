#include "QuestTrackerWidgetBuilderLibrary.h"

#include "AssetToolsModule.h"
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
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace QuestTrackerWidgetBuilder
{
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

	UTexture2D* LoadRequiredTexture(const TCHAR* ObjectPath, FString& OutError)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(TEXT("Required quest UI texture is missing: %s"), ObjectPath);
		}
		return Texture;
	}

	bool LoadRequiredTextures(FQuestTrackerTextures& OutTextures, FString& OutError)
	{
		OutTextures.TrackerRoot = LoadRequiredTexture(TrackerRootTexturePath, OutError);
		if (!OutTextures.TrackerRoot)
		{
			return false;
		}

		OutTextures.Header = LoadRequiredTexture(HeaderTexturePath, OutError);
		if (!OutTextures.Header)
		{
			return false;
		}

		OutTextures.MainCard = LoadRequiredTexture(MainCardTexturePath, OutError);
		if (!OutTextures.MainCard)
		{
			return false;
		}

		OutTextures.ObjectiveRow = LoadRequiredTexture(ObjectiveRowTexturePath, OutError);
		if (!OutTextures.ObjectiveRow)
		{
			return false;
		}

		OutTextures.Divider = LoadRequiredTexture(DividerTexturePath, OutError);
		if (!OutTextures.Divider)
		{
			return false;
		}

		OutTextures.FoldRow = LoadRequiredTexture(FoldRowTexturePath, OutError);
		return OutTextures.FoldRow != nullptr;
	}

	UWidgetBlueprint* LoadOrCreateWidgetBlueprint(
		const FString& AssetDirectory,
		const FString& AssetName,
		UClass* ParentClass,
		FString& OutError)
	{
		const FString ObjectPath = FString::Printf(
			TEXT("%s/%s.%s"),
			*AssetDirectory,
			*AssetName,
			*AssetName);
		UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
		if (!Blueprint)
		{
			UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
			Factory->ParentClass = ParentClass;

			IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
			Blueprint = Cast<UWidgetBlueprint>(AssetTools.CreateAsset(
				AssetName,
				AssetDirectory,
				UWidgetBlueprint::StaticClass(),
				Factory));
		}

		if (!Blueprint)
		{
			OutError = FString::Printf(TEXT("Could not create Widget Blueprint: %s"), *ObjectPath);
			return nullptr;
		}

		if (Blueprint->ParentClass != ParentClass)
		{
			Blueprint->Modify();
			Blueprint->ParentClass = ParentClass;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}

		return Blueprint;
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

	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D Position,
		const FVector2D Size,
		const int32 ZOrder)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0.0f));
		Slot->SetAlignment(FVector2D::ZeroVector);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
		return Slot;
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

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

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

		AddToCanvas(
			Canvas,
			MakeImage(WidgetTree, TEXT("Image_ObjectiveBackground"), ObjectiveRowTexture),
			FVector2D::ZeroVector,
			FVector2D(ObjectiveRowWidth, ObjectiveBackgroundHeight),
			0);

		UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			TEXT("HorizontalBox_ObjectiveContent"));
		AddToCanvas(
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

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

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

		AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_TrackerRoot"), Textures.TrackerRoot),
			FVector2D::ZeroVector,
			FVector2D(TrackerMasterWidth, TrackerMasterHeight),
			0);

		AddToCanvas(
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
		AddToCanvas(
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
		AddToCanvas(
			MasterCanvas,
			State,
			FVector2D(168.0f, 118.0f),
			FVector2D(160.0f, 24.0f),
			2);

		AddToCanvas(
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
		AddToCanvas(
			MasterCanvas,
			Description,
			FVector2D(45.0f, 260.0f),
			FVector2D(406.0f, 220.0f),
			2);

		UScrollBox* ObjectiveScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(),
			TEXT("ScrollBox_Objectives"));
		ObjectiveScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		AddToCanvas(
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

		AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_Divider"), Textures.Divider),
			FVector2D(36.0f, 766.0f),
			FVector2D(424.0f, 34.0f),
			1);

		AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_FoldRow"), Textures.FoldRow),
			FVector2D(27.0f, 814.0f),
			FVector2D(442.0f, 69.0f),
			1);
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
	if (!FPackageName::IsValidLongPackageName(AssetDirectory)
		|| !AssetDirectory.StartsWith(TEXT("/Game/")))
	{
		OutError = FString::Printf(TEXT("Invalid quest UI asset directory: %s"), *AssetDirectory);
		return false;
	}

	QuestTrackerWidgetBuilder::FQuestTrackerTextures Textures;
	if (!QuestTrackerWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* RowBlueprint = QuestTrackerWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestObjectiveRow"),
		UQuestObjectiveRowWidget::StaticClass(),
		OutError);
	if (!RowBlueprint
		|| !QuestTrackerWidgetBuilder::BuildObjectiveRowTree(
			RowBlueprint,
			Textures.ObjectiveRow,
			OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(RowBlueprint);
	if (!RowBlueprint->GeneratedClass || RowBlueprint->Status == BS_Error)
	{
		OutError = TEXT("WBP_QuestObjectiveRow failed to compile.");
		return false;
	}

	UWidgetBlueprint* TrackerBlueprint = QuestTrackerWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestTracker"),
		UQuestTrackerWidget::StaticClass(),
		OutError);
	if (!TrackerBlueprint
		|| !QuestTrackerWidgetBuilder::BuildTrackerTree(TrackerBlueprint, Textures, OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(TrackerBlueprint);
	if (!TrackerBlueprint->GeneratedClass || TrackerBlueprint->Status == BS_Error)
	{
		OutError = TEXT("WBP_QuestTracker failed to compile.");
		return false;
	}

	FClassProperty* RowClassProperty = FindFProperty<FClassProperty>(
		UQuestTrackerWidget::StaticClass(),
		TEXT("QuestObjectiveRowClass"));
	if (!RowClassProperty)
	{
		OutError = TEXT("UQuestTrackerWidget.QuestObjectiveRowClass property was not found.");
		return false;
	}

	UObject* TrackerDefaultObject = TrackerBlueprint->GeneratedClass->GetDefaultObject();
	TrackerDefaultObject->Modify();
	RowClassProperty->SetObjectPropertyValue_InContainer(
		TrackerDefaultObject,
		RowBlueprint->GeneratedClass);
	TrackerBlueprint->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(RowBlueprint->GetOutermost());
	PackagesToSave.Add(TrackerBlueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(
			TEXT("Could not save quest tracker Widget Blueprints under: %s"),
			*AssetDirectory);
		return false;
	}

	return true;
}
