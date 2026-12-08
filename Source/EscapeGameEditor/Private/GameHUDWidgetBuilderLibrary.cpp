#include "GameHUDWidgetBuilderLibrary.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateNoResource.h"
#include "CharacterAttributesWidgetBuilderLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "DialogueWidgetBuilderLibrary.h"
#include "Engine/Texture2D.h"
#include "EscapeWidgetBlueprintBuilderUtils.h"
#include "Inventory/UI/InventoryHotbarWidget.h"
#include "InventoryWidgetBuilderLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "QuestJournalWidgetBuilderLibrary.h"
#include "QuestTrackerWidgetBuilderLibrary.h"
#include "UI/EscapeUIStyleTokens.h"
#include "UI/GameHUDWidget.h"
#include "UI/QuestTrackerWidget.h"
#include "WidgetBlueprint.h"

namespace GameHUDWidgetBuilder
{
	const TCHAR* DefaultAssetDirectory = TEXT("/Game/UI/Inventory");
	const TCHAR* HotbarWidgetPath = TEXT("/Game/UI/Inventory/WBP_HotBar.WBP_HotBar");
	const TCHAR* QuestTrackerWidgetPath = TEXT("/Game/UI/Quest/QuestTrack/WBP_QuestTracker.WBP_QuestTracker");
	const TCHAR* ContextLabel = TEXT("GameHUD");

	constexpr float ReferenceWidth = 1920.0f;
	constexpr float ReferenceHeight = 1080.0f;

	struct FHUDTextures
	{
		UTexture2D* CrestWithYuno = nullptr;
		UTexture2D* CrestActiveGlow = nullptr;
		UTexture2D* BarFrame = nullptr;
		UTexture2D* BarTrack = nullptr;
		UTexture2D* BarFillHP = nullptr;
		UTexture2D* BarFillHPGhost = nullptr;
		UTexture2D* BarFillStamina = nullptr;
		UTexture2D* BarFillPosture = nullptr;

		UTexture2D* BossFrame = nullptr;
		UTexture2D* BossFillHP = nullptr;
		UTexture2D* BossPostureTrack = nullptr;
		UTexture2D* BossPostureFill = nullptr;
		UTexture2D* BossFinialLeft = nullptr;
		UTexture2D* BossFinialRight = nullptr;

		UTexture2D* CompassRule = nullptr;
		UTexture2D* CompassMarker = nullptr;
		UTexture2D* InteractRibbon = nullptr;
		UTexture2D* KeycapSquare = nullptr;
	};

