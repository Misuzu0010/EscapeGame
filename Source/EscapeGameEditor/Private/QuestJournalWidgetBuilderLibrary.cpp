#include "QuestJournalWidgetBuilderLibrary.h"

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
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Styling/SlateTypes.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

namespace QuestJournalWidgetBuilder
{
	const TCHAR* ContextLabel = TEXT("QuestJournal");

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

	bool LoadRequiredTextures(FQuestJournalTextures& OutTextures, FString& OutError)
	{
		auto LoadAndValidate = [&OutError](const TCHAR* Path, const float ExpectedW, const float ExpectedH) -> UTexture2D*
		{
			UTexture2D* Texture = EscapeWidgetBuilderUtils::LoadRequiredTexture(Path, OutError, ContextLabel);
			if (!Texture || !ValidateTextureSize(Texture, ExpectedW, ExpectedH, Path, OutError))
			{
				return nullptr;
			}
			return Texture;
		};

		OutTextures.Menu = LoadAndValidate(MenuTexturePath, ReferenceWidth, ReferenceHeight);
		if (!OutTextures.Menu) return false;
		OutTextures.Panel = LoadAndValidate(PanelTexturePath, PanelWidth, PanelHeight);
		if (!OutTextures.Panel) return false;
		OutTextures.Sidebar = LoadAndValidate(SidebarTexturePath, SidebarWidth, SidebarHeight);
		if (!OutTextures.Sidebar) return false;
		OutTextures.SidebarSub = LoadAndValidate(SidebarSubTexturePath, SidebarSubWidth, SidebarSubHeight);
		if (!OutTextures.SidebarSub) return false;
		OutTextures.MissionNormal = LoadAndValidate(MissionNormalTexturePath, MissionNormalWidth, MissionNormalHeight);
		if (!OutTextures.MissionNormal) return false;
		OutTextures.MissionHover = LoadAndValidate(MissionHoverTexturePath, MissionHoverWidth, MissionHoverHeight);
		if (!OutTextures.MissionHover) return false;
		OutTextures.MissionSelected = LoadAndValidate(MissionSelectedTexturePath, MissionSelectedWidth, MissionSelectedHeight);
		return OutTextures.MissionSelected != nullptr;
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
		Button->SetStyle(EscapeWidgetBuilderUtils::MakeTransparentButtonStyle(false));
		return Button;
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

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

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
		EscapeWidgetBuilderUtils::AddToCanvas(Canvas, NormalBackground, NormalPosition, NormalSize, 0);

		UImage* HoverBackground = MakeImage(
			WidgetTree,
			TEXT("Image_HoverBackground"),
			Textures.MissionHover,
			true);
		HoverBackground->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(Canvas, HoverBackground, HoverPosition, HoverSize, 1);

		UImage* SelectedBackground = MakeImage(
			WidgetTree,
			TEXT("Image_SelectedBackground"),
			Textures.MissionSelected,
			true);
		SelectedBackground->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(Canvas, SelectedBackground, FVector2D::ZeroVector, SelectedSize, 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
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
		EscapeWidgetBuilderUtils::AddToCanvas(Canvas, TextContent, ContentPosition, ContentSize, 4);

		UVerticalBox* TextBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("VerticalBox_QuestText"));
		EscapeWidgetBuilderUtils::AddToCanvas(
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

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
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

		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);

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

		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			MakeImage(WidgetTree, TEXT("Image_MenuBackground"), Textures.Menu),
			FVector2D::ZeroVector,
			FVector2D(ReferenceWidth, ReferenceHeight),
			0);
		EscapeWidgetBuilderUtils::AddToCanvas(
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
		const FSlateBrush TrackBrush = EscapeWidgetBuilderUtils::MakeTextureBrushWithSize(Textures.Sidebar, TrackImageSize);
		const FSlateBrush ThumbBrush = EscapeWidgetBuilderUtils::MakeTextureBrushWithSize(Textures.SidebarSub, ThumbImageSize);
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

		EscapeWidgetBuilderUtils::AddToCanvas(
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
		EscapeWidgetBuilderUtils::AddToCanvas(
			MasterCanvas,
			Tracker,
			TrackerPosition,
			FVector2D(TrackerWidth, TrackerHeight),
			2);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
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

	UWidgetBlueprint* RowBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestListRow"),
		UUserWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Reject,
		TEXT("QuestJournal Widget Blueprint"));
	if (!RowBlueprint
		|| !QuestJournalWidgetBuilder::BuildQuestListRowTree(
			RowBlueprint,
			Textures,
			OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			RowBlueprint,
			TEXT("WBP_QuestListRow"),
			OutError))
	{
		return false;
	}

	UWidgetBlueprint* JournalBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_QuestJournal"),
		UUserWidget::StaticClass(),
		OutError,
		EscapeWidgetBuilderUtils::EParentMismatchPolicy::Reject,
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
