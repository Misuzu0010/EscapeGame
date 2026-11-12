#include "QuestJournalWidgetBuilderLibrary.h"

#include "AssetToolsModule.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Styling/SlateTypes.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace QuestJournalWidgetBuilder
{
	constexpr float ReferenceWidth = 2048.0f;
	constexpr float ReferenceHeight = 1152.0f;
	constexpr float HalfReferenceWidth = ReferenceWidth * 0.5f;
	constexpr float PanelWidth = 650.0f;
	constexpr float PanelHeight = 827.0f;
	constexpr float SidebarWidth = 32.0f;
	constexpr float SidebarHeight = 706.0f;
	constexpr float SidebarSubWidth = 41.0f;
	constexpr float SidebarSubHeight = 220.0f;
	constexpr float TrackerWidth = 496.0f;
	constexpr float TrackerHeight = 934.0f;
	constexpr float MissionNormalWidth = 816.0f;
	constexpr float MissionNormalHeight = 159.0f;
	constexpr float MissionHoverWidth = 816.0f;
	constexpr float MissionHoverHeight = 160.0f;
	constexpr float MissionSelectedWidth = 861.0f;
	constexpr float MissionSelectedHeight = 161.0f;
	constexpr float RowScale = PanelWidth / MissionSelectedWidth;
	constexpr float RowWidth = PanelWidth;
	constexpr float RowHeight = MissionSelectedHeight * RowScale;

	const FVector2D LeftPanelPosition(
		(HalfReferenceWidth - PanelWidth) * 0.5f,
		(ReferenceHeight - PanelHeight) * 0.5f);
	const FVector2D TrackerPosition(
		HalfReferenceWidth + (HalfReferenceWidth - TrackerWidth) * 0.5f,
		(ReferenceHeight - TrackerHeight) * 0.5f);

	const TCHAR* MenuTexturePath =
		TEXT("/Game/UI/Quest/Journal_kit/T_QuestJournal_KIt.T_QuestJournal_KIt");
	const TCHAR* PanelTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_Panel.T_Panel");
	const TCHAR* SidebarTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_SideBar.T_SideBar");
	const TCHAR* SidebarSubTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_SideBarSub.T_SideBarSub");
	const TCHAR* MissionNormalTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_MissionNormal.T_MissionNormal");
	const TCHAR* MissionHoverTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_MissionHover.T_MissionHover");
	const TCHAR* MissionSelectedTexturePath =
		TEXT("/Game/UI/Quest/QuestJournal/T_MissionSelected.T_MissionSelected");
	const TCHAR* TrackerWidgetPath =
		TEXT("/Game/UI/Quest/QuestTrack/WBP_QuestTracker.WBP_QuestTracker");

	struct FQuestJournalTextures
	{
		TObjectPtr<UTexture2D> Menu;
		TObjectPtr<UTexture2D> Panel;
		TObjectPtr<UTexture2D> Sidebar;
		TObjectPtr<UTexture2D> SidebarSub;
		TObjectPtr<UTexture2D> MissionNormal;
		TObjectPtr<UTexture2D> MissionHover;
		TObjectPtr<UTexture2D> MissionSelected;
	};

	bool ValidateTextureSize(
		UTexture2D* Texture,
		const float ExpectedWidth,
		const float ExpectedHeight,
		const TCHAR* ObjectPath,
		FString& OutError)
	{
		if (!Texture)
		{
			return false;
		}

		if (!FMath::IsNearlyEqual(static_cast<float>(Texture->GetSizeX()), ExpectedWidth)
			|| !FMath::IsNearlyEqual(static_cast<float>(Texture->GetSizeY()), ExpectedHeight))
		{
			OutError = FString::Printf(
				TEXT("QuestJournal texture has an unexpected size: %s (expected: %.0f x %.0f, actual: %d x %d)"),
				ObjectPath,
				ExpectedWidth,
				ExpectedHeight,
				Texture->GetSizeX(),
				Texture->GetSizeY());
			return false;
		}

		return true;
	}

	UTexture2D* LoadRequiredTexture(const TCHAR* ObjectPath, FString& OutError)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(
				TEXT("Required QuestJournal texture is missing: %s"),
				ObjectPath);
		}
		return Texture;
	}

	bool LoadRequiredTextures(FQuestJournalTextures& OutTextures, FString& OutError)
	{
		OutTextures.Menu = LoadRequiredTexture(MenuTexturePath, OutError);
		if (!OutTextures.Menu
			|| !ValidateTextureSize(
				OutTextures.Menu,
				ReferenceWidth,
				ReferenceHeight,
				MenuTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.Panel = LoadRequiredTexture(PanelTexturePath, OutError);
		if (!OutTextures.Panel
			|| !ValidateTextureSize(
				OutTextures.Panel,
				PanelWidth,
				PanelHeight,
				PanelTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.Sidebar = LoadRequiredTexture(SidebarTexturePath, OutError);
		if (!OutTextures.Sidebar
			|| !ValidateTextureSize(
				OutTextures.Sidebar,
				SidebarWidth,
				SidebarHeight,
				SidebarTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.SidebarSub = LoadRequiredTexture(SidebarSubTexturePath, OutError);
		if (!OutTextures.SidebarSub
			|| !ValidateTextureSize(
				OutTextures.SidebarSub,
				SidebarSubWidth,
				SidebarSubHeight,
				SidebarSubTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.MissionNormal = LoadRequiredTexture(MissionNormalTexturePath, OutError);
		if (!OutTextures.MissionNormal
			|| !ValidateTextureSize(
				OutTextures.MissionNormal,
				MissionNormalWidth,
				MissionNormalHeight,
				MissionNormalTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.MissionHover = LoadRequiredTexture(MissionHoverTexturePath, OutError);
		if (!OutTextures.MissionHover
			|| !ValidateTextureSize(
				OutTextures.MissionHover,
				MissionHoverWidth,
				MissionHoverHeight,
				MissionHoverTexturePath,
				OutError))
		{
			return false;
		}

		OutTextures.MissionSelected = LoadRequiredTexture(MissionSelectedTexturePath, OutError);
		return OutTextures.MissionSelected
			&& ValidateTextureSize(
				OutTextures.MissionSelected,
				MissionSelectedWidth,
				MissionSelectedHeight,
				MissionSelectedTexturePath,
				OutError);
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
			OutError = FString::Printf(
				TEXT("Could not create QuestJournal Widget Blueprint: %s"),
				*ObjectPath);
			return nullptr;
		}

		if (Blueprint->ParentClass != ParentClass)
		{
			const FString ActualParentName = Blueprint->ParentClass
				? Blueprint->ParentClass->GetPathName()
				: TEXT("None");
			OutError = FString::Printf(
				TEXT("QuestJournal Widget Blueprint has an incompatible parent class: %s (expected: %s, actual: %s)"),
				*ObjectPath,
				*ParentClass->GetPathName(),
				*ActualParentName);
			return nullptr;
		}

		return Blueprint;
	}

	UImage* MakeImage(
		UWidgetTree* WidgetTree,
		const FName Name,
		UTexture2D* Texture,
		const bool bIsVariable = false)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->bIsVariable = bIsVariable;
		Image->SetBrushFromTexture(Texture, true);
		return Image;
	}

	FSlateBrush MakeTextureBrush(UTexture2D* Texture, const FVector2D ImageSize)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.SetResourceObject(Texture);
		Brush.SetImageSize(ImageSize);
		return Brush;
	}

	UTextBlock* MakeText(
		UWidgetTree* WidgetTree,
		const FName Name,
		const int32 FontSize,
		const bool bAutoWrap)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->bIsVariable = true;
		Text->SetText(FText::GetEmpty());
		Text->SetJustification(ETextJustify::Left);
		Text->SetAutoWrapText(bAutoWrap);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.78f, 0.57f, 1.0f)));

		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		return Text;
	}

	UButton* MakeTransparentButton(UWidgetTree* WidgetTree, const FName Name)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Button->bIsVariable = true;

		FButtonStyle Style = Button->GetStyle();
		Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
		Button->SetStyle(Style);
		return Button;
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

	bool BuildQuestListRowTree(
		UWidgetBlueprint* Blueprint,
		const FQuestJournalTextures& Textures,
		FString& OutError)
	{
		if (!Blueprint
			|| !Textures.MissionNormal
			|| !Textures.MissionHover
			|| !Textures.MissionSelected)
		{
			OutError = TEXT("Quest list row build received an invalid Blueprint or texture set.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestListRow"));
		Root->SetWidthOverride(RowWidth);
		Root->SetHeightOverride(RowHeight);
		WidgetTree->RootWidget = Root;

		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_QuestListRow"));
		Root->SetContent(Canvas);

		const FVector2D NormalSize(
			MissionNormalWidth * RowScale,
			MissionNormalHeight * RowScale);
		const FVector2D HoverSize(
			MissionHoverWidth * RowScale,
			MissionHoverHeight * RowScale);
		const FVector2D SelectedSize(RowWidth, RowHeight);
		const FVector2D NormalPosition(
			(RowWidth - NormalSize.X) * 0.5f,
			(RowHeight - NormalSize.Y) * 0.5f);
		const FVector2D HoverPosition(
			(RowWidth - HoverSize.X) * 0.5f,
			(RowHeight - HoverSize.Y) * 0.5f);

		UImage* NormalBackground = MakeImage(
			WidgetTree,
			TEXT("Image_NormalBackground"),
			Textures.MissionNormal,
			true);
		AddToCanvas(Canvas, NormalBackground, NormalPosition, NormalSize, 0);

		UImage* HoverBackground = MakeImage(
			WidgetTree,
			TEXT("Image_HoverBackground"),
			Textures.MissionHover,
			true);
		HoverBackground->SetVisibility(ESlateVisibility::Collapsed);
		AddToCanvas(Canvas, HoverBackground, HoverPosition, HoverSize, 1);

		UImage* SelectedBackground = MakeImage(
			WidgetTree,
			TEXT("Image_SelectedBackground"),
			Textures.MissionSelected,
			true);
		SelectedBackground->SetVisibility(ESlateVisibility::Collapsed);
		AddToCanvas(Canvas, SelectedBackground, FVector2D::ZeroVector, SelectedSize, 2);

		AddToCanvas(
			Canvas,
			MakeTransparentButton(WidgetTree, TEXT("Button_SelectQuest")),
			FVector2D::ZeroVector,
			FVector2D(RowWidth, RowHeight),
			3);

		const FVector2D ContentPosition(
			NormalPosition.X + MissionNormalHeight * RowScale,
			NormalPosition.Y);
		const FVector2D ContentSize(
			(MissionNormalWidth - 2.0f * MissionNormalHeight) * RowScale,
			NormalSize.Y);

		UCanvasPanel* TextContent = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_QuestTextContent"));
		TextContent->bIsVariable = true;
		TextContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		AddToCanvas(Canvas, TextContent, ContentPosition, ContentSize, 4);

		UVerticalBox* TextBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("VerticalBox_QuestText"));
		AddToCanvas(
			TextContent,
			TextBox,
			FVector2D::ZeroVector,
			ContentSize,
			0);
		TextBox->AddChildToVerticalBox(MakeText(
			WidgetTree,
			TEXT("Text_QuestTitle"),
			24,
			false));
		TextBox->AddChildToVerticalBox(MakeText(
			WidgetTree,
			TEXT("Text_QuestDescription"),
			18,
			true));
		return true;
	}

	bool BuildQuestJournalTree(
		UWidgetBlueprint* Blueprint,
		const FQuestJournalTextures& Textures,
		UClass* TrackerWidgetClass,
		FString& OutError)
	{
		if (!Blueprint
			|| !Textures.Menu
			|| !Textures.Panel
			|| !Textures.Sidebar
			|| !Textures.SidebarSub
			|| !TrackerWidgetClass)
		{
			OutError = TEXT("QuestJournal build received an invalid Blueprint, texture set, or Tracker class.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* DisplayRoot = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestJournalDisplay"));
		DisplayRoot->SetWidthOverride(ReferenceWidth);
		DisplayRoot->SetHeightOverride(ReferenceHeight);
		WidgetTree->RootWidget = DisplayRoot;

		UScaleBox* DisplayScaleBox = WidgetTree->ConstructWidget<UScaleBox>(
			UScaleBox::StaticClass(),
			TEXT("ScaleBox_QuestJournalDisplay"));
		DisplayScaleBox->SetStretch(EStretch::ScaleToFit);
		DisplayScaleBox->SetStretchDirection(EStretchDirection::Both);
		DisplayRoot->SetContent(DisplayScaleBox);

		USizeBox* MasterRoot = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_QuestJournalMaster"));
		MasterRoot->SetWidthOverride(ReferenceWidth);
		MasterRoot->SetHeightOverride(ReferenceHeight);
		DisplayScaleBox->AddChild(MasterRoot);

		UCanvasPanel* MasterCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_QuestJournalMaster"));
		MasterRoot->SetContent(MasterCanvas);

		AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_MenuBackground"), Textures.Menu),
			FVector2D::ZeroVector,
			FVector2D(ReferenceWidth, ReferenceHeight),
			0);
		AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_LeftPanel"), Textures.Panel),
			LeftPanelPosition,
			FVector2D(PanelWidth, PanelHeight),
			1);

		UScrollBox* QuestListScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(),
			TEXT("ScrollBox_QuestList"));
		QuestListScroll->bIsVariable = true;
		QuestListScroll->SetScrollBarVisibility(ESlateVisibility::Visible);
		QuestListScroll->SetAlwaysShowScrollbar(true);
		QuestListScroll->SetAlwaysShowScrollbarTrack(true);
		QuestListScroll->SetScrollbarPadding(FMargin(0.0f));
		QuestListScroll->SetClipping(EWidgetClipping::ClipToBounds);

		const FVector2D TrackImageSize(
			Textures.Sidebar->GetSizeX(),
			Textures.Sidebar->GetSizeY());
		const FVector2D ThumbImageSize(
			Textures.SidebarSub->GetSizeX(),
			Textures.SidebarSub->GetSizeY());
		const FSlateBrush TrackBrush = MakeTextureBrush(Textures.Sidebar, TrackImageSize);
		const FSlateBrush ThumbBrush = MakeTextureBrush(Textures.SidebarSub, ThumbImageSize);
		FSlateBrush NoDrawBrush;
		NoDrawBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		FScrollBarStyle ScrollBarStyle = FScrollBarStyle::GetDefault();
		ScrollBarStyle
			.SetVerticalBackgroundImage(TrackBrush)
			.SetVerticalTopSlotImage(NoDrawBrush)
			.SetVerticalBottomSlotImage(NoDrawBrush)
			.SetNormalThumbImage(ThumbBrush)
			.SetHoveredThumbImage(ThumbBrush)
			.SetDraggedThumbImage(ThumbBrush)
			.SetThickness(ThumbImageSize.X);
		QuestListScroll->SetWidgetBarStyle(ScrollBarStyle);
		QuestListScroll->SetScrollbarThickness(ThumbImageSize);

		AddToCanvas(
			MasterCanvas,
			QuestListScroll,
			LeftPanelPosition,
			FVector2D(PanelWidth + ThumbImageSize.X, PanelHeight),
			2);

		UVerticalBox* QuestList = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("VerticalBox_QuestList"));
		QuestList->bIsVariable = true;
		QuestListScroll->AddChild(QuestList);

		const TSubclassOf<UUserWidget> TrackerClass(TrackerWidgetClass);
		UUserWidget* Tracker = WidgetTree->ConstructWidget<UUserWidget>(
			TrackerClass,
			TEXT("QuestTracker"));
		if (!Tracker)
		{
			OutError = TEXT("Could not construct the existing WBP_QuestTracker widget.");
			return false;
		}
		Tracker->bIsVariable = true;
		AddToCanvas(
			MasterCanvas,
			Tracker,
			TrackerPosition,
			FVector2D(TrackerWidth, TrackerHeight),
			2);
		return true;
	}
}