	bool LoadRequiredTextures(FHUDTextures& OutTextures, FString& OutError)
	{
		OutTextures.CrestWithYuno = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Crest_AstralSeal_WithYuno.T_HUD_Crest_AstralSeal_WithYuno"), OutError, ContextLabel);
		OutTextures.CrestActiveGlow = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Crest_LunarCore_Active.T_HUD_Crest_LunarCore_Active"), OutError, ContextLabel);
		OutTextures.BarFrame = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Frame_9Slice.T_HUD_Bar_Frame_9Slice"), OutError, ContextLabel);
		OutTextures.BarTrack = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Track_Empty.T_HUD_Bar_Track_Empty"), OutError, ContextLabel);
		OutTextures.BarFillHP = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Fill_HP.T_HUD_Bar_Fill_HP"), OutError, ContextLabel);
		OutTextures.BarFillHPGhost = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Fill_HPGhost.T_HUD_Bar_Fill_HPGhost"), OutError, ContextLabel);
		OutTextures.BarFillStamina = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Fill_Stamina.T_HUD_Bar_Fill_Stamina"), OutError, ContextLabel);
		OutTextures.BarFillPosture = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Bars/T_HUD_Bar_Fill_Posture.T_HUD_Bar_Fill_Posture"), OutError, ContextLabel);

		OutTextures.BossFrame = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Frame_9Slice.T_HUD_Boss_Frame_9Slice"), OutError, ContextLabel);
		OutTextures.BossFillHP = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Fill_HP.T_HUD_Boss_Fill_HP"), OutError, ContextLabel);
		OutTextures.BossPostureTrack = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Posture_Track.T_HUD_Boss_Posture_Track"), OutError, ContextLabel);
		OutTextures.BossPostureFill = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Posture_Fill.T_HUD_Boss_Posture_Fill"), OutError, ContextLabel);
		OutTextures.BossFinialLeft = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Finial_Left.T_HUD_Boss_Finial_Left"), OutError, ContextLabel);
		OutTextures.BossFinialRight = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Boss/T_HUD_Boss_Finial_Right.T_HUD_Boss_Finial_Right"), OutError, ContextLabel);

		OutTextures.CompassRule = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Compass/T_HUD_Compass_Rule.T_HUD_Compass_Rule"), OutError, ContextLabel);
		OutTextures.CompassMarker = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Compass/T_HUD_Compass_Marker_Quest.T_HUD_Compass_Marker_Quest"), OutError, ContextLabel);
		OutTextures.InteractRibbon = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Interact/T_HUD_Interact_Ribbon.T_HUD_Interact_Ribbon"), OutError, ContextLabel);
		OutTextures.KeycapSquare = EscapeWidgetBuilderUtils::LoadRequiredTexture(TEXT("/Game/UI/UI_v2/HUD/Interact/T_HUD_Keycap_Square.T_HUD_Keycap_Square"), OutError, ContextLabel);

		return OutTextures.CrestWithYuno
			&& OutTextures.CrestActiveGlow
			&& OutTextures.BarFrame
			&& OutTextures.BarTrack
			&& OutTextures.BarFillHP
			&& OutTextures.BarFillHPGhost
			&& OutTextures.BarFillStamina
			&& OutTextures.BarFillPosture
			&& OutTextures.BossFrame
			&& OutTextures.BossFillHP
			&& OutTextures.BossPostureTrack
			&& OutTextures.BossPostureFill
			&& OutTextures.BossFinialLeft
			&& OutTextures.BossFinialRight
			&& OutTextures.CompassRule
			&& OutTextures.CompassMarker
			&& OutTextures.InteractRibbon
			&& OutTextures.KeycapSquare;
	}

