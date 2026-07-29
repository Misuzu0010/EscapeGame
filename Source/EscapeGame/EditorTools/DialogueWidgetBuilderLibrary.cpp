#include "EditorTools/DialogueWidgetBuilderLibrary.h"

#if WITH_EDITOR

#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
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
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Styling/SlateBrush.h"
#include "UI/DialogueOptionWidget.h"
#include "UI/DialogueWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace DialogueWidgetBuilder
{
	constexpr float DesignWidth = 1920.0f;
	constexpr float DesignHeight = 1080.0f;
	constexpr float OptionViewportWidth = 695.04f;
	constexpr float OptionViewportHeight = 158.76f;
	constexpr float OptionRowHeight = OptionViewportHeight / 3.0f;

	const TCHAR* DialoguePanelTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_DialoguePanel.T_DialogueUI_DialoguePanel");
	const TCHAR* PortraitFrameTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_PortraitFrame.T_DialogueUI_PortraitFrame");
	const TCHAR* NameplateTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_Nameplate.T_DialogueUI_Nameplate");
	const TCHAR* OptionNormalTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_01.T_DialogueUI_OptionVariant_01");
	const TCHAR* OptionHoveredTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_02.T_DialogueUI_OptionVariant_02");
	const TCHAR* OptionPressedTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_03.T_DialogueUI_OptionVariant_03");
	const TCHAR* OptionDisabledTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_OptionVariant_04.T_DialogueUI_OptionVariant_04");
	const TCHAR* HistoryButtonTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_HistoryButton.T_DialogueUI_HistoryButton");
	const TCHAR* SkipButtonTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_SkipButton.T_DialogueUI_SkipButton");
	const TCHAR* ContinueIndicatorTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_ContinueIndicator.T_DialogueUI_ContinueIndicator");
	const TCHAR* DividerTexturePath =
		TEXT("/Game/UI/Dialogue/T_DialogueUI_CelestialDivider.T_DialogueUI_CelestialDivider");

	struct FDialogueTextures
	{
		TObjectPtr<UTexture2D> DialoguePanel;
		TObjectPtr<UTexture2D> PortraitFrame;
		TObjectPtr<UTexture2D> Nameplate;
		TObjectPtr<UTexture2D> OptionNormal;
		TObjectPtr<UTexture2D> OptionHovered;
		TObjectPtr<UTexture2D> OptionPressed;
		TObjectPtr<UTexture2D> OptionDisabled;
		TObjectPtr<UTexture2D> HistoryButton;
		TObjectPtr<UTexture2D> SkipButton;
		TObjectPtr<UTexture2D> ContinueIndicator;
		TObjectPtr<UTexture2D> Divider;
	};

	UTexture2D* LoadRequiredTexture(const TCHAR* ObjectPath, FString& OutError)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, ObjectPath);
		if (!Texture)
		{
			OutError = FString::Printf(TEXT("Required dialogue UI texture is missing: %s"), ObjectPath);
		}
		return Texture;
	}

	bool LoadRequiredTextures(FDialogueTextures& OutTextures, FString& OutError)
	{
		OutTextures.DialoguePanel = LoadRequiredTexture(DialoguePanelTexturePath, OutError);
		if (!OutTextures.DialoguePanel)
		{
			return false;
		}

		OutTextures.PortraitFrame = LoadRequiredTexture(PortraitFrameTexturePath, OutError);
		if (!OutTextures.PortraitFrame)
		{
			return false;
		}

		OutTextures.Nameplate = LoadRequiredTexture(NameplateTexturePath, OutError);
		if (!OutTextures.Nameplate)
		{
			return false;
		}

		OutTextures.OptionNormal = LoadRequiredTexture(OptionNormalTexturePath, OutError);
		if (!OutTextures.OptionNormal)
		{
			return false;
		}

		OutTextures.OptionHovered = LoadRequiredTexture(OptionHoveredTexturePath, OutError);
		if (!OutTextures.OptionHovered)
		{
			return false;
		}

		OutTextures.OptionPressed = LoadRequiredTexture(OptionPressedTexturePath, OutError);
		if (!OutTextures.OptionPressed)
		{
			return false;
		}

		OutTextures.OptionDisabled = LoadRequiredTexture(OptionDisabledTexturePath, OutError);
		if (!OutTextures.OptionDisabled)
		{
			return false;
		}

		OutTextures.HistoryButton = LoadRequiredTexture(HistoryButtonTexturePath, OutError);
		if (!OutTextures.HistoryButton)
		{
			return false;
		}

		OutTextures.SkipButton = LoadRequiredTexture(SkipButtonTexturePath, OutError);
		if (!OutTextures.SkipButton)
		{
			return false;
		}

		OutTextures.ContinueIndicator = LoadRequiredTexture(ContinueIndicatorTexturePath, OutError);
		if (!OutTextures.ContinueIndicator)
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

	FSlateBrush MakeTextureBrush(
		UTexture2D* Texture,
		const ESlateBrushDrawType::Type DrawAs = ESlateBrushDrawType::Image,
		const FMargin& Margin = FMargin(0.0f))
	{
		FSlateBrush Brush;
		Brush.DrawAs = DrawAs;
		Brush.Margin = Margin;
		Brush.SetResourceObject(Texture);
		if (Texture)
		{
			Brush.SetImageSize(FVector2D(Texture->GetSizeX(), Texture->GetSizeY()));
		}
		return Brush;
	}

	UImage* MakeImage(
		UWidgetTree* WidgetTree,
		const FName Name,
		UTexture2D* Texture,
		const ESlateBrushDrawType::Type DrawAs = ESlateBrushDrawType::Image,
		const FMargin& Margin = FMargin(0.0f))
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->SetBrush(MakeTextureBrush(Texture, DrawAs, Margin));
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UTextBlock* MakeText(
		UWidgetTree* WidgetTree,
		const FName Name,
		const FString& PreviewText,
		const int32 FontSize,
		const ETextJustify::Type Justification,
		const FLinearColor& Color,
		const bool bAutoWrap,
		const bool bIsVariable)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->bIsVariable = bIsVariable;
		Text->SetText(FText::FromString(PreviewText));
		Text->SetJustification(Justification);
		Text->SetAutoWrapText(bAutoWrap);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetClipping(EWidgetClipping::ClipToBounds);

		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		return Text;
	}

	void FillOverlaySlot(UOverlaySlot* Slot, const FMargin& Padding = FMargin(0.0f))
	{
		if (!Slot)
		{
			return;
		}

		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
		Slot->SetPadding(Padding);
	}

	UCanvasPanelSlot* AddToCanvas(
		UCanvasPanel* Canvas,
		UWidget* Widget,
		const FVector2D& Position,
		const FVector2D& Size,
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

	UButton* MakeTextureContentButton(
		UWidgetTree* WidgetTree,
		const FName ButtonName,
		const FName ImageName,
		UTexture2D* Texture)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
		Button->bIsVariable = true;

		FButtonStyle Style = Button->GetStyle();
		Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormalPadding(FMargin(0.0f));
		Style.SetPressedPadding(FMargin(0.0f));
		Button->SetStyle(Style);

		UImage* Image = MakeImage(WidgetTree, ImageName, Texture);
		Button->SetContent(Image);
		if (UButtonSlot* ImageSlot = Cast<UButtonSlot>(Image->Slot))
		{
			ImageSlot->SetHorizontalAlignment(HAlign_Fill);
			ImageSlot->SetVerticalAlignment(VAlign_Fill);
			ImageSlot->SetPadding(FMargin(0.0f));
		}
		return Button;
	}

	bool BuildOptionTree(
		UWidgetBlueprint* Blueprint,
		const FDialogueTextures& Textures,
		FString& OutError)
	{
		if (!Blueprint
			|| !Textures.OptionNormal
			|| !Textures.OptionHovered
			|| !Textures.OptionPressed
			|| !Textures.OptionDisabled)
		{
			OutError = TEXT("Dialogue option build received an invalid Blueprint or texture set.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USizeBox* Root = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_OptionRow"));
		Root->SetWidthOverride(OptionViewportWidth);
		Root->SetHeightOverride(OptionRowHeight);
		WidgetTree->RootWidget = Root;

		UButton* OptionButton = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			TEXT("OptionButton"));
		OptionButton->bIsVariable = true;
		FButtonStyle OptionStyle = OptionButton->GetStyle();
		const FMargin OptionBrushMargin(0.17f, 0.24f, 0.09f, 0.24f);
		OptionStyle.SetNormal(MakeTextureBrush(
			Textures.OptionNormal,
			ESlateBrushDrawType::Box,
			OptionBrushMargin));
		OptionStyle.SetHovered(MakeTextureBrush(
			Textures.OptionHovered,
			ESlateBrushDrawType::Box,
			OptionBrushMargin));
		OptionStyle.SetPressed(MakeTextureBrush(
			Textures.OptionPressed,
			ESlateBrushDrawType::Box,
			OptionBrushMargin));
		OptionStyle.SetDisabled(MakeTextureBrush(
			Textures.OptionDisabled,
			ESlateBrushDrawType::Box,
			OptionBrushMargin));
		OptionStyle.SetNormalPadding(FMargin(0.0f));
		OptionStyle.SetPressedPadding(FMargin(0.0f));
		OptionButton->SetStyle(OptionStyle);
		Root->SetContent(OptionButton);

		UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_OptionContent"));
		OptionButton->SetContent(Content);

		UTextBlock* OptionText = MakeText(
			WidgetTree,
			TEXT("OptionTextBlock"),
			TEXT("Dialogue option"),
			19,
			ETextJustify::Center,
			FLinearColor(0.92f, 0.84f, 0.65f, 1.0f),
			true,
			true);
		FillOverlaySlot(Content->AddChildToOverlay(OptionText), FMargin(92.0f, 8.0f, 48.0f, 8.0f));
		return true;
	}

	bool BuildDialogueTree(
		UWidgetBlueprint* Blueprint,
		const FDialogueTextures& Textures,
		FString& OutError)
	{
		if (!Blueprint
			|| !Textures.DialoguePanel
			|| !Textures.PortraitFrame
			|| !Textures.Nameplate
			|| !Textures.HistoryButton
			|| !Textures.SkipButton
			|| !Textures.ContinueIndicator
			|| !Textures.Divider)
		{
			OutError = TEXT("Dialogue widget build received an invalid Blueprint or texture set.");
			return false;
		}

		Blueprint->Modify();
		UWidgetTree* WidgetTree = NewObject<UWidgetTree>(Blueprint, NAME_None, RF_Transactional);
		Blueprint->WidgetTree = WidgetTree;

		USafeZone* Root = WidgetTree->ConstructWidget<USafeZone>(
			USafeZone::StaticClass(),
			TEXT("SafeZone_Dialogue"));
		WidgetTree->RootWidget = Root;

		UScaleBox* ReferenceScale = WidgetTree->ConstructWidget<UScaleBox>(
			UScaleBox::StaticClass(),
			TEXT("ScaleBox_ReferenceCanvas"));
		ReferenceScale->SetStretch(EStretch::ScaleToFit);
		ReferenceScale->SetStretchDirection(EStretchDirection::Both);
		Root->SetContent(ReferenceScale);

		USizeBox* ReferenceCanvas = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_ReferenceCanvas"));
		ReferenceCanvas->SetWidthOverride(DesignWidth);
		ReferenceCanvas->SetHeightOverride(DesignHeight);
		ReferenceScale->SetContent(ReferenceCanvas);

		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(),
			TEXT("CanvasPanel_Root"));
		ReferenceCanvas->SetContent(Canvas);

		AddToCanvas(
			Canvas,
			MakeImage(
				WidgetTree,
				TEXT("Image_DialoguePanelBase"),
				Textures.DialoguePanel,
				ESlateBrushDrawType::Box,
				FMargin(0.07f, 0.13f)),
			FVector2D(46.08f, 730.08f),
			FVector2D(1824.0f, 294.84f),
			0);

		UOverlay* Portrait = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_Portrait"));
		AddToCanvas(
			Canvas,
			Portrait,
			FVector2D(69.12f, 609.12f),
			FVector2D(391.68f, 154.98f),
			4);
		FillOverlaySlot(Portrait->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_PortraitFrame"),
			Textures.PortraitFrame,
			ESlateBrushDrawType::Box,
			FMargin(0.1f))));
		UImage* SpeakerPortrait = WidgetTree->ConstructWidget<UImage>(
			UImage::StaticClass(),
			TEXT("Image_SpeakerPortrait"));
		SpeakerPortrait->bIsVariable = true;
		SpeakerPortrait->SetVisibility(ESlateVisibility::HitTestInvisible);
		FillOverlaySlot(
			Portrait->AddChildToOverlay(SpeakerPortrait),
			FMargin(24.0f, 15.0f, 24.0f, 21.0f));

		UOverlay* Nameplate = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			TEXT("Overlay_Nameplate"));
		AddToCanvas(
			Canvas,
			Nameplate,
			FVector2D(510.72f, 684.72f),
			FVector2D(387.84f, 37.8f),
			4);
		FillOverlaySlot(Nameplate->AddChildToOverlay(MakeImage(
			WidgetTree,
			TEXT("Image_Nameplate"),
			Textures.Nameplate,
			ESlateBrushDrawType::Box,
			FMargin(0.18f, 0.25f, 0.18f, 0.25f))));
		UTextBlock* SpeakerName = MakeText(
			WidgetTree,
			TEXT("SpeakerNameTextBlock"),
			TEXT("Speaker"),
			18,
			ETextJustify::Center,
			FLinearColor(0.93f, 0.84f, 0.65f, 1.0f),
			false,
			true);
		FillOverlaySlot(Nameplate->AddChildToOverlay(SpeakerName), FMargin(36.0f, 6.0f, 36.0f, 6.0f));

		USizeBox* OptionsViewport = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			TEXT("SizeBox_OptionsViewport"));
		OptionsViewport->SetWidthOverride(OptionViewportWidth);
		OptionsViewport->SetHeightOverride(OptionViewportHeight);
		AddToCanvas(
			Canvas,
			OptionsViewport,
			FVector2D(1092.48f, 532.44f),
			FVector2D(OptionViewportWidth, OptionViewportHeight),
			5);

		UScrollBox* OptionsScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(),
			TEXT("ScrollBox_Options"));
		OptionsScroll->bIsVariable = true;
		OptionsScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		OptionsViewport->SetContent(OptionsScroll);

		UVerticalBox* OptionsBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(),
			TEXT("OptionsBox"));
		OptionsBox->bIsVariable = true;
		OptionsScroll->AddChild(OptionsBox);

		UTextBlock* DialogueText = MakeText(
			WidgetTree,
			TEXT("SpeakerContextTextBlock"),
			TEXT("Dialogue text appears here."),
			27,
			ETextJustify::Left,
			FLinearColor(0.045f, 0.065f, 0.09f, 1.0f),
			true,
			true);
		DialogueText->SetWrapTextAt(1260.0f);
		DialogueText->SetLineHeightPercentage(1.15f);
		AddToCanvas(
			Canvas,
			DialogueText,
			FVector2D(480.0f, 768.0f),
			FVector2D(1260.0f, 182.0f),
			2);

		UHorizontalBox* DialogueTools = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			TEXT("HorizontalBox_DialogueTools"));
		AddToCanvas(
			Canvas,
			DialogueTools,
			FVector2D(1532.16f, 710.64f),
			FVector2D(243.84f, 47.52f),
			6);

		UButton* HistoryButton = MakeTextureContentButton(
			WidgetTree,
			TEXT("Button_History"),
			TEXT("Image_HistoryButton"),
			Textures.HistoryButton);
		UHorizontalBoxSlot* HistorySlot = DialogueTools->AddChildToHorizontalBox(HistoryButton);
		HistorySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		HistorySlot->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));

		UButton* SkipButton = MakeTextureContentButton(
			WidgetTree,
			TEXT("Button_Skip"),
			TEXT("Image_SkipButton"),
			Textures.SkipButton);
		UHorizontalBoxSlot* SkipSlot = DialogueTools->AddChildToHorizontalBox(SkipButton);
		SkipSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SkipSlot->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 0.0f));

		AddToCanvas(
			Canvas,
			MakeImage(
				WidgetTree,
				TEXT("Image_Divider"),
				Textures.Divider),
			FVector2D(560.0f, 974.0f),
			FVector2D(920.0f, 46.0f),
			3);
		UImage* ContinueIndicator = MakeImage(
			WidgetTree,
			TEXT("Image_ContinueIndicator"),
			Textures.ContinueIndicator);
		ContinueIndicator->bIsVariable = true;
		AddToCanvas(
			Canvas,
			ContinueIndicator,
			FVector2D(1554.0f, 971.0f),
			FVector2D(133.0f, 54.0f),
			4);
		return true;
	}
}

