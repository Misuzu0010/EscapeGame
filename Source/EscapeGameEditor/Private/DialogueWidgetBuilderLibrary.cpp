#include "DialogueWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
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
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UI/DialogueOptionWidget.h"
#include "UI/DialogueWidget.h"
#include "UI/EscapeUIStyleTokens.h"
#include "WidgetBlueprint.h"

namespace DialogueWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Dialogue");
	const TCHAR* ContextLabel = TEXT("dialogue");

	constexpr float ReferenceWidth = 1920.0f;
	constexpr float ReferenceHeight = 1080.0f;

	struct FDialogueTextures
	{
		UTexture2D* PanelMain = nullptr;
		UTexture2D* TopStarClasp = nullptr;
		UTexture2D* Nameplate = nullptr;
		UTexture2D* PortraitFrame = nullptr;
		UTexture2D* OptionNormal = nullptr;
		UTexture2D* OptionHover = nullptr;
		UTexture2D* OptionDisabled = nullptr;
		UTexture2D* ContinueIndicator = nullptr;
		UTexture2D* IconHistory = nullptr;
		UTexture2D* IconSkip = nullptr;
	};

	bool LoadRequiredTextures(FDialogueTextures& OutTextures, FString& OutError)
	{
		OutTextures.PanelMain = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Panel_Main_9Slice.T_Dlg_Panel_Main_9Slice"), OutError, ContextLabel);
		OutTextures.TopStarClasp = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			EscapeUIv2::Textures::StarClasp, OutError, ContextLabel);
		OutTextures.Nameplate = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Speaker_Nameplate.T_Dlg_Speaker_Nameplate"), OutError, ContextLabel);
		OutTextures.PortraitFrame = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Portrait_Frame.T_Dlg_Portrait_Frame"), OutError, ContextLabel);
		OutTextures.OptionNormal = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Normal.T_Dlg_Option_Normal"), OutError, ContextLabel);
		OutTextures.OptionHover = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Hover.T_Dlg_Option_Hover"), OutError, ContextLabel);
		OutTextures.OptionDisabled = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Option_Disabled.T_Dlg_Option_Disabled"), OutError, ContextLabel);
		OutTextures.ContinueIndicator = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Continue_Indicator.T_Dlg_Continue_Indicator"), OutError, ContextLabel);
		OutTextures.IconHistory = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Icon_History.T_Dlg_Icon_History"), OutError, ContextLabel);
		OutTextures.IconSkip = EscapeWidgetBuilderUtils::LoadRequiredTexture(
			TEXT("/Game/UI/UI_v2/Menus/Dialogue/T_Dlg_Icon_Skip.T_Dlg_Icon_Skip"), OutError, ContextLabel);

		return OutTextures.PanelMain
			&& OutTextures.TopStarClasp
			&& OutTextures.Nameplate
			&& OutTextures.PortraitFrame
			&& OutTextures.OptionNormal
			&& OutTextures.OptionHover
			&& OutTextures.OptionDisabled
			&& OutTextures.ContinueIndicator
			&& OutTextures.IconHistory
			&& OutTextures.IconSkip;
	}

	UButton* MakeToolButton(
		UWidgetTree* WidgetTree,
		FName ButtonName,
		FName IconName,
		FName TextName,
		UTexture2D* IconTex,
		const FString& Label)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
		Button->bIsVariable = true;
		Button->SetStyle(EscapeUIv2::MakePrimaryButtonStyle());

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(),
			*FString::Printf(TEXT("HBox_%s"), *ButtonName.ToString()));
		Row->SetVisibility(ESlateVisibility::HitTestInvisible);

		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			*FString::Printf(TEXT("SizeBox_%s"), *IconName.ToString()));
		IconBox->SetWidthOverride(18.0f);
		IconBox->SetHeightOverride(18.0f);
		UImage* IconImg = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			IconName,
			EscapeWidgetBuilderUtils::MakeImageBrush2x(IconTex, EscapeUIv2::TitleGold()));
		IconBox->SetContent(IconImg);
		if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconBox))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}

		UTextBlock* TextBlock = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TextName,
			FText::FromString(Label),
			14,
			EscapeUIv2::TitleGold(),
			ETextJustify::Center);
		if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(TextBlock))
		{
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		Button->SetContent(Row);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(Row->Slot))
		{
			BtnSlot->SetHorizontalAlignment(HAlign_Center);
			BtnSlot->SetVerticalAlignment(VAlign_Center);
			BtnSlot->SetPadding(FMargin(10.0f, 4.0f));
		}
		return Button;
	}

	bool BuildOptionTree(
		UWidgetBlueprint* Blueprint,
		const FDialogueTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_DialogueOption.");
			return false;
		}

		USizeBox* OptionRow = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_OptionRow"));
		OptionRow->SetWidthOverride(504.0f);
		OptionRow->SetHeightOverride(58.0f);
		WidgetTree->RootWidget = OptionRow;

		UOverlay* OptionPaddingHost = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_OptionRowPad"));
		OptionRow->SetContent(OptionPaddingHost);

		UButton* OptionButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("OptionButton"));
		OptionButton->bIsVariable = true;

		FButtonStyle OptionStyle;
		OptionStyle.Normal = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.OptionNormal, 86.f, 0.f, 120.f, 0.f);
		OptionStyle.Hovered = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.OptionHover, 86.f, 0.f, 120.f, 0.f);
		OptionStyle.Pressed = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.OptionHover, 86.f, 0.f, 120.f, 0.f, FLinearColor(0.85f, 0.85f, 0.85f, 1.0f));
		OptionStyle.Disabled = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.OptionDisabled, 86.f, 0.f, 120.f, 0.f);
		OptionStyle.NormalPadding = FMargin(0.0f);
		OptionStyle.PressedPadding = FMargin(0.0f, 1.0f, 0.0f, 0.0f);
		OptionButton->SetStyle(OptionStyle);
		EscapeWidgetBuilderUtils::FillOverlaySlot(OptionPaddingHost->AddChildToOverlay(OptionButton), FMargin(0.0f, 0.0f, 0.0f, 8.0f));

		UTextBlock* OptionText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("OptionTextBlock"),
			FText::FromString(TEXT("对话选项")),
			17,
			EscapeUIv2::LuminousIvory(),
			ETextJustify::Left,
			false,
			true);
		OptionButton->SetContent(OptionText);
		if (UButtonSlot* TextSlot = Cast<UButtonSlot>(OptionText->Slot))
		{
			TextSlot->SetHorizontalAlignment(HAlign_Fill);
			TextSlot->SetVerticalAlignment(VAlign_Center);
			TextSlot->SetPadding(FMargin(58.0f, 4.0f, 28.0f, 4.0f));
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}

	bool BuildDialogueTree(
		UWidgetBlueprint* Blueprint,
		const FDialogueTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_Dialogue.");
			return false;
		}

		USafeZone* SafeZone = WidgetTree->ConstructWidget<USafeZone>(USafeZone::StaticClass(), TEXT("SafeZone_Root"));
		WidgetTree->RootWidget = SafeZone;

		UScaleBox* ReferenceScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_ReferenceCanvas"));
		ReferenceScale->SetStretch(EStretch::ScaleToFit);
		ReferenceScale->SetStretchDirection(EStretchDirection::Both);
		SafeZone->SetContent(ReferenceScale);

		USizeBox* ReferenceSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_ReferenceCanvas"));
		ReferenceSize->SetWidthOverride(ReferenceWidth);
		ReferenceSize->SetHeightOverride(ReferenceHeight);
		ReferenceScale->SetContent(ReferenceSize);

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_Root"));
		RootCanvas->bIsVariable = true;
		ReferenceSize->SetContent(RootCanvas);

		// 全屏透明左键承接层（ZOrder=0，位于选项与工具按钮之下）：左键点屏幕任意空白处即可逐句推进，并防止误触挥刀。
		UBorder* ClickSurface = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_DialogueClickSurface"));
		ClickSurface->SetBrush(FSlateColorBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f)));
		ClickSurface->SetVisibility(ESlateVisibility::Visible);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, ClickSurface, FVector2D(0.0f, 0.0f), FVector2D(ReferenceWidth, ReferenceHeight), 0);

		// 底部羽化黑烟主对白长带（1× 精致边角 1540×244，左右对称留白 190px，距底 54px）
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, RootCanvas, TEXT("Image_DialoguePanelBase"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.PanelMain, 180.f, 32.f, 180.f, 32.f),
			FVector2D(190.0f, 782.0f), FVector2D(1540.0f, 244.0f), 1);

		// 对白框顶部对称氧化古金双段细轨 + 1px 暗影衬底（在中央 X=960 为星月顶扣留出精致镶嵌口，明暗场景皆清晰锐利）
		auto AddHairlineRule = [&](const FName Name, const FVector2D Pos, const FVector2D Size, const FLinearColor& Color, const int32 Z)
		{
			UBorder* Rule = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
			Rule->SetBrush(FSlateColorBrush(Color));
			Rule->SetVisibility(ESlateVisibility::HitTestInvisible);
			EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, Rule, Pos, Size, Z);
		};
		AddHairlineRule(TEXT("Border_DialogueTopRuleShadowL"), FVector2D(260.0f, 789.5f), FVector2D(664.0f, 1.5f), EscapeUIv2::TextShadow(0.75f), 2);
		AddHairlineRule(TEXT("Border_DialogueTopRuleShadowR"), FVector2D(996.0f, 789.5f), FVector2D(664.0f, 1.5f), EscapeUIv2::TextShadow(0.75f), 2);
		AddHairlineRule(TEXT("Border_DialogueTopRuleL"), FVector2D(260.0f, 788.0f), FVector2D(664.0f, 1.5f), EscapeUIv2::BorderBrightTip(0.92f), 2);
		AddHairlineRule(TEXT("Border_DialogueTopRuleR"), FVector2D(996.0f, 788.0f), FVector2D(664.0f, 1.5f), EscapeUIv2::BorderBrightTip(0.92f), 2);
		AddHairlineRule(TEXT("Border_DialogueBottomRule"), FVector2D(260.0f, 1018.0f), FVector2D(1400.0f, 1.0f), EscapeUIv2::BorderHighlight(0.65f), 2);

		// 顶部解耦星月中央顶扣（原始 128:48 = 8:3 比例 96×36，正中跨骑顶金轨 Y=788.5 + 暗影轮廓衬底确保高亮地面清晰可见）
		UImage* TopStarClaspShadow = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_TopStarClaspShadow"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.TopStarClasp, EscapeUIv2::TextShadow(0.92f)));
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, TopStarClaspShadow, FVector2D(912.0f, 772.5f), FVector2D(96.0f, 36.0f), 3);

		UImage* TopStarClasp = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_TopStarClasp"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.TopStarClasp, FLinearColor(1.22f, 1.18f, 1.08f, 1.0f)));
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, TopStarClasp, FVector2D(912.0f, 770.5f), FVector2D(96.0f, 36.0f), 4);

		// 左侧八角菱印头像框（下沉至 74% 嵌入对白框内、26% 轻探顶边；无头像时由运行时动态收折）
		UOverlay* PortraitOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_Portrait"));
		PortraitOverlay->bIsVariable = true;
		PortraitOverlay->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, PortraitOverlay, FVector2D(224.0f, 724.0f), FVector2D(210.0f, 224.0f), 4);

		UImage* PortraitFrame = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_PortraitFrame"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.PortraitFrame));
		EscapeWidgetBuilderUtils::FillOverlaySlot(PortraitOverlay->AddChildToOverlay(PortraitFrame));

		UScaleBox* PortraitScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_SpeakerPortrait"));
		PortraitScale->SetStretch(EStretch::ScaleToFit);
		PortraitScale->SetVisibility(ESlateVisibility::HitTestInvisible);

		UImage* SpeakerPortrait = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_SpeakerPortrait"));
		SpeakerPortrait->bIsVariable = true;
		SpeakerPortrait->SetVisibility(ESlateVisibility::Collapsed);
		PortraitScale->SetContent(SpeakerPortrait);
		EscapeWidgetBuilderUtils::FillOverlaySlot(
			PortraitOverlay->AddChildToOverlay(PortraitScale),
			FMargin(34.0f, 34.0f, 34.0f, 30.0f));

		// 说话者太刀斜切铭牌（悬于顶细轨上方 8px，1× 精致斜切，与右侧工具栏共线对齐）
		UOverlay* NameplateOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_Nameplate"));
		NameplateOverlay->bIsVariable = true;
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, NameplateOverlay, FVector2D(454.0f, 730.0f), FVector2D(320.0f, 44.0f), 5);

		UScaleBox* NameplateBox = EscapeWidgetBuilderUtils::MakeNineSlice2xBox(
			WidgetTree,
			TEXT("Image_Nameplate"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.Nameplate, 64.f, 0.f, 60.f, 0.f),
			FVector2D(320.0f, 44.0f));
		EscapeWidgetBuilderUtils::FillOverlaySlot(NameplateOverlay->AddChildToOverlay(NameplateBox));

		UTextBlock* SpeakerName = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("SpeakerNameTextBlock"),
			FText::FromString(TEXT("说话者")),
			20,
			EscapeUIv2::TitleGold(),
			ETextJustify::Left,
			false,
			true,
			40);
		if (UOverlaySlot* NameSlot = NameplateOverlay->AddChildToOverlay(SpeakerName))
		{
			NameSlot->SetHorizontalAlignment(HAlign_Fill);
			NameSlot->SetVerticalAlignment(VAlign_Center);
			NameSlot->SetPadding(FMargin(44.0f, 0.0f, 28.0f, 2.0f));
		}

		// 对白正文区域（包入 ClipToBounds 的 UScrollBox，严格约束在顶轨 Y=788 与底轨 Y=1018 之间，杜绝多行文本溢出错位）
		UScrollBox* ContextScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_SpeakerContext"));
		ContextScroll->bIsVariable = true;
		ContextScroll->SetClipping(EWidgetClipping::ClipToBounds);
		ContextScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(ContextScroll);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, ContextScroll, FVector2D(468.0f, 814.0f), FVector2D(1210.0f, 184.0f), 5);

		UTextBlock* SpeakerContext = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree,
			TEXT("SpeakerContextTextBlock"),
			FText::FromString(TEXT("对白正文内容……")),
			20,
			EscapeUIv2::LuminousIvory(),
			ETextJustify::Left,
			true,
			true);
		SpeakerContext->SetLineHeightPercentage(1.5f);
		SpeakerContext->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UScrollBoxSlot* ContextSlot = Cast<UScrollBoxSlot>(ContextScroll->AddChild(SpeakerContext)))
		{
			ContextSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		// 右上角对白工具栏（移至顶细轨上方 10px，右缘 X=1694 与选项区齐平，绝不跨压顶金线）
		UHorizontalBox* ToolsRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HorizontalBox_DialogueTools"));
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, ToolsRow, FVector2D(1446.0f, 734.0f), FVector2D(248.0f, 38.0f), 6);

		UButton* HistoryBtn = MakeToolButton(
			WidgetTree, TEXT("Button_History"), TEXT("Image_HistoryButton"), TEXT("Text_HistoryButton"),
			Textures.IconHistory, TEXT("记录"));
		if (UHorizontalBoxSlot* HistSlot = ToolsRow->AddChildToHorizontalBox(HistoryBtn))
		{
			HistSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HistSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		UButton* SkipBtn = MakeToolButton(
			WidgetTree, TEXT("Button_Skip"), TEXT("Image_SkipButton"), TEXT("Text_SkipButton"),
			Textures.IconSkip, TEXT("跳过"));
		if (UHorizontalBoxSlot* SkipSlot = ToolsRow->AddChildToHorizontalBox(SkipBtn))
		{
			SkipSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		// 右下角无选项继续推进微星指示标
		UImage* ContinueImg = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree,
			TEXT("Image_ContinueIndicator"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.ContinueIndicator),
			true);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, ContinueImg, FVector2D(1668.0f, 976.0f), FVector2D(24.0f, 24.0f), 6);

		// 对白框右上方的底部贴靠动态选项区（VAlign_Bottom 使 2 条选项紧贴顶轨上方 16px，绝不悬空）
		USizeBox* OptionsViewport = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_OptionsViewport"));
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, OptionsViewport, FVector2D(1174.0f, 480.0f), FVector2D(520.0f, 238.0f), 6);

		UOverlay* OptionsAlign = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_OptionsAlign"));
		OptionsViewport->SetContent(OptionsAlign);

		UScrollBox* OptionsScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ScrollBox_Options"));
		OptionsScroll->bIsVariable = true;
		EscapeWidgetBuilderUtils::ApplyUIv2ScrollStyle(OptionsScroll);
		if (UOverlaySlot* ScrollAlignSlot = OptionsAlign->AddChildToOverlay(OptionsScroll))
		{
			ScrollAlignSlot->SetHorizontalAlignment(HAlign_Fill);
			ScrollAlignSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		UVerticalBox* OptionsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OptionsBox"));
		OptionsBox->bIsVariable = true;
		if (UScrollBoxSlot* OptSlot = Cast<UScrollBoxSlot>(OptionsScroll->AddChild(OptionsBox)))
		{
			OptSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UDialogueWidgetBuilderLibrary::BuildDialogueWidgets()
{
	FString Error;
	const bool bBuilt = BuildDialogueWidgetsAtPath(DialogueWidgetBuilder::DefaultAssetDirectory, Error);
	if (!bBuilt)
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue UI build failed: %s"), *Error);
	}
	return bBuilt;
}

bool UDialogueWidgetBuilderLibrary::BuildDialogueWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory,
		DialogueWidgetBuilder::ContextLabel,
		OutError))
	{
		return false;
	}

	DialogueWidgetBuilder::FDialogueTextures Textures;
	if (!DialogueWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* OptionBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_DialogueOption"),
		UDialogueOptionWidget::StaticClass(),
		OutError);
	if (!OptionBlueprint
		|| !DialogueWidgetBuilder::BuildOptionTree(OptionBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			OptionBlueprint,
			FString::Printf(TEXT("%s/%s"), *AssetDirectory, TEXT("WBP_DialogueOption")),
			OutError,
			UDialogueOptionWidget::StaticClass()))
	{
		return false;
	}

	UWidgetBlueprint* DialogueBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_Dialogue"),
		UDialogueWidget::StaticClass(),
		OutError);
	if (!DialogueBlueprint
		|| !DialogueWidgetBuilder::BuildDialogueTree(DialogueBlueprint, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			DialogueBlueprint,
			FString::Printf(TEXT("%s/%s"), *AssetDirectory, TEXT("WBP_Dialogue")),
			OutError,
			UDialogueWidget::StaticClass()))
	{
		return false;
	}

	if (!EscapeWidgetBuilderUtils::ConfigureWidgetClassProperty(
		DialogueBlueprint,
		UDialogueWidget::StaticClass(),
		TEXT("OptionWidgetClass"),
		OptionBlueprint->GeneratedClass,
		OutError))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackages(
		{ OptionBlueprint, DialogueBlueprint },
		AssetDirectory,
		DialogueWidgetBuilder::ContextLabel,
		OutError);
}