	UProgressBar* MakeTexturedBar(
		UWidgetTree* WidgetTree,
		FName Name,
		UTexture2D* BgTex,
		UTexture2D* FillTex,
		float LeftPx, float TopPx, float RightPx, float BottomPx,
		float DefaultPercent = 1.0f)
	{
		UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), Name);
		Bar->bIsVariable = true;
		Bar->SetPercent(DefaultPercent);
		Bar->SetFillColorAndOpacity(FLinearColor::White);
		Bar->SetVisibility(ESlateVisibility::HitTestInvisible);

		FProgressBarStyle Style = Bar->GetWidgetStyle();
		if (BgTex)
		{
			Style.BackgroundImage = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(BgTex, LeftPx, TopPx, RightPx, BottomPx);
		}
		else
		{
			Style.BackgroundImage = FSlateNoResource();
		}
		Style.FillImage = EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(FillTex, LeftPx, TopPx, RightPx, BottomPx);
		Bar->SetWidgetStyle(Style);
		return Bar;
	}

	bool BuildHUDTree(
		UWidgetBlueprint* Blueprint,
		UClass* HotbarClass,
		UClass* QuestTrackerClass,
		const FHUDTextures& Textures,
		FString& OutError)
	{
		UWidgetTree* WidgetTree = EscapeWidgetBuilderUtils::ResetWidgetTree(Blueprint);
		if (!WidgetTree)
		{
			OutError = TEXT("Could not create WidgetTree for WBP_HUD.");
			return false;
		}

		USafeZone* SafeZone = WidgetTree->ConstructWidget<USafeZone>(USafeZone::StaticClass(), TEXT("SafeZone_HUD"));
		WidgetTree->RootWidget = SafeZone;

		UScaleBox* ReferenceScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_HUDReference"));
		ReferenceScale->SetStretch(EStretch::ScaleToFit);
		ReferenceScale->SetStretchDirection(EStretchDirection::Both);
		SafeZone->SetContent(ReferenceScale);

		USizeBox* ReferenceSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_HUDReference"));
		ReferenceSize->SetWidthOverride(ReferenceWidth);
		ReferenceSize->SetHeightOverride(ReferenceHeight);
		ReferenceScale->SetContent(ReferenceSize);

		UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CanvasPanel_HUDRoot"));
		ReferenceSize->SetContent(RootCanvas);

		// ---- 1. 左上：星月菱印 + 生命/耐力/架势三联条（统一 52px 外安全边距 + 柔和暗烟底衬） ----
		const FVector2D VitalsOrigin(52.0f, 42.0f);
		UCanvasPanel* VitalsCluster = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Canvas_VitalsCluster"));
		VitalsCluster->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, VitalsCluster, VitalsOrigin, FVector2D(660.0f, 104.0f), 2);

		UImage* VitalsScrim = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_VitalsScrim"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.InteractRibbon));
		VitalsScrim->SetRenderOpacity(0.35f);
		EscapeWidgetBuilderUtils::AddToCanvas(VitalsCluster, VitalsScrim, FVector2D(92.0f, 12.0f), FVector2D(460.0f, 74.0f), 0);

		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_PlayerCrest"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.CrestWithYuno)),
			FVector2D(0.0f, 0.0f), FVector2D(88.0f, 94.0f), 3);

		UImage* CrestGlow = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_CrestActiveGlow"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.CrestActiveGlow), true);
		CrestGlow->SetRenderOpacity(0.0f);
		EscapeWidgetBuilderUtils::AddToCanvas(VitalsCluster, CrestGlow, FVector2D(0.0f, 0.0f), FVector2D(88.0f, 94.0f), 4);

		// 生命值条（1× 锐利刀锋外框 + 14px 紧致间距 + 象牙白高亮数值）
		const FVector2D HPBarPos(102.0f, 18.0f);
		const FVector2D HPBarSize(356.0f, 14.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, VitalsCluster, TEXT("Image_HPTrackBg"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BarTrack, 8.f, 0.f, 18.f, 0.f),
			HPBarPos + FVector2D(3.0f, 3.0f), HPBarSize - FVector2D(6.0f, 6.0f), 1);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			MakeTexturedBar(WidgetTree, TEXT("HealthGhostProgressBar"), nullptr, Textures.BarFillHPGhost, 8.f, 0.f, 18.f, 0.f),
			HPBarPos + FVector2D(3.0f, 3.0f), HPBarSize - FVector2D(6.0f, 6.0f), 2);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			MakeTexturedBar(WidgetTree, TEXT("HealthProgressBar"), nullptr, Textures.BarFillHP, 8.f, 0.f, 18.f, 0.f),
			HPBarPos + FVector2D(3.0f, 3.0f), HPBarSize - FVector2D(6.0f, 6.0f), 3);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, VitalsCluster, TEXT("Image_HPBarFrame"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BarFrame, 24.f, 0.f, 40.f, 0.f),
			HPBarPos, HPBarSize, 4);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("HealthText"), FText::FromString(TEXT("100 / 100")), 14,
				EscapeUIv2::LuminousIvory(), ETextJustify::Left, false, true),
			FVector2D(468.0f, 13.0f), FVector2D(170.0f, 22.0f), 5);

		// 耐力条
		const FVector2D StaminaPos(102.0f, 43.0f);
		const FVector2D StaminaSize(276.0f, 12.0f);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			MakeTexturedBar(WidgetTree, TEXT("StaminaProgressBar"), Textures.BarTrack, Textures.BarFillStamina, 8.f, 0.f, 18.f, 0.f),
			StaminaPos + FVector2D(3.0f, 2.0f), StaminaSize - FVector2D(6.0f, 4.0f), 2);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, VitalsCluster, TEXT("Image_StaminaBarFrame"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BarFrame, 24.f, 0.f, 40.f, 0.f),
			StaminaPos, StaminaSize, 4);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("StaminaText"), FText::FromString(TEXT("100 / 100")), 13,
				EscapeUIv2::BodyIvory(), ETextJustify::Left, false, true),
			FVector2D(388.0f, 38.0f), FVector2D(150.0f, 20.0f), 5);

		// 架势条
		const FVector2D PosturePos(102.0f, 66.0f);
		const FVector2D PostureSize(214.0f, 11.0f);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			MakeTexturedBar(WidgetTree, TEXT("PostureProgressBar"), Textures.BarTrack, Textures.BarFillPosture, 8.f, 0.f, 18.f, 0.f),
			PosturePos + FVector2D(3.0f, 2.0f), PostureSize - FVector2D(6.0f, 4.0f), 2);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, VitalsCluster, TEXT("Image_PostureBarFrame"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BarFrame, 24.f, 0.f, 40.f, 0.f),
			PosturePos, PostureSize, 4);
		EscapeWidgetBuilderUtils::AddToCanvas(
			VitalsCluster,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("PostureText"), FText::FromString(TEXT("100 / 100")), 13,
				EscapeUIv2::TitleGold(), ETextJustify::Left, false, true),
			FVector2D(326.0f, 61.0f), FVector2D(150.0f, 20.0f), 5);

		// ---- 2. 顶部居中：罗盘羽化底衬 + 细线 + 中心菱标 + 方位指示（留出 20px 顶部呼吸位） ----
		UImage* CompassScrim = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_CompassScrim"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.InteractRibbon));
		CompassScrim->SetRenderOpacity(0.52f);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, CompassScrim, FVector2D(700.0f, 20.0f), FVector2D(520.0f, 44.0f), 1);

		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_CompassRule"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.CompassRule)),
			FVector2D(704.0f, 24.0f), FVector2D(512.0f, 16.0f), 2);

		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_CompassCenterPip"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.CompassMarker)),
			FVector2D(952.0f, 18.0f), FVector2D(16.0f, 16.0f), 3);

		EscapeWidgetBuilderUtils::AddToCanvas(
			RootCanvas,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("CompassCardinalText"), FText::FromString(TEXT("北 · N")), 15,
				EscapeUIv2::LuminousIvory(), ETextJustify::Center, false, true, 40),
			FVector2D(880.0f, 41.0f), FVector2D(160.0f, 22.0f), 3);

		// ---- 3. 右上：内嵌任务追踪条（52px 对称右侧安全边距） ----
		UQuestTrackerWidget* QuestTrack = WidgetTree->ConstructWidget<UQuestTrackerWidget>(
			QuestTrackerClass, TEXT("QuestTrackWidget"));
		if (!QuestTrack)
		{
			OutError = TEXT("Could not construct embedded WBP_QuestTracker in WBP_HUD.");
			return false;
		}
		QuestTrack->bIsVariable = true;
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, QuestTrack, FVector2D(1516.0f, 42.0f), FVector2D(352.0f, 360.0f), 3);

		// ---- 4. 左下：5 槽快捷栏（52px 左/底对称安全边距） ----
		UScaleBox* HotbarScale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("ScaleBox_Hotbar"));
		HotbarScale->SetStretch(EStretch::ScaleToFit);
		UInventoryHotbarWidget* Hotbar = WidgetTree->ConstructWidget<UInventoryHotbarWidget>(
			HotbarClass, TEXT("HotbarWidget"));
		if (!Hotbar)
		{
			OutError = TEXT("Could not construct embedded WBP_HotBar in WBP_HUD.");
			return false;
		}
		Hotbar->bIsVariable = true;
		HotbarScale->SetContent(Hotbar);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, HotbarScale, FVector2D(52.0f, 958.0f), FVector2D(388.0f, 76.0f), 3);

		// ---- 5. 中下：世界交互提示带（无目标时自动 Collapsed） ----
		UOverlay* InteractContainer = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("InteractPromptContainer"));
		InteractContainer->bIsVariable = true;
		InteractContainer->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, InteractContainer, FVector2D(760.0f, 782.0f), FVector2D(400.0f, 48.0f), 5);

		EscapeWidgetBuilderUtils::FillOverlaySlot(
			InteractContainer->AddChildToOverlay(
				EscapeWidgetBuilderUtils::MakeDecorImage(
					WidgetTree, TEXT("Image_InteractRibbon"),
					EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.InteractRibbon))));

		UHorizontalBox* InteractRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HBox_InteractContent"));
		InteractRow->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* RowSlot = InteractContainer->AddChildToOverlay(InteractRow))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Center);
			RowSlot->SetVerticalAlignment(VAlign_Center);
		}

		USizeBox* KeycapBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SizeBox_InteractKeycap"));
		KeycapBox->SetWidthOverride(30.0f);
		KeycapBox->SetHeightOverride(30.0f);
		UOverlay* KeycapOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_InteractKeycap"));
		KeycapBox->SetContent(KeycapOverlay);
		EscapeWidgetBuilderUtils::FillOverlaySlot(
			KeycapOverlay->AddChildToOverlay(
				EscapeWidgetBuilderUtils::MakeDecorImage(
					WidgetTree, TEXT("Image_InteractKeycap"),
					EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.KeycapSquare))));
		UTextBlock* KeyText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("InteractKeyText"), FText::FromString(TEXT("E")), 15,
			EscapeUIv2::TitleGold(), ETextJustify::Center, false, true);
		if (UOverlaySlot* KeyTextSlot = KeycapOverlay->AddChildToOverlay(KeyText))
		{
			KeyTextSlot->SetHorizontalAlignment(HAlign_Center);
			KeyTextSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UHorizontalBoxSlot* KeyBoxSlot = InteractRow->AddChildToHorizontalBox(KeycapBox))
		{
			KeyBoxSlot->SetVerticalAlignment(VAlign_Center);
			KeyBoxSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		UTextBlock* InteractPromptText = EscapeWidgetBuilderUtils::MakeStyledText(
			WidgetTree, TEXT("InteractPromptText"), FText::FromString(TEXT("交互")), 17,
			EscapeUIv2::BodyIvory(), ETextJustify::Left, false, true);
		if (UHorizontalBoxSlot* PromptSlot = InteractRow->AddChildToHorizontalBox(InteractPromptText))
		{
			PromptSlot->SetVerticalAlignment(VAlign_Center);
		}

		// ---- 6. 底部居中：首领血条与架势条（整体上移至 Y=824，与快捷栏明确分层互不拥挤） ----
		UCanvasPanel* BossContainer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("BossBarContainer"));
		BossContainer->bIsVariable = true;
		BossContainer->SetVisibility(ESlateVisibility::Collapsed);
		EscapeWidgetBuilderUtils::AddToCanvas(RootCanvas, BossContainer, FVector2D(430.0f, 824.0f), FVector2D(1060.0f, 86.0f), 4);

		UImage* BossNameScrim = EscapeWidgetBuilderUtils::MakeDecorImage(
			WidgetTree, TEXT("Image_BossNameScrim"),
			EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.InteractRibbon));
		BossNameScrim->SetRenderOpacity(0.48f);
		EscapeWidgetBuilderUtils::AddToCanvas(BossContainer, BossNameScrim, FVector2D(44.0f, 0.0f), FVector2D(460.0f, 30.0f), 1);

		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			EscapeWidgetBuilderUtils::MakeStyledText(
				WidgetTree, TEXT("BossNameText"), FText::FromString(TEXT("接肢遗影 · 葛德弗雷")), 22,
				EscapeUIv2::LuminousIvory(), ETextJustify::Left, false, true, 40),
			FVector2D(64.0f, 1.0f), FVector2D(932.0f, 30.0f), 5);

		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_BossFinialLeft"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.BossFinialLeft)),
			FVector2D(2.0f, 18.0f), FVector2D(64.0f, 48.0f), 5);

		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			EscapeWidgetBuilderUtils::MakeDecorImage(
				WidgetTree, TEXT("Image_BossFinialRight"),
				EscapeWidgetBuilderUtils::MakeImageBrush2x(Textures.BossFinialRight)),
			FVector2D(994.0f, 18.0f), FVector2D(64.0f, 48.0f), 5);

		const FVector2D BossHPPos(60.0f, 34.0f);
		const FVector2D BossHPSize(940.0f, 18.0f);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, BossContainer, TEXT("Image_BossTrackBg"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BarTrack, 8.f, 0.f, 18.f, 0.f),
			BossHPPos + FVector2D(4.0f, 3.0f), BossHPSize - FVector2D(8.0f, 6.0f), 1);
		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			MakeTexturedBar(WidgetTree, TEXT("BossHealthGhostProgressBar"), nullptr, Textures.BarFillHPGhost, 8.f, 0.f, 8.f, 0.f),
			BossHPPos + FVector2D(4.0f, 3.0f), BossHPSize - FVector2D(8.0f, 6.0f), 2);
		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			MakeTexturedBar(WidgetTree, TEXT("BossHealthProgressBar"), nullptr, Textures.BossFillHP, 8.f, 0.f, 8.f, 0.f),
			BossHPPos + FVector2D(4.0f, 3.0f), BossHPSize - FVector2D(8.0f, 6.0f), 3);
		EscapeWidgetBuilderUtils::AddNineSlice2xToCanvas(
			WidgetTree, BossContainer, TEXT("Image_BossBarFrame"),
			EscapeWidgetBuilderUtils::MakeNineSliceBrush2x(Textures.BossFrame, 24.f, 0.f, 24.f, 0.f),
			BossHPPos, BossHPSize, 4);

		EscapeWidgetBuilderUtils::AddToCanvas(
			BossContainer,
			MakeTexturedBar(WidgetTree, TEXT("BossPostureProgressBar"), Textures.BossPostureTrack, Textures.BossPostureFill, 16.f, 0.f, 16.f, 0.f),
			FVector2D(210.0f, 58.0f), FVector2D(640.0f, 8.0f), 3);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		return true;
	}
}