#endif

bool UDialogueWidgetBuilderLibrary::BuildDialogueWidgets()
{
	FString Error;
	const bool bSucceeded = BuildDialogueWidgetsAtPath(TEXT("/Game/UI/Dialogue"), Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue widget build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UDialogueWidgetBuilderLibrary::BuildDialogueWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
#if WITH_EDITOR
	OutError.Reset();
	if (!FPackageName::IsValidLongPackageName(AssetDirectory)
		|| !AssetDirectory.StartsWith(TEXT("/Game/")))
	{
		OutError = FString::Printf(TEXT("Invalid dialogue UI asset directory: %s"), *AssetDirectory);
		return false;
	}

	DialogueWidgetBuilder::FDialogueTextures Textures;
	if (!DialogueWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* OptionBlueprint = DialogueWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_DialogueOption"),
		UDialogueOptionWidget::StaticClass(),
		OutError);
	if (!OptionBlueprint
		|| !DialogueWidgetBuilder::BuildOptionTree(OptionBlueprint, Textures, OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(OptionBlueprint);
	if (!OptionBlueprint->GeneratedClass || OptionBlueprint->Status == BS_Error)
	{
		OutError = FString::Printf(
			TEXT("Widget Blueprint failed to compile: %s/%s"),
			*AssetDirectory,
			TEXT("WBP_DialogueOption"));
		return false;
	}

	UWidgetBlueprint* DialogueBlueprint = DialogueWidgetBuilder::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_Dialogue"),
		UDialogueWidget::StaticClass(),
		OutError);
	if (!DialogueBlueprint
		|| !DialogueWidgetBuilder::BuildDialogueTree(DialogueBlueprint, Textures, OutError))
	{
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(DialogueBlueprint);
	if (!DialogueBlueprint->GeneratedClass || DialogueBlueprint->Status == BS_Error)
	{
		OutError = FString::Printf(
			TEXT("Widget Blueprint failed to compile: %s/%s"),
			*AssetDirectory,
			TEXT("WBP_Dialogue"));
		return false;
	}

	FClassProperty* OptionClassProperty = FindFProperty<FClassProperty>(
		UDialogueWidget::StaticClass(),
		TEXT("OptionWidgetClass"));
	if (!OptionClassProperty)
	{
		OutError = TEXT("UDialogueWidget.OptionWidgetClass property was not found.");
		return false;
	}

	UObject* DialogueDefaultObject = DialogueBlueprint->GeneratedClass->GetDefaultObject();
	DialogueDefaultObject->Modify();
	OptionClassProperty->SetObjectPropertyValue_InContainer(
		DialogueDefaultObject,
		OptionBlueprint->GeneratedClass);
	DialogueBlueprint->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(OptionBlueprint->GetOutermost());
	PackagesToSave.Add(DialogueBlueprint->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
	{
		OutError = FString::Printf(
			TEXT("Could not save dialogue Widget Blueprints under: %s"),
			*AssetDirectory);
		return false;
	}

	return true;
#else
	OutError = TEXT("Dialogue Widget Builder is only available in Unreal Editor builds.");
	return false;
#endif
}