bool UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidget()
{
	FString Error;
	const bool bSucceeded = BuildQuestJournalWidgetAtPath(
		TEXT("/Game/UI/Quest/QuestJournal"),
		Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("QuestJournal widget build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidgetAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!FPackageName::IsValidLongPackageName(AssetDirectory)
		|| !AssetDirectory.StartsWith(TEXT("/Game/")))
	{
		OutError = FString::Printf(
			TEXT("Invalid QuestJournal asset directory: %s"),
			*AssetDirectory);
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
	if (!TrackerBlueprint)
	{
		OutError = FString::Printf(
			TEXT("Required existing QuestTracker Widget Blueprint is missing: %s"),
			QuestJournalWidgetBuilder::TrackerWidgetPath);
		return false;
	}

	if (!TrackerBlueprint->GeneratedClass
		|| !TrackerBlueprint->GeneratedClass->IsChildOf(UQuestTrackerWidget::StaticClass()))
	{
		OutError = FString::Printf(
			TEXT("QuestTracker Widget Blueprint has no valid generated UQuestTrackerWidget class: %s"),
			QuestJournalWidgetBuilder::TrackerWidgetPath);
		return false;
	}

	UWidgetBlueprint* RowBlueprint = QuestJournalWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestListRow"),
		UUserWidget::StaticClass(),
		OutError);
	if (!RowBlueprint
		|| !QuestJournalWidgetBuilder::BuildQuestListRowTree(
			RowBlueprint,
			Textures,
			OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(RowBlueprint);
	if (!RowBlueprint->GeneratedClass || RowBlueprint->Status == BS_Error)
	{
		OutError = TEXT("WBP_QuestListRow failed to compile.");
		return false;
	}

	UWidgetBlueprint* JournalBlueprint = QuestJournalWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestJournal"),
		UUserWidget::StaticClass(),
		OutError);
	if (!JournalBlueprint
		|| !QuestJournalWidgetBuilder::BuildQuestJournalTree(
			JournalBlueprint,
			Textures,
			TrackerBlueprint->GeneratedClass,
			OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(JournalBlueprint);
	if (!JournalBlueprint->GeneratedClass || JournalBlueprint->Status == BS_Error)
	{
		OutError = TEXT("WBP_QuestJournal failed to compile.");
		return false;
	}

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(RowBlueprint->GetOutermost());
	PackagesToSave.Add(JournalBlueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(
			TEXT("Could not save QuestJournal Widget Blueprints under: %s"),
			*AssetDirectory);
		return false;
	}

	return true;
}