bool UGameHUDWidgetBuilderLibrary::BuildGameHUDWidgets()
{
	FString Error;
	const bool bSucceeded = BuildGameHUDWidgetsAtPath(GameHUDWidgetBuilder::DefaultAssetDirectory, Error);
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("GameHUD UI build failed: %s"), *Error);
	}
	return bSucceeded;
}

bool UGameHUDWidgetBuilderLibrary::BuildGameHUDWidgetsAtPath(
	const FString& AssetDirectory,
	FString& OutError)
{
	OutError.Reset();
	if (!EscapeWidgetBuilderUtils::ValidateGameAssetDirectory(
		AssetDirectory, GameHUDWidgetBuilder::ContextLabel, OutError))
	{
		return false;
	}

	GameHUDWidgetBuilder::FHUDTextures Textures;
	if (!GameHUDWidgetBuilder::LoadRequiredTextures(Textures, OutError))
	{
		return false;
	}

	UWidgetBlueprint* HotbarBP = LoadObject<UWidgetBlueprint>(nullptr, GameHUDWidgetBuilder::HotbarWidgetPath);
	if (!HotbarBP || !HotbarBP->GeneratedClass
		|| !HotbarBP->GeneratedClass->IsChildOf(UInventoryHotbarWidget::StaticClass()))
	{
		OutError = FString::Printf(TEXT("Required WBP_HotBar is missing or invalid: %s"), GameHUDWidgetBuilder::HotbarWidgetPath);
		return false;
	}

	UWidgetBlueprint* TrackerBP = LoadObject<UWidgetBlueprint>(nullptr, GameHUDWidgetBuilder::QuestTrackerWidgetPath);
	if (!TrackerBP || !TrackerBP->GeneratedClass
		|| !TrackerBP->GeneratedClass->IsChildOf(UQuestTrackerWidget::StaticClass()))
	{
		OutError = FString::Printf(TEXT("Required WBP_QuestTracker is missing or invalid: %s"), GameHUDWidgetBuilder::QuestTrackerWidgetPath);
		return false;
	}

	UWidgetBlueprint* HUDBlueprint = EscapeWidgetBuilderUtils::LoadOrCreateWidgetBlueprint(
		AssetDirectory,
		TEXT("WBP_HUD"),
		UGameHUDWidget::StaticClass(),
		OutError);
	if (!HUDBlueprint
		|| !GameHUDWidgetBuilder::BuildHUDTree(
			HUDBlueprint, HotbarBP->GeneratedClass, TrackerBP->GeneratedClass, Textures, OutError)
		|| !EscapeWidgetBuilderUtils::CompileAndVerifyWidgetBlueprint(
			HUDBlueprint, TEXT("WBP_HUD"), OutError, UGameHUDWidget::StaticClass()))
	{
		return false;
	}

	return EscapeWidgetBuilderUtils::SaveAssetPackage(
		HUDBlueprint, AssetDirectory, GameHUDWidgetBuilder::ContextLabel, OutError);
}

