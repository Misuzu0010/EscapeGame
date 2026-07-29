#include "QuestTrackerWidgetBuilderLibrary.h"

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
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
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/OverlaySlot.h"
#include "UI/QuestObjectiveRowWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace QuestTrackerWidgetBuilder
{
	constexpr float TrackerWidth = 496.0f;
	constexpr float TrackerHeight = 934.0f;
	constexpr float ObjectiveRowWidth = 594.0f;
	constexpr float ObjectiveRowHeight = 85.0f;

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

	struct FQuestTrackerTextures
	{
		TObjectPtr<UTexture2D> TrackerRoot;
		TObjectPtr<UTexture2D> Header;
		TObjectPtr<UTexture2D> MainCard;
		TObjectPtr<UTexture2D> ObjectiveRow;
		TObjectPtr<UTexture2D> Divider;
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
		return OutTextures.Divider != nullptr;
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

	void FillOverlaySlot(UOverlaySlot* Slot)
	{
		if (Slot)
		{
			Slot->SetHorizontalAlignment(HAlign_Fill);
			Slot->SetVerticalAlignment(VAlign_Fill);
		}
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

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_ObjectiveRow"));
		Root->SetContent(Overlay);
		FillOverlaySlot(Overlay->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_ObjectiveBackground"),
			ObjectiveRowTexture)));

		UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			TEXT("HorizontalBox_ObjectiveContent"));
		UOverlaySlot* ContentSlot = Overlay->AddChildToOverlay(Content);
		FillOverlaySlot(ContentSlot);
		ContentSlot->SetPadding(FMargin(38.0f, 17.0f, 42.0f, 15.0f));

		UTextBlock* Completion = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveCompletion"),
			TEXT(""),
			20,
			ETextJustify::Center,
			false);
		UHorizontalBoxSlot* CompletionSlot = Content->AddChildToHorizontalBox(Completion);
		CompletionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		CompletionSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		CompletionSlot->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Description = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveDescription"),
			TEXT("Objective"),
			21,
			ETextJustify::Left,
			false);
		UHorizontalBoxSlot* DescriptionSlot = Content->AddChildToHorizontalBox(Description);
		DescriptionSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DescriptionSlot->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Progress = MakeText(
			WidgetTree,
			TEXT("Text_ObjectiveProgress"),
			TEXT("0 / 0"),
			20,
			ETextJustify::Right,
			false);
		UHorizontalBoxSlot* ProgressSlot = Content->AddChildToHorizontalBox(Progress);
		ProgressSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ProgressSlot->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));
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
			|| !Textures.Divider)
		{
			OutError = TEXT("Tracker build received an invalid Blueprint or texture set.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestTracker"));
		Root->SetWidthOverride(TrackerWidth);
		Root->SetHeightOverride(TrackerHeight);
		WidgetTree->RootWidget = Root;

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_QuestTracker"));
		Root->SetContent(Overlay);
		FillOverlaySlot(Overlay->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_TrackerRoot"),
			Textures.TrackerRoot)));

		UCanvasPanel* Content = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_TrackerContent"));
		FillOverlaySlot(Overlay->AddChildToOverlay(Content));

		AddToCanvas(
			Content,
			MakeImage(WidgetTree, TEXT("Image_Header"), Textures.Header),
			FVector2D(0.0f, 0.0f),
			FVector2D(TrackerWidth, 190.0f),
			0);

		UTextBlock* Title = MakeText(
			WidgetTree,
			TEXT("Text_QuestTitle"),
			TEXT("Quest Title"),
			28,
			ETextJustify::Center,
			false);
		AddToCanvas(Content, Title, FVector2D(58.0f, 72.0f), FVector2D(380.0f, 42.0f), 2);

		UTextBlock* State = MakeText(
			WidgetTree,
			TEXT("Text_QuestState"),
			TEXT("Active"),
			18,
			ETextJustify::Center,
			false);
		AddToCanvas(Content, State, FVector2D(168.0f, 126.0f), FVector2D(160.0f, 30.0f), 2);

		AddToCanvas(
			Content,
			MakeImage(WidgetTree, TEXT("Image_MainCard"), Textures.MainCard),
			FVector2D(22.0f, 184.0f),
			FVector2D(452.0f, 296.0f),
			0);

		UTextBlock* Description = MakeText(
			WidgetTree,
			TEXT("Text_QuestDescription"),
			TEXT("Quest description"),
			20,
			ETextJustify::Left,
			true);
		AddToCanvas(Content, Description, FVector2D(58.0f, 236.0f), FVector2D(380.0f, 170.0f), 2);

		UScrollBox* ObjectiveScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(),
			TEXT("ScrollBox_Objectives"));
		ObjectiveScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		AddToCanvas(Content, ObjectiveScroll, FVector2D(26.0f, 492.0f), FVector2D(444.0f, 278.0f), 1);

		UVerticalBox* ObjectiveList = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("VerticalBox_ObjectiveList"));
		ObjectiveList->bIsVariable = true;
		ObjectiveScroll->AddChild(ObjectiveList);

		AddToCanvas(
			Content,
			MakeImage(WidgetTree, TEXT("Image_Divider"), Textures.Divider),
			FVector2D(38.0f, 786.0f),
			FVector2D(420.0f, 36.0f),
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