bool UGameHUDWidgetBuilderLibrary::BuildAllEscapeUIv2Widgets(FString& OutSummary)
{
	TArray<FString> Lines;
	bool bAllOk = true;

	auto RunStep = [&](const TCHAR* Name, bool bOk)
	{
		Lines.Add(FString::Printf(TEXT("%s: %s"), Name, bOk ? TEXT("OK") : TEXT("FAILED")));
		bAllOk &= bOk;
	};

	// 按严格依赖顺序构建：QuestTracker -> QuestJournal -> Dialogue -> Inventory -> CharacterAttributes -> GameHUD
	RunStep(TEXT("QuestTracker (WBP_QuestObjectiveRow, WBP_QuestTracker)"), UQuestTrackerWidgetBuilderLibrary::BuildQuestTrackerWidgets());
	RunStep(TEXT("QuestJournal (WBP_QuestRow, WBP_QuestJournal)"), UQuestJournalWidgetBuilderLibrary::BuildQuestJournalWidget());
	RunStep(TEXT("Dialogue (WBP_DialogueOption, WBP_Dialogue)"), UDialogueWidgetBuilderLibrary::BuildDialogueWidgets());
	RunStep(TEXT("Inventory (WBP_ItemToolTip, WBP_InventorySlot, WBP_HotBar, WBP_InventoryMenu)"), UInventoryWidgetBuilderLibrary::BuildInventoryWidgets());
	RunStep(TEXT("CharacterAttributes (WBP_EquipmentSlot, WBP_AttributeRow, WBP_CharacterAttributesMenu)"), UCharacterAttributesWidgetBuilderLibrary::BuildCharacterAttributesWidgets());
	RunStep(TEXT("GameHUD (WBP_HUD)"), UGameHUDWidgetBuilderLibrary::BuildGameHUDWidgets());

	OutSummary = FString::Join(Lines, TEXT("\n"));
	UE_LOG(LogTemp, Log, TEXT("BuildAllEscapeUIv2Widgets finished (AllOk=%s):\n%s"),
		bAllOk ? TEXT("true") : TEXT("false"), *OutSummary);
	return bAllOk;
}
