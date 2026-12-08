// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/RuntimePropertyTunerWidget.h"

#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CombatCameraFeedbackComponent.h"
#include "Core/EscapeGame.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Styling/CoreStyle.h"
#include "UI/EscapeUIStyleTokens.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/**
	 * 原生 Slate 拖拽手柄控件（用于标题栏自由拖动与右下角边角缩放）。
	 * 自动捕获鼠标并除以 Geometry.Scale 做 DPI 归一化，确保各缩放比例下 1:1 跟手。
	 */
	class SRuntimeTunerDragHandle : public SCompoundWidget
	{
	public:
		DECLARE_DELEGATE_OneParam(FOnDragDelta, const FVector2D&);

		SLATE_BEGIN_ARGS(SRuntimeTunerDragHandle)
			: _CursorType(EMouseCursor::GrabHand)
		{}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(EMouseCursor::Type, CursorType)
			SLATE_EVENT(FOnDragDelta, OnDragDelta)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			CursorType = InArgs._CursorType;
			OnDragDelta = InArgs._OnDragDelta;
			ChildSlot
			[
				InArgs._Content.Widget
			];
		}

		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				bIsDragging = true;
				LastScreenPos = MouseEvent.GetScreenSpacePosition();
				return FReply::Handled().CaptureMouse(SharedThis(this));
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			if (bIsDragging && HasMouseCapture())
			{
				const FVector2D CurrentPos = MouseEvent.GetScreenSpacePosition();
				const float InvScale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? (1.0f / MyGeometry.Scale) : 1.0f;
				const FVector2D Delta = (CurrentPos - LastScreenPos) * InvScale;
				LastScreenPos = CurrentPos;
				if (!Delta.IsNearlyZero())
				{
					OnDragDelta.ExecuteIfBound(Delta);
				}
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			if (bIsDragging && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				bIsDragging = false;
				return FReply::Handled().ReleaseMouseCapture();
			}
			return FReply::Unhandled();
		}

		virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
		{
			return FCursorReply::Cursor(bIsDragging && CursorType == EMouseCursor::GrabHand
				? EMouseCursor::GrabHandClosed
				: CursorType);
		}

	private:
		EMouseCursor::Type CursorType = EMouseCursor::GrabHand;
		FOnDragDelta OnDragDelta;
		bool bIsDragging = false;
		FVector2D LastScreenPos = FVector2D::ZeroVector;
	};

	FLinearColor BadgeAccentColor(const FString& BadgeText)
	{
		if (BadgeText == TEXT("★") || BadgeText == TEXT("锁") || BadgeText == TEXT("自研"))
		{
			return EscapeUIv2::ExecutableGold();
		}
		if (BadgeText == TEXT("♥") || BadgeText == TEXT("GAS"))
		{
			return EscapeUIv2::Hex(TEXT("75C295"));
		}
		if (BadgeText == TEXT("BOSS") || BadgeText == TEXT("敌"))
		{
			return EscapeUIv2::Hex(TEXT("D86A5E"));
		}
		if (BadgeText == TEXT("⚔") || BadgeText == TEXT("PC") || BadgeText == TEXT("CM") || BadgeText == TEXT("引擎"))
		{
			return EscapeUIv2::LunarMistTeal();
		}
		if (BadgeText == TEXT("DA") || BadgeText == TEXT("BP"))
		{
			return EscapeUIv2::RarityEpic();
		}
		return EscapeUIv2::SubheadStone();
	}

	FLinearColor GASStatAccentColor(const FString& PropertyPath)
	{
		if (PropertyPath.Contains(TEXT("Health"), ESearchCase::IgnoreCase))
		{
			return EscapeUIv2::Hex(TEXT("DF6A5E"));
		}
		if (PropertyPath.Contains(TEXT("Stamina"), ESearchCase::IgnoreCase))
		{
			return EscapeUIv2::Hex(TEXT("6DC292"));
		}
		if (PropertyPath.Contains(TEXT("Posture"), ESearchCase::IgnoreCase))
		{
			return EscapeUIv2::ExecutableGold();
		}
		if (PropertyPath.Contains(TEXT("Critical"), ESearchCase::IgnoreCase))
		{
			return EscapeUIv2::Hex(TEXT("B68EE0"));
		}
		if (PropertyPath.Contains(TEXT("Attack"), ESearchCase::IgnoreCase))
		{
			return EscapeUIv2::Hex(TEXT("E29E5B"));
		}
		return EscapeUIv2::LunarMistTeal();
	}
}

/** 悬浮调优台专属样式表（与《星月断章》UI_v2 色系同源，全部画刷由控件持久持有）。 */
struct FRuntimePropertyTunerStyle
{
	// 颜色令牌
	const FLinearColor ObsidianDeep = EscapeUIv2::Hex(TEXT("0C0B09"), 0.97f);
	const FLinearColor ObsidianShell = EscapeUIv2::Hex(TEXT("13120F"), 0.95f);
	const FLinearColor HeaderSurface = EscapeUIv2::Hex(TEXT("1B1914"), 0.98f);
	const FLinearColor ToolbarSurface = EscapeUIv2::Hex(TEXT("151410"), 0.96f);
	const FLinearColor CardSurface = EscapeUIv2::Hex(TEXT("191713"), 0.97f);
	const FLinearColor EngineCardSurface = EscapeUIv2::Hex(TEXT("151717"), 0.96f);
	const FLinearColor StatsCardSurface = EscapeUIv2::Hex(TEXT("1B1615"), 0.97f);
	const FLinearColor RowEven = EscapeUIv2::Hex(TEXT("1E1C17"), 0.72f);
	const FLinearColor RowOdd = EscapeUIv2::Hex(TEXT("171612"), 0.62f);
	const FLinearColor RowModified = EscapeUIv2::Hex(TEXT("C9AF76"), 0.11f);
	const FLinearColor InputWell = EscapeUIv2::Hex(TEXT("0A0907"), 0.98f);
	const FLinearColor AccentGold = EscapeUIv2::ExecutableGold();
	const FLinearColor AccentGoldBright = EscapeUIv2::Hex(TEXT("EAD6A4"));
	const FLinearColor AccentTeal = EscapeUIv2::LunarMistTeal();
	const FLinearColor AccentTealBright = EscapeUIv2::LunarMistHighlight();
	const FLinearColor AccentVitalMint = EscapeUIv2::Hex(TEXT("72C193"));
	const FLinearColor AccentVitalRose = EscapeUIv2::Hex(TEXT("DF6A5E"));
	const FLinearColor AccentCrimson = EscapeUIv2::Hex(TEXT("C9564B"));
	const FLinearColor AxisRed = EscapeUIv2::Hex(TEXT("CE5B50"));
	const FLinearColor AxisGreen = EscapeUIv2::Hex(TEXT("62A871"));
	const FLinearColor AxisBlue = EscapeUIv2::Hex(TEXT("5E98BD"));
	const FLinearColor AxisAlpha = EscapeUIv2::Hex(TEXT("C7C2B6"));
	const FLinearColor TextPrimary = EscapeUIv2::Hex(TEXT("EAE5DC"));
	const FLinearColor TextSecondary = EscapeUIv2::Hex(TEXT("A49E91"));
	const FLinearColor TextMuted = EscapeUIv2::Hex(TEXT("787368"));
	const FLinearColor DividerLine = EscapeUIv2::Hex(TEXT("2E2C25"), 0.95f);

	// 字体层级
	FSlateFontInfo FontTitle = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	FSlateFontInfo FontTier = FCoreStyle::GetDefaultFontStyle("Bold", 10);
	FSlateFontInfo FontSection = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	FSlateFontInfo FontGroup = FCoreStyle::GetDefaultFontStyle("Bold", 8);
	FSlateFontInfo FontLabel = FCoreStyle::GetDefaultFontStyle("Regular", 10);
	FSlateFontInfo FontValue = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	FSlateFontInfo FontCaption = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	FSlateFontInfo FontBadge = FCoreStyle::GetDefaultFontStyle("Bold", 8);

	// 结构画刷
	FSlateRoundedBoxBrush OuterShadowBrush;
	FSlateRoundedBoxBrush ShellBrush;
	FSlateRoundedBoxBrush HeaderBrush;
	FSlateRoundedBoxBrush FooterBrush;
	FSlateRoundedBoxBrush SidebarBrush;
	FSlateRoundedBoxBrush ToolbarBrush;
	FSlateRoundedBoxBrush QuickRibbonBrush;
	FSlateRoundedBoxBrush OverviewBarBrush;
	FSlateRoundedBoxBrush CombatActionDeckBrush;

	// 三段式层级容器画刷
	FSlateRoundedBoxBrush TierCustomHeaderBrush;
	FSlateRoundedBoxBrush TierStatsHeaderBrush;
	FSlateRoundedBoxBrush TierEngineHeaderBrush;
	FSlateRoundedBoxBrush TierExtendedHeaderBrush;

	FSlateRoundedBoxBrush CategoryCardBrush;
	FSlateRoundedBoxBrush StatsCardBrush;
	FSlateRoundedBoxBrush EngineCardBrush;
	FSlateRoundedBoxBrush ObjectBannerBrush;
	FSlateRoundedBoxBrush SearchWellBrush;
	FSlateRoundedBoxBrush KeycapBrush;
	FSlateRoundedBoxBrush PopupMenuBrush;
	FSlateRoundedBoxBrush RowEvenBrush;
	FSlateRoundedBoxBrush RowOddBrush;
	FSlateRoundedBoxBrush RowModifiedBrush;
	FSlateRoundedBoxBrush GoldBarBrush;
	FSlateRoundedBoxBrush TealBarBrush;
	FSlateRoundedBoxBrush RoseBarBrush;
	FSlateRoundedBoxBrush MintBarBrush;
	FSlateRoundedBoxBrush MutedBarBrush;
	FSlateRoundedBoxBrush DividerBrush;
	FSlateRoundedBoxBrush CountPillBrush;
	FSlateRoundedBoxBrush GoldPillBrush;
	FSlateRoundedBoxBrush MintPillBrush;
	FSlateRoundedBoxBrush TealPillBrush;
	FSlateRoundedBoxBrush ModifiedPillBrush;
	FSlateRoundedBoxBrush BadgeChipBrush;
	FSlateRoundedBoxBrush LiveCurrentPillBrush;

	// 交互控件样式
	FButtonStyle SidebarItemNormalStyle;
	FButtonStyle SidebarItemSelectedStyle;
	FButtonStyle PillButtonStyle;
	FButtonStyle PillButtonActiveStyle;
	FButtonStyle PillButtonGoldActiveStyle;
	FButtonStyle PrimaryGoldButtonStyle;
	FButtonStyle QuickMintButtonStyle;
	FButtonStyle QuickGoldButtonStyle;
	FButtonStyle QuickTealButtonStyle;
	FButtonStyle DangerGhostButtonStyle;
	FButtonStyle CloseButtonStyle;
	FButtonStyle CategoryHeaderButtonStyle;
	FButtonStyle TierToggleButtonStyle;
	FButtonStyle BoolOnButtonStyle;
	FButtonStyle BoolOffButtonStyle;
	FButtonStyle ResetIconButtonStyle;
	FButtonStyle LinkJumpButtonStyle;
	FButtonStyle ShakePreviewButtonStyle;
	FButtonStyle DropdownItemStyle;
	FButtonStyle DropdownItemSelectedStyle;

	FSpinBoxStyle SpinBoxStyle;
	FEditableTextBoxStyle SearchBoxStyle;
	FEditableTextBoxStyle TextInputStyle;
	FScrollBarStyle ScrollBarStyle;
	FComboButtonStyle ComboButtonStyle;

	FRuntimePropertyTunerStyle()
		: OuterShadowBrush(EscapeUIv2::Hex(TEXT("040403"), 0.56f), 14.f)
		, ShellBrush(ObsidianShell, 12.f, EscapeUIv2::Hex(TEXT("6A624D"), 0.80f), 1.25f)
		, HeaderBrush(HeaderSurface, FVector4(11.f, 11.f, 0.f, 0.f))
		, FooterBrush(HeaderSurface, FVector4(0.f, 0.f, 11.f, 11.f))
		, SidebarBrush(ObsidianDeep, FVector4(0.f, 0.f, 0.f, 0.f))
		, ToolbarBrush(ToolbarSurface, 0.f)
		, QuickRibbonBrush(EscapeUIv2::Hex(TEXT("221E16"), 0.95f), 0.f)
		, OverviewBarBrush(EscapeUIv2::Hex(TEXT("1A1814"), 0.96f), 8.f, EscapeUIv2::Hex(TEXT("3A362C"), 0.92f), 1.0f)
		, CombatActionDeckBrush(EscapeUIv2::Hex(TEXT("1F1816"), 0.96f), 7.f, EscapeUIv2::Hex(TEXT("5B3B35"), 0.82f), 1.0f)
		, TierCustomHeaderBrush(EscapeUIv2::Hex(TEXT("242017"), 0.98f), 7.f, EscapeUIv2::Hex(TEXT("786743"), 0.82f), 1.0f)
		, TierStatsHeaderBrush(EscapeUIv2::Hex(TEXT("231918"), 0.98f), 7.f, EscapeUIv2::Hex(TEXT("7D463F"), 0.80f), 1.0f)
		, TierEngineHeaderBrush(EscapeUIv2::Hex(TEXT("171D1E"), 0.98f), 7.f, EscapeUIv2::Hex(TEXT("445B5F"), 0.80f), 1.0f)
		, TierExtendedHeaderBrush(EscapeUIv2::Hex(TEXT("181715"), 0.96f), 7.f, EscapeUIv2::Hex(TEXT("3B3932"), 0.85f), 1.0f)
		, CategoryCardBrush(CardSurface, 8.f, EscapeUIv2::Hex(TEXT("353127"), 0.95f), 1.0f)
		, StatsCardBrush(StatsCardSurface, 8.f, EscapeUIv2::Hex(TEXT("47312E"), 0.92f), 1.0f)
		, EngineCardBrush(EngineCardSurface, 8.f, EscapeUIv2::Hex(TEXT("2C3638"), 0.92f), 1.0f)
		, ObjectBannerBrush(EscapeUIv2::Hex(TEXT("201E19"), 0.94f), 5.f, EscapeUIv2::Hex(TEXT("3C382D"), 0.80f), 1.0f)
		, SearchWellBrush(InputWell, 6.f, EscapeUIv2::Hex(TEXT("3E3B31"), 1.0f), 1.0f)
		, KeycapBrush(EscapeUIv2::Hex(TEXT("26241E"), 1.0f), 4.f, EscapeUIv2::Hex(TEXT("635C49"), 0.95f), 1.0f)
		, PopupMenuBrush(EscapeUIv2::Hex(TEXT("151410"), 0.98f), 7.f, EscapeUIv2::Hex(TEXT("6B634E"), 0.90f), 1.0f)
		, RowEvenBrush(RowEven, 5.f)
		, RowOddBrush(RowOdd, 5.f)
		, RowModifiedBrush(RowModified, 5.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.38f), 1.0f)
		, GoldBarBrush(AccentGold, 2.f)
		, TealBarBrush(AccentTeal, 2.f)
		, RoseBarBrush(AccentVitalRose, 2.f)
		, MintBarBrush(AccentVitalMint, 2.f)
		, MutedBarBrush(TextMuted, 2.f)
		, DividerBrush(DividerLine, 0.f)
		, CountPillBrush(EscapeUIv2::Hex(TEXT("25231D"), 1.0f), 8.f, EscapeUIv2::Hex(TEXT("444035"), 0.9f), 1.0f)
		, GoldPillBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.16f), 8.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.55f), 1.0f)
		, MintPillBrush(EscapeUIv2::Hex(TEXT("72C193"), 0.16f), 8.f, EscapeUIv2::Hex(TEXT("72C193"), 0.55f), 1.0f)
		, TealPillBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.16f), 8.f, EscapeUIv2::Hex(TEXT("7CA8AE"), 0.55f), 1.0f)
		, ModifiedPillBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.18f), 8.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.65f), 1.0f)
		, BadgeChipBrush(EscapeUIv2::Hex(TEXT("211F1A"), 1.0f), 4.f, EscapeUIv2::Hex(TEXT("4A463A"), 0.85f), 1.0f)
		, LiveCurrentPillBrush(EscapeUIv2::Hex(TEXT("72C193"), 0.16f), 4.f, EscapeUIv2::Hex(TEXT("72C193"), 0.50f), 1.0f)
	{
		// 侧边栏项按钮
		SidebarItemNormalStyle
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent, 6.f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("23211B"), 0.90f), 6.f, EscapeUIv2::Hex(TEXT("484438"), 0.7f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2D2A22"), 0.95f), 6.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		SidebarItemSelectedStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2A261C"), 0.96f), 6.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.65f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("322D21"), 0.98f), 6.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.84f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2A261C"), 0.96f), 6.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.84f), 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		// 通用胶囊按钮
		PillButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("22201A"), 0.95f), 5.f, EscapeUIv2::Hex(TEXT("454136"), 0.95f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2D2A22"), 1.0f), 5.f, EscapeUIv2::Hex(TEXT("7A735E"), 1.0f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("1A1914"), 1.0f), 5.f, EscapeUIv2::Hex(TEXT("8A846E"), 1.0f), 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		PillButtonActiveStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.22f), 5.f, EscapeUIv2::Hex(TEXT("7CA8AE"), 0.85f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.32f), 5.f, AccentTealBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.20f), 5.f, AccentTeal, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		PillButtonGoldActiveStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.22f), 5.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.85f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.32f), 5.f, AccentGoldBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.18f), 5.f, AccentGold, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		PrimaryGoldButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("5E4F31"), 0.96f), 5.f, AccentGold, 1.1f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("78653F"), 1.0f), 5.f, AccentGoldBright, 1.2f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("4B3F27"), 1.0f), 5.f, AccentGold, 1.0f))
			.SetDisabled(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("22201A"), 0.7f), 5.f, EscapeUIv2::Hex(TEXT("3C3930"), 0.7f), 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		QuickMintButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("1C2D24"), 0.96f), 5.f, EscapeUIv2::Hex(TEXT("4F8E6A"), 0.90f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("264032"), 1.0f), 5.f, AccentVitalMint, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("17261E"), 1.0f), 5.f, AccentVitalMint, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		QuickGoldButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2D2518"), 0.96f), 5.f, EscapeUIv2::Hex(TEXT("8E784B"), 0.90f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("403420"), 1.0f), 5.f, AccentGold, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("241D13"), 1.0f), 5.f, AccentGoldBright, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		QuickTealButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("1A2628"), 0.96f), 5.f, EscapeUIv2::Hex(TEXT("557B81"), 0.90f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("24363A"), 1.0f), 5.f, AccentTealBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("162022"), 1.0f), 5.f, AccentTeal, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		DangerGhostButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("291B19"), 0.95f), 5.f, EscapeUIv2::Hex(TEXT("783B35"), 0.88f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("4D2420"), 0.98f), 5.f, AccentCrimson, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("331916"), 1.0f), 5.f, AccentCrimson, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		CloseButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("26231D"), 0.9f), 5.f, EscapeUIv2::Hex(TEXT("4B463A"), 0.8f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("8C362E"), 0.95f), 5.f, AccentCrimson, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("6B2721"), 1.0f), 5.f, AccentCrimson, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		CategoryHeaderButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("211F1A"), 0.95f), FVector4(7.f, 7.f, 0.f, 0.f)))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2A2720"), 1.0f), FVector4(7.f, 7.f, 0.f, 0.f)))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("1E1C17"), 1.0f), FVector4(7.f, 7.f, 0.f, 0.f)))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		TierToggleButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("12110E"), 0.55f), 4.f, EscapeUIv2::Hex(TEXT("4D483C"), 0.65f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("29261F"), 0.92f), 4.f, EscapeUIv2::Hex(TEXT("8B8066"), 0.90f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("1C1A15"), 0.95f), 4.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		BoolOnButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.24f), 11.f, AccentTeal, 1.1f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.34f), 11.f, AccentTealBright, 1.2f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.18f), 11.f, AccentTeal, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		BoolOffButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("141310"), 0.98f), 11.f, EscapeUIv2::Hex(TEXT("444035"), 0.95f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("201E19"), 1.0f), 11.f, EscapeUIv2::Hex(TEXT("6E6753"), 1.0f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("141310"), 1.0f), 11.f, EscapeUIv2::Hex(TEXT("6E6753"), 1.0f), 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		ResetIconButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.15f), 5.f, EscapeUIv2::Hex(TEXT("C9AF76"), 0.6f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.30f), 5.f, AccentGoldBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.12f), 5.f, AccentGold, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		LinkJumpButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.14f), 5.f, EscapeUIv2::Hex(TEXT("7CA8AE"), 0.65f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.28f), 5.f, AccentTealBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.12f), 5.f, AccentTeal, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		ShakePreviewButtonStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2C261B"), 0.96f), 4.f, EscapeUIv2::Hex(TEXT("7C6B49"), 0.85f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("3E3524"), 1.0f), 4.f, AccentGold, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("241F15"), 1.0f), 4.f, AccentGoldBright, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, 0.f));

		DropdownItemStyle
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor::Transparent, 4.f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("2A2720"), 1.0f), 4.f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("353126"), 1.0f), 4.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		DropdownItemSelectedStyle
			.SetNormal(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.24f), 4.f, EscapeUIv2::Hex(TEXT("7CA8AE"), 0.7f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.34f), 4.f, AccentTealBright, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.24f), 4.f, AccentTeal, 1.0f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f));

		// SpinBox 数值滑块样式（深色凹槽 + 滑动进度柔光 + 月雾青焦点边框）
		SpinBoxStyle = FCoreStyle::Get().GetWidgetStyle<FSpinBoxStyle>("SpinBox");
		SpinBoxStyle
			.SetBackgroundBrush(FSlateRoundedBoxBrush(InputWell, 5.f, EscapeUIv2::Hex(TEXT("3D3A30"), 1.0f), 1.0f))
			.SetHoveredBackgroundBrush(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("11100D"), 1.0f), 5.f, EscapeUIv2::Hex(TEXT("736B56"), 1.0f), 1.0f))
			.SetActiveBackgroundBrush(FSlateRoundedBoxBrush(InputWell, 5.f, AccentTeal, 1.25f))
			.SetInactiveFillBrush(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.14f), 4.f))
			.SetHoveredFillBrush(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("7CA8AE"), 0.22f), 4.f))
			.SetActiveFillBrush(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("C9AF76"), 0.28f), 4.f))
			.SetArrowsImage(FSlateNoResource())
			.SetForegroundColor(FSlateColor(TextPrimary))
			.SetTextPadding(FMargin(8.f, 3.5f, 8.f, 3.5f));

		// 搜索框样式
		SearchBoxStyle = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
		SearchBoxStyle
			.SetBackgroundImageNormal(FSlateNoResource())
			.SetBackgroundImageHovered(FSlateNoResource())
			.SetBackgroundImageFocused(FSlateNoResource())
			.SetBackgroundImageReadOnly(FSlateNoResource())
			.SetBackgroundColor(FLinearColor::Transparent)
			.SetForegroundColor(FSlateColor(TextPrimary))
			.SetFocusedForegroundColor(FSlateColor(FLinearColor::White))
			.SetFont(FontValue)
			.SetPadding(FMargin(2.f, 2.f, 2.f, 2.f));

		// 字符串/Name 属性输入框样式
		TextInputStyle = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
		TextInputStyle
			.SetBackgroundImageNormal(FSlateRoundedBoxBrush(InputWell, 5.f, EscapeUIv2::Hex(TEXT("3D3A30"), 1.0f), 1.0f))
			.SetBackgroundImageHovered(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("11100D"), 1.0f), 5.f, EscapeUIv2::Hex(TEXT("736B56"), 1.0f), 1.0f))
			.SetBackgroundImageFocused(FSlateRoundedBoxBrush(InputWell, 5.f, AccentTeal, 1.25f))
			.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("151410"), 0.8f), 5.f, EscapeUIv2::Hex(TEXT("2C2A23"), 0.8f), 1.0f))
			.SetBackgroundColor(FLinearColor::White)
			.SetForegroundColor(FSlateColor(TextPrimary))
			.SetFocusedForegroundColor(FSlateColor(FLinearColor::White))
			.SetFont(FontValue)
			.SetPadding(FMargin(8.f, 4.f, 8.f, 4.f));

		// 极细圆角滚动条样式
		const FSlateNoResource NoBrush;
		ScrollBarStyle
			.SetThickness(5.f)
			.SetHorizontalBackgroundImage(NoBrush)
			.SetVerticalBackgroundImage(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("0B0A08"), 0.55f), 3.f))
			.SetVerticalTopSlotImage(NoBrush)
			.SetVerticalBottomSlotImage(NoBrush)
			.SetHorizontalTopSlotImage(NoBrush)
			.SetHorizontalBottomSlotImage(NoBrush)
			.SetNormalThumbImage(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("5E5848"), 0.85f), 3.f))
			.SetHoveredThumbImage(FSlateRoundedBoxBrush(EscapeUIv2::Hex(TEXT("9A8F73"), 0.95f), 3.f))
			.SetDraggedThumbImage(FSlateRoundedBoxBrush(AccentGold, 3.f));

		// 枚举下拉按钮样式
		ComboButtonStyle = FCoreStyle::Get().GetWidgetStyle<FComboButtonStyle>("ComboButton");
		ComboButtonStyle
			.SetButtonStyle(PillButtonStyle)
			.SetDownArrowImage(FSlateNoResource())
			.SetMenuBorderBrush(PopupMenuBrush)
			.SetMenuBorderPadding(FMargin(4.f));
	}
};

URuntimePropertyTunerWidget::URuntimePropertyTunerWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

URuntimePropertyTunerWidget::~URuntimePropertyTunerWidget() = default;

void URuntimePropertyTunerWidget::EnsureStyleInitialized()
{
	if (!Style)
	{
		Style = MakeShared<FRuntimePropertyTunerStyle>();
	}
}

void URuntimePropertyTunerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!bInitializedDefaultPosition)
	{
		bInitializedDefaultPosition = true;
		FVector2D ViewportSize(1920.f, 1080.f);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(ViewportSize);
		}
		const float DPIScale = FMath::Max(0.5f, ViewportSize.Y / 1080.f);
		const FVector2D LogicalViewport = ViewportSize / DPIScale;
		WindowSize.X = FMath::Min(WindowSize.X, FMath::Max(640.f, LogicalViewport.X - 60.f));
		WindowSize.Y = FMath::Min(WindowSize.Y, FMath::Max(460.f, LogicalViewport.Y - 60.f));
		WindowOffset.X = FMath::Max(20.f, LogicalViewport.X - WindowSize.X - 24.f);
		WindowOffset.Y = 24.f;
	}
	RefreshAllTargets();
}

void URuntimePropertyTunerWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	RootWindowBox.Reset();
	BackdropBlur.Reset();
	SidebarListBox.Reset();
	InspectorListBox.Reset();
	InspectorScrollBox.Reset();
	SearchTextBox.Reset();
	MainBodyContainer.Reset();
	QuickPreviewRibbon.Reset();
	BackNavButtonContainer.Reset();
	GhostOpacityButton.Reset();
	LockInputButton.Reset();
	OnlyModifiedButton.Reset();
	AllEngineButton.Reset();
}

FReply URuntimePropertyTunerWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (ToggleKey.IsValid() && InKeyEvent.GetKey() == ToggleKey)
	{
		OnCloseRequested.ExecuteIfBound();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::RebuildWidget()
{
	EnsureStyleInitialized();
	const FRuntimePropertyTunerStyle& S = *Style;

	auto MakeHeaderActionPill = [&](
		TSharedPtr<SButton>& OutButtonSlot,
		TAttribute<FText> LabelAttr,
		const FButtonStyle* InitialBtnStyle,
		TAttribute<FSlateColor> TextColorAttr,
		const FString& TooltipStr,
		FOnClicked OnClickHandler) -> TSharedRef<SWidget>
	{
		return SAssignNew(OutButtonSlot, SButton)
			.ButtonStyle(InitialBtnStyle)
			.ContentPadding(FMargin(8.f, 3.5f))
			.ToolTipText(FText::FromString(TooltipStr))
			.OnClicked(OnClickHandler)
			[
				SNew(STextBlock)
				.Text(LabelAttr)
				.Font(S.FontCaption)
				.ColorAndOpacity(TextColorAttr)
			];
	};
	TSharedPtr<SButton> UnusedTempButton;

	// 顶部标题栏（整条支持鼠标按住自由拖拽）
	TSharedRef<SWidget> TitleBar =
		SNew(SBorder)
		.BorderImage(&S.HeaderBrush)
		.Padding(FMargin(14.f, 9.f, 10.f, 9.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(SRuntimeTunerDragHandle)
				.CursorType(EMouseCursor::GrabHand)
				.OnDragDelta(SRuntimeTunerDragHandle::FOnDragDelta::CreateUObject(this, &URuntimePropertyTunerWidget::ApplyWindowOffsetDelta))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("◈")))
						.Font(S.FontTitle)
						.ColorAndOpacity(S.AccentGold)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("参数实时调优台")))
						.Font(S.FontTitle)
						.ColorAndOpacity(S.AccentGoldBright)
						.ShadowOffset(FVector2D(1.f, 1.f))
						.ShadowColorAndOpacity(EscapeUIv2::TextShadow())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBorder)
						.BorderImage(&S.KeycapBrush)
						.Padding(FMargin(6.f, 1.f))
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(ToggleKey.IsValid() ? ToggleKey.GetDisplayName().ToString() : TEXT("F6")); })
							.Font(S.FontBadge)
							.ColorAndOpacity(S.TextSecondary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(&S.ModifiedPillBrush)
						.Padding(FMargin(7.f, 1.f))
						.Visibility_Lambda([this]() { return Model.GetModifiedCount() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(STextBlock)
							.Text(TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetHeaderTitleBadgeText)))
							.Font(S.FontBadge)
							.ColorAndOpacity(S.AccentGoldBright)
						]
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					GhostOpacityButton,
					FText::FromString(TEXT("半透明")),
					bGhostTranslucentMode ? &S.PillButtonActiveStyle : &S.PillButtonStyle,
					TAttribute<FSlateColor>::CreateLambda([this]() { return bGhostTranslucentMode ? FSlateColor(Style->AccentTealBright) : FSlateColor(Style->TextSecondary); }),
					TEXT("降低面板不透明度，方便透视观察角色与镜头构图"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleToggleGhostOpacityClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					LockInputButton,
					TAttribute<FText>::CreateLambda([this]() { return FText::FromString(bLockGameplayInput ? TEXT("输入已锁") : TEXT("可操作角色")); }),
					bLockGameplayInput ? &S.PillButtonGoldActiveStyle : &S.PillButtonStyle,
					TAttribute<FSlateColor>::CreateLambda([this]() { return bLockGameplayInput ? FSlateColor(Style->AccentGoldBright) : FSlateColor(Style->TextSecondary); }),
					TEXT("默认关闭：可一边移动/中键锁定一边拖滑块；开启后锁死角色移动与镜头旋转"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleToggleLockInputClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					UnusedTempButton,
					TAttribute<FText>::CreateLambda([this]() { return FText::FromString(bCollapsedToMiniBar ? TEXT("展开") : TEXT("收起")); }),
					&S.PillButtonStyle,
					FSlateColor(S.TextSecondary),
					TEXT("折叠为迷你标题栏，不丢失当前筛选与已改记录"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleToggleCollapseClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&S.CloseButtonStyle)
				.ContentPadding(FMargin(8.f, 3.f))
				.ToolTipText(FText::FromString(TEXT("关闭调优面板并切回游戏视角")))
				.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleCloseClicked))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("×")))
					.Font(S.FontTier)
					.ColorAndOpacity(S.TextPrimary)
				]
			]
		];

	// 顶部筛选与搜索工具条
	TSharedRef<SWidget> UtilityToolbar =
		SNew(SBorder)
		.BorderImage(&S.ToolbarBrush)
		.Padding(FMargin(12.f, 8.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SAssignNew(BackNavButtonContainer, SBox)
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SButton)
					.ButtonStyle(&S.LinkJumpButtonStyle)
					.ContentPadding(FMargin(8.f, 4.f))
					.ToolTipText(FText::FromString(TEXT("返回上一个检视对象")))
					.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleNavigateBackClicked))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("← 返回")))
						.Font(S.FontCaption)
						.ColorAndOpacity(S.AccentTealBright)
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.BorderImage(&S.SearchWellBrush)
				.Padding(FMargin(8.f, 3.5f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("⌕")))
						.Font(S.FontLabel)
						.ColorAndOpacity(S.TextMuted)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SAssignNew(SearchTextBox, SEditableTextBox)
						.Style(&S.SearchBoxStyle)
						.HintText(FText::FromString(TEXT("搜索中文名 / 代码名 / 数值 / 镜头 / 移速（如 攻击、血量、arm、pitch）...")))
						.OnTextChanged_Lambda([this](const FText& NewText)
						{
							SearchFilter = NewText.ToString();
							RebuildInspector();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&S.DropdownItemStyle)
						.ContentPadding(FMargin(4.f, 0.f))
						.Visibility_Lambda([this]() { return SearchFilter.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
						.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleClearSearchClicked))
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("×")))
							.Font(S.FontCaption)
							.ColorAndOpacity(S.TextSecondary)
						]
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					OnlyModifiedButton,
					TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetModifiedCountBadgeText)),
					bOnlyShowModified ? &S.PillButtonGoldActiveStyle : &S.PillButtonStyle,
					TAttribute<FSlateColor>::CreateLambda([this]() { return bOnlyShowModified ? FSlateColor(Style->AccentGoldBright) : FSlateColor(Style->TextSecondary); }),
					TEXT("只筛选当前已经修改过的参数"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleToggleOnlyModifiedClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					AllEngineButton,
					FText::FromString(TEXT("完整引擎参数")),
					bIncludeAllEngineProperties ? &S.PillButtonActiveStyle : &S.PillButtonStyle,
					TAttribute<FSlateColor>::CreateLambda([this]() { return bIncludeAllEngineProperties ? FSlateColor(Style->AccentTealBright) : FSlateColor(Style->TextSecondary); }),
					TEXT("默认只显示「核心自研 + GAS 数值 + 引擎精选核心项」；开启后在底部追加官方组件全部冷门进阶参数与 [Legacy] 字段"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleToggleAllEngineClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
			[
				MakeHeaderActionPill(
					UnusedTempButton,
					FText::FromString(TEXT("↻ 刷新")),
					&S.PillButtonStyle,
					FSlateColor(S.TextSecondary),
					TEXT("重新扫描当前玩家组件、GAS 数值、关联资产与场景新生成的敌人/Boss"),
					FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleRefreshClicked))
			]
		];

	// 上下文震动实时试播条（检测到 CameraFeedbackComp 且处于镜头相关视图时显示）
	auto MakeShakeBtn = [&](const TCHAR* Label, ECombatCameraFeedback Feedback) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&S.ShakePreviewButtonStyle)
			.ContentPadding(FMargin(9.f, 2.5f))
			.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandlePreviewShakeClicked, Feedback))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(S.FontCaption)
				.ColorAndOpacity(S.AccentGoldBright)
			];
	};

	TSharedRef<SWidget> QuickRibbon =
		SAssignNew(QuickPreviewRibbon, SBorder)
		.BorderImage(&S.QuickRibbonBrush)
		.Padding(FMargin(14.f, 6.f))
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("⚡ 战斗震动实时试播")))
				.Font(S.FontBadge)
				.ColorAndOpacity(S.AccentGold)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
			[
				MakeShakeBtn(TEXT("轻击命中"), ECombatCameraFeedback::LightHit)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
			[
				MakeShakeBtn(TEXT("重击命中"), ECombatCameraFeedback::HeavyHit)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
			[
				MakeShakeBtn(TEXT("弹反成功"), ECombatCameraFeedback::ParrySuccess)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				MakeShakeBtn(TEXT("玩家受击"), ECombatCameraFeedback::PlayerHurt)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&S.PillButtonStyle)
				.ContentPadding(FMargin(8.f, 2.5f))
				.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleStopShakeClicked))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("停止")))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextSecondary)
				]
			]
		];

	// 中部双栏主体（左：对象分组侧边栏，右：三段式卡片属性检视区）
	TSharedRef<SWidget> SplitWorkspace =
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(226.f)
			[
				SNew(SBorder)
				.BorderImage(&S.SidebarBrush)
				.Padding(FMargin(7.f, 8.f, 7.f, 8.f))
				[
					SNew(SScrollBox)
					.ScrollBarStyle(&S.ScrollBarStyle)
					.ScrollBarThickness(FVector2D(5.f, 5.f))
					+ SScrollBox::Slot()
					[
						SAssignNew(SidebarListBox, SVerticalBox)
					]
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(1.f)
			[
				SNew(SBorder).BorderImage(&S.DividerBrush)
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SAssignNew(InspectorScrollBox, SScrollBox)
			.ScrollBarStyle(&S.ScrollBarStyle)
			.ScrollBarThickness(FVector2D(5.f, 5.f))
			+ SScrollBox::Slot().Padding(FMargin(12.f, 10.f, 12.f, 14.f))
			[
				SAssignNew(InspectorListBox, SVerticalBox)
			]
		];

	// 底部状态与持久化操作条
	TSharedRef<SWidget> FooterBar =
		SNew(SBorder)
		.BorderImage(&S.FooterBrush)
		.Padding(FMargin(14.f, 8.f, 6.f, 8.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(STextBlock)
				.Text(TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetFooterStatusText)))
				.Font(S.FontCaption)
				.ColorAndOpacity(TAttribute<FSlateColor>::Create(TAttribute<FSlateColor>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetFooterStatusColor)))
				.AutoWrapText(false)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&S.DangerGhostButtonStyle)
				.ContentPadding(FMargin(9.f, 4.f))
				.ToolTipText(FText::FromString(TEXT("将所有本次修改过的参数一键还原为初始值")))
				.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleResetAllClicked))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("恢复全部")))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextPrimary)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&S.PillButtonStyle)
				.ContentPadding(FMargin(9.f, 4.f))
				.ToolTipText(FText::FromString(TEXT("把所有改动项的“旧值 → 新值”清单复制到剪贴板并输出到日志")))
				.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleCopyDiffClicked))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("复制清单")))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextPrimary)
				]
			]
#if WITH_EDITOR
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&S.PrimaryGoldButtonStyle)
				.ContentPadding(FMargin(10.f, 4.f))
				.ToolTipText(FText::FromString(TEXT("把本次 PIE 调好的参数（含玩家/敌人 GAS 默认值）同步写回蓝图 CDO / DataAsset 并标脏，退出 PIE 后 Ctrl+S 即可永久保存")))
				.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleSyncToArchetypesClicked))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("同步到资产")))
					.Font(S.FontBadge)
					.ColorAndOpacity(S.AccentGoldBright)
				]
			]
#endif
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
			[
				SNew(SRuntimeTunerDragHandle)
				.CursorType(EMouseCursor::ResizeSouthEast)
				.OnDragDelta(SRuntimeTunerDragHandle::FOnDragDelta::CreateUObject(this, &URuntimePropertyTunerWidget::ApplyWindowResizeDelta))
				[
					SNew(SBox).Padding(FMargin(4.f, 2.f, 2.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("◢")))
						.Font(S.FontCaption)
						.ColorAndOpacity(S.TextMuted)
						.ToolTipText(FText::FromString(TEXT("按住拖动调整面板大小")))
					]
				]
			]
		];

	// 顶部三色流光细条（鎏金 · 翠绿 · 月雾青，呼应三段式参数分层）
	TSharedRef<SWidget> TopShimmerAccent =
		SNew(SBox).HeightOverride(2.f).Padding(FMargin(10.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.36f)
			[
				SNew(SBorder).BorderImage(&S.GoldBarBrush)
			]
			+ SHorizontalBox::Slot().FillWidth(0.28f)
			[
				SNew(SBorder).BorderImage(&S.RoseBarBrush)
			]
			+ SHorizontalBox::Slot().FillWidth(0.36f)
			[
				SNew(SBorder).BorderImage(&S.TealBarBrush)
			]
		];

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(TAttribute<FMargin>::Create(TAttribute<FMargin>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetWindowSlotPadding)))
		[
			SAssignNew(RootWindowBox, SBox)
			.WidthOverride(TAttribute<FOptionalSize>::Create(TAttribute<FOptionalSize>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetWindowWidthOverride)))
			.HeightOverride(TAttribute<FOptionalSize>::Create(TAttribute<FOptionalSize>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetWindowHeightOverride)))
			[
				SNew(SBorder)
				.BorderImage(&S.OuterShadowBrush)
				.Padding(FMargin(4.f, 4.f, 6.f, 7.f))
				.ColorAndOpacity(TAttribute<FLinearColor>::Create(TAttribute<FLinearColor>::FGetter::CreateUObject(this, &URuntimePropertyTunerWidget::GetShellTintColor)))
				[
					SAssignNew(BackdropBlur, SBackgroundBlur)
					.BlurStrength(7.0f)
					.CornerRadius(FVector4(12.f, 12.f, 12.f, 12.f))
					.Padding(0.f)
					[
						SNew(SBorder)
						.BorderImage(&S.ShellBrush)
						.Padding(0.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								TopShimmerAccent
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								TitleBar
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SAssignNew(MainBodyContainer, SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(&S.DividerBrush)]
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									UtilityToolbar
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									QuickRibbon
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(&S.DividerBrush)]
								]
								+ SVerticalBox::Slot().FillHeight(1.0f)
								[
									SplitWorkspace
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(&S.DividerBrush)]
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									FooterBar
								]
							]
						]
					]
				]
			]
		];
}

void URuntimePropertyTunerWidget::RefreshAllTargets()
{
	APlayerController* PC = GetOwningPlayer();
	Targets = Model.CollectTargets(PC);

	const FString PreviousId = ActiveTarget.TargetId;
	bool bMatched = false;
	for (const FRuntimeTunerTargetEntry& Candidate : Targets)
	{
		if (Candidate.TargetId == PreviousId)
		{
			ActiveTarget = Candidate;
			bMatched = true;
			break;
		}
	}
	if (!bMatched && !Targets.IsEmpty())
	{
		ActiveTarget = Targets[0];
		NavigationHistory.Reset();
	}

	RebuildSidebar();
	RebuildInspector();
	UpdateQuickPreviewVisibility();
}

void URuntimePropertyTunerWidget::RebuildSidebar()
{
	if (!SidebarListBox.IsValid() || !Style)
	{
		return;
	}
	const FRuntimePropertyTunerStyle& S = *Style;
	SidebarListBox->ClearChildren();

	FString CurrentGroup;
	for (const FRuntimeTunerTargetEntry& Target : Targets)
	{
		if (Target.GroupName != CurrentGroup)
		{
			const bool bFirstGroup = CurrentGroup.IsEmpty();
			CurrentGroup = Target.GroupName;
			SidebarListBox->AddSlot().AutoHeight().Padding(FMargin(6.f, bFirstGroup ? 2.f : 12.f, 6.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(CurrentGroup))
					.Font(S.FontGroup)
					.ColorAndOpacity(S.TextMuted)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(1.f)
					[
						SNew(SBorder).BorderImage(&S.DividerBrush)
					]
				]
			];
		}

		const bool bIsSelected = (ActiveTarget.TargetId == Target.TargetId);
		const FString TargetIdCopy = Target.TargetId;
		const FLinearColor BadgeColor = BadgeAccentColor(Target.BadgeText);

		SidebarListBox->AddSlot().AutoHeight().Padding(FMargin(2.f, 1.5f))
		[
			SNew(SButton)
			.ButtonStyle(bIsSelected ? &S.SidebarItemSelectedStyle : &S.SidebarItemNormalStyle)
			.ContentPadding(FMargin(6.f, 5.5f, 8.f, 5.5f))
			.OnClicked_Lambda([this, TargetIdCopy]()
			{
				SelectTargetById(TargetIdCopy, true);
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 1.f, 6.f, 1.f)
				[
					SNew(SBox).WidthOverride(3.f)
					[
						SNew(SBorder)
						.BorderImage(&S.GoldBarBrush)
						.Visibility(bIsSelected ? EVisibility::Visible : EVisibility::Hidden)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
				[
					SNew(SBox).MinDesiredWidth(32.f)
					[
						SNew(SBorder)
						.BorderImage(&S.BadgeChipBrush)
						.Padding(FMargin(5.f, 2.f))
						.HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Target.BadgeText.IsEmpty() ? TEXT("·") : Target.BadgeText))
							.Font(S.FontBadge)
							.ColorAndOpacity(BadgeColor)
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Target.DisplayName))
						.Font(bIsSelected ? S.FontSection : S.FontLabel)
						.ColorAndOpacity(bIsSelected ? S.AccentGoldBright : S.TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Target.Subtitle))
						.Font(S.FontCaption)
						.ColorAndOpacity(bIsSelected ? S.TextSecondary : S.TextMuted)
					]
				]
			]
		];
	}
}

bool URuntimePropertyTunerWidget::IsTierCollapsed(ERuntimeTunerPropertyTier Tier, bool bHasHigherPriorityContent) const
{
	// 搜索或“仅看已改”模式下强制展开，确保匹配项立刻可见
	if (!SearchFilter.TrimStartAndEnd().IsEmpty() || bOnlyShowModified)
	{
		return false;
	}

	const FString Key = FString::Printf(TEXT("%s::Tier_%d"), *ActiveTarget.TargetId, static_cast<int32>(Tier));
	if (const bool* OverridePtr = TierCollapseOverrides.Find(Key))
	{
		return *OverridePtr;
	}

	// 核心自研参数区 & GAS 战斗数值区永远默认展开
	if (Tier == ERuntimeTunerPropertyTier::ProjectCustom || Tier == ERuntimeTunerPropertyTier::CombatStats)
	{
		return false;
	}

	// 引擎基座核心区：在“摄像机全集”和单基座组件页默认展开；在已包含大量自研+战斗数值的复合战斗页默认折叠，一键展开
	if (Tier == ERuntimeTunerPropertyTier::EngineCore)
	{
		return bHasHigherPriorityContent && ActiveTarget.TargetId != TEXT("Preset::CameraAll");
	}

	// 引擎进阶区由用户手动点击「完整引擎参数」后展开，默认不折叠
	return false;
}

bool URuntimePropertyTunerWidget::IsCategoryCollapsed(const FString& CollapseKey) const
{
	if (!SearchFilter.TrimStartAndEnd().IsEmpty() || bOnlyShowModified)
	{
		return false;
	}
	return CollapsedCategoryKeys.Contains(CollapseKey);
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::BuildInspectorOverviewBar(
	int32 ProjectCount,
	int32 CombatStatCount,
	int32 EngineCoreCount,
	int32 EngineExtendedCount) const
{
	const FRuntimePropertyTunerStyle& S = *Style;

	TSharedRef<SHorizontalBox> PillsRow = SNew(SHorizontalBox);
	auto AddPill = [&](const FSlateBrush* Brush, const FLinearColor& TextColor, const FString& Text)
	{
		PillsRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(Brush)
			.Padding(FMargin(7.f, 2.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text))
				.Font(S.FontBadge)
				.ColorAndOpacity(TextColor)
			]
		];
	};

	if (ProjectCount > 0)
	{
		AddPill(&S.GoldPillBrush, S.AccentGoldBright, FString::Printf(TEXT("✦ 自研 %d"), ProjectCount));
	}
	if (CombatStatCount > 0)
	{
		AddPill(&S.MintPillBrush, S.AccentVitalMint, FString::Printf(TEXT("♥ 数值 %d"), CombatStatCount));
	}
	if (EngineCoreCount > 0)
	{
		AddPill(&S.TealPillBrush, S.AccentTealBright, FString::Printf(TEXT("⚙ 基座 %d"), EngineCoreCount));
	}
	if (EngineExtendedCount > 0)
	{
		AddPill(&S.CountPillBrush, S.TextSecondary, FString::Printf(TEXT("+ 进阶 %d"), EngineExtendedCount));
	}

	return SNew(SBorder)
		.BorderImage(&S.OverviewBarBrush)
		.Padding(FMargin(11.f, 7.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(ActiveTarget.DisplayName.IsEmpty() ? TEXT("当前对象") : ActiveTarget.DisplayName))
					.Font(S.FontTier)
					.ColorAndOpacity(S.TextPrimary)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(ActiveTarget.Subtitle))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextMuted)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				PillsRow
			]
		];
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::BuildCombatQuickActionStrip(AActor* TargetActor)
{
	const FRuntimePropertyTunerStyle& S = *Style;
	TWeakObjectPtr<AActor> WeakActor = TargetActor;
	const FString ActorLabel = FRuntimePropertyTunerModel::GetFriendlyObjectLabel(TargetActor);

	auto MakeQuickBtn = [&](
		const TCHAR* Label,
		const TCHAR* Tip,
		const FButtonStyle* BtnStyle,
		const FLinearColor& TextColor,
		ERuntimeTunerCombatQuickAction Action) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(BtnStyle)
			.ContentPadding(FMargin(9.f, 3.5f))
			.ToolTipText(FText::FromString(Tip))
			.OnClicked(FOnClicked::CreateUObject(this, &URuntimePropertyTunerWidget::HandleCombatQuickActionClicked, WeakActor, Action))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(S.FontBadge)
				.ColorAndOpacity(TextColor)
			];
	};

	TSharedRef<SWrapBox> ActionsWrap = SNew(SWrapBox)
		.UseAllottedSize(true)
		.InnerSlotPadding(FVector2D(6.f, 5.f));

	ActionsWrap->AddSlot()
	[
		MakeQuickBtn(TEXT("♥ 满血满耐"), TEXT("立即将生命、耐力、架势全部回满并刷新 HUD"), &S.QuickMintButtonStyle, S.AccentVitalMint, ERuntimeTunerCombatQuickAction::RestoreAllVitals)
	];
	ActionsWrap->AddSlot()
	[
		MakeQuickBtn(TEXT("⚡ 一键破架势"), TEXT("立即将架势归零并激活 State.Status.Executable，方便直接测试处决"), &S.QuickGoldButtonStyle, S.AccentGoldBright, ERuntimeTunerCombatQuickAction::BreakPosture)
	];
	ActionsWrap->AddSlot()
	[
		MakeQuickBtn(TEXT("½ 半血转阶段"), TEXT("立即将生命设为最大值的 50%，方便测试 Boss 二阶段切换"), &S.QuickTealButtonStyle, S.AccentTealBright, ERuntimeTunerCombatQuickAction::SetHalfHealth)
	];
	ActionsWrap->AddSlot()
	[
		MakeQuickBtn(TEXT("☠ 1 HP 残血"), TEXT("立即将生命设为 1，方便测试致死一击与死亡流程"), &S.DangerGhostButtonStyle, S.AccentVitalRose, ERuntimeTunerCombatQuickAction::SetOneHealth)
	];
	ActionsWrap->AddSlot()
	[
		MakeQuickBtn(TEXT("↺ 恢复满架势"), TEXT("将架势值回满并清除可处决状态"), &S.PillButtonStyle, S.TextSecondary, ERuntimeTunerCombatQuickAction::ResetPostureFull)
	];

	return SNew(SBorder)
		.BorderImage(&S.CombatActionDeckBrush)
		.Padding(FMargin(10.f, 7.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("⚔ 战斗快捷测试")))
					.Font(S.FontBadge)
					.ColorAndOpacity(S.AccentVitalRose)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(&S.BadgeChipBrush)
					.Padding(FMargin(6.f, 1.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(ActorLabel))
						.Font(S.FontCaption)
						.ColorAndOpacity(S.TextSecondary)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				ActionsWrap
			]
		];
}

void URuntimePropertyTunerWidget::AppendTierSection(
	ERuntimeTunerPropertyTier Tier,
	const TArray<FRuntimeTunerPropertyEntry>& TierEntries,
	bool bHasHigherPriorityContent)
{
	if (TierEntries.IsEmpty() || !InspectorListBox.IsValid() || !Style)
	{
		return;
	}

	const FRuntimePropertyTunerStyle& S = *Style;
	const bool bTierCollapsed = IsTierCollapsed(Tier, bHasHigherPriorityContent);
	const FString TierToggleKey = FString::Printf(TEXT("%s::Tier_%d"), *ActiveTarget.TargetId, static_cast<int32>(Tier));

	const FSlateBrush* TierHeaderBrush = &S.TierCustomHeaderBrush;
	const FSlateBrush* TierRailBrush = &S.GoldBarBrush;
	const FSlateBrush* TierCardBrush = &S.CategoryCardBrush;
	FLinearColor TierTitleColor = S.AccentGoldBright;
	FLinearColor CategoryHeadingColor = S.AccentGold;
	FString TierIcon = TEXT("✦");
	FString TierTitle = TEXT("核心自研参数");
	FString TierSubtitle = TEXT("项目 C++ / 蓝图自定义参数 · 默认展开");

	switch (Tier)
	{
	case ERuntimeTunerPropertyTier::ProjectCustom:
		break;
	case ERuntimeTunerPropertyTier::CombatStats:
		TierHeaderBrush = &S.TierStatsHeaderBrush;
		TierRailBrush = &S.RoseBarBrush;
		TierCardBrush = &S.StatsCardBrush;
		TierTitleColor = S.AccentVitalRose;
		CategoryHeadingColor = S.AccentVitalMint;
		TierIcon = TEXT("♥");
		TierTitle = TEXT("战斗数值区（GAS）");
		TierSubtitle = TEXT("实时修改基础值并同步 HUD / 伤害结算 · 支持回写蓝图");
		break;
	case ERuntimeTunerPropertyTier::EngineCore:
		TierHeaderBrush = &S.TierEngineHeaderBrush;
		TierRailBrush = &S.TealBarBrush;
		TierCardBrush = &S.EngineCardBrush;
		TierTitleColor = S.AccentTealBright;
		CategoryHeadingColor = S.AccentTeal;
		TierIcon = TEXT("⚙");
		TierTitle = TEXT("引擎基座核心参数");
		TierSubtitle = TEXT("官方组件精选常用项 · 按功能分组可折叠");
		break;
	case ERuntimeTunerPropertyTier::EngineExtended:
		TierHeaderBrush = &S.TierExtendedHeaderBrush;
		TierRailBrush = &S.MutedBarBrush;
		TierCardBrush = &S.EngineCardBrush;
		TierTitleColor = S.TextSecondary;
		CategoryHeadingColor = S.TextSecondary;
		TierIcon = TEXT("⚙");
		TierTitle = TEXT("引擎基座进阶与继承参数");
		TierSubtitle = TEXT("官方组件完整底层属性与 [Legacy] 字段");
		break;
	}

	// 层级总标题头（含颜色强调条、角色说明、计数徽标、一键展开/收起按钮）
	InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 6.f))
	[
		SNew(SBorder)
		.BorderImage(TierHeaderBrush)
		.Padding(FMargin(10.f, 7.f, 8.f, 7.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 1.f, 8.f, 1.f)
			[
				SNew(SBox).WidthOverride(3.f)
				[
					SNew(SBorder).BorderImage(TierRailBrush)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TierIcon))
						.Font(S.FontTier)
						.ColorAndOpacity(TierTitleColor)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TierTitle))
						.Font(S.FontTier)
						.ColorAndOpacity(TierTitleColor)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TierSubtitle))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextMuted)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 6.f, 0.f)
			[
				SNew(SBorder)
				.BorderImage(&S.CountPillBrush)
				.Padding(FMargin(7.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%d 项"), TierEntries.Num())))
					.Font(S.FontBadge)
					.ColorAndOpacity(S.TextSecondary)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&S.TierToggleButtonStyle)
				.ContentPadding(FMargin(8.f, 3.f))
				.OnClicked_Lambda([this, TierToggleKey, bTierCollapsed]()
				{
					TierCollapseOverrides.Add(TierToggleKey, !bTierCollapsed);
					RebuildInspector();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(bTierCollapsed ? TEXT("▸ 展开本区") : TEXT("▾ 收起本区")))
					.Font(S.FontCaption)
					.ColorAndOpacity(TierTitleColor)
				]
			]
		]
	];

	if (bTierCollapsed)
	{
		return;
	}

	// 若为 GAS 战斗数值区，先挂载对应战斗角色的一键快捷测试栏
	if (Tier == ERuntimeTunerPropertyTier::CombatStats)
	{
		for (const TWeakObjectPtr<AActor>& WeakActor : ActiveTarget.CombatQuickActionActors)
		{
			if (AActor* CombatActor = WeakActor.Get())
			{
				InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					BuildCombatQuickActionStrip(CombatActor)
				];
			}
		}
	}

	// 按 (ObjectDisplayName, Category) 有序聚合为分组卡片
	struct FCategoryBucket
	{
		FString ObjectDisplayName;
		FString ObjectClassName;
		FString CategoryName;
		FString CollapseKey;
		TArray<FRuntimeTunerPropertyEntry> Entries;
	};

	TArray<FCategoryBucket> Buckets;
	TMap<FString, int32> BucketIndexMap;
	TSet<FString> DistinctObjectsInTier;

	for (const FRuntimeTunerPropertyEntry& Entry : TierEntries)
	{
		DistinctObjectsInTier.Add(Entry.ObjectDisplayName);
		const FString BucketKey = FString::Printf(TEXT("%s||%s"), *Entry.ObjectDisplayName, *Entry.Category);
		if (int32* ExistingIdx = BucketIndexMap.Find(BucketKey))
		{
			Buckets[*ExistingIdx].Entries.Add(Entry);
		}
		else
		{
			FCategoryBucket NewBucket;
			NewBucket.ObjectDisplayName = Entry.ObjectDisplayName;
			NewBucket.ObjectClassName = Entry.ObjectClassName;
			NewBucket.CategoryName = Entry.Category.IsEmpty() ? TEXT("常规") : Entry.Category;
			NewBucket.CollapseKey = FString::Printf(TEXT("%s::T%d::%s"), *ActiveTarget.TargetId, static_cast<int32>(Tier), *BucketKey);
			NewBucket.Entries.Add(Entry);
			const int32 NewIdx = Buckets.Add(MoveTemp(NewBucket));
			BucketIndexMap.Add(BucketKey, NewIdx);
		}
	}

	// 仅当本层级内包含多个来源对象时渲染对象小横幅，单对象不重复占空间
	const bool bShowObjectSubBanners = DistinctObjectsInTier.Num() > 1;
	FString LastRenderedObject;

	for (const FCategoryBucket& Bucket : Buckets)
	{
		if (bShowObjectSubBanners && Bucket.ObjectDisplayName != LastRenderedObject)
		{
			const bool bFirstBanner = LastRenderedObject.IsEmpty();
			LastRenderedObject = Bucket.ObjectDisplayName;
			InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, bFirstBanner ? 0.f : 6.f, 0.f, 5.f))
			[
				SNew(SBorder)
				.BorderImage(&S.ObjectBannerBrush)
				.Padding(FMargin(10.f, 4.5f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("◆")))
						.Font(S.FontCaption)
						.ColorAndOpacity(CategoryHeadingColor)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Bucket.ObjectDisplayName))
						.Font(S.FontSection)
						.ColorAndOpacity(S.TextPrimary)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(&S.CountPillBrush)
						.Padding(FMargin(6.f, 1.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(Bucket.ObjectClassName))
							.Font(S.FontCaption)
							.ColorAndOpacity(S.TextMuted)
						]
					]
				]
			];
		}

		const bool bIsCollapsed = IsCategoryCollapsed(Bucket.CollapseKey);
		const FString CollapseKeyCopy = Bucket.CollapseKey;

		TSharedRef<SVerticalBox> CardContent = SNew(SVerticalBox);
		CardContent->AddSlot().AutoHeight()
		[
			SNew(SButton)
			.ButtonStyle(&S.CategoryHeaderButtonStyle)
			.ContentPadding(FMargin(10.f, 6.f))
			.OnClicked_Lambda([this, CollapseKeyCopy]()
			{
				if (CollapsedCategoryKeys.Contains(CollapseKeyCopy))
				{
					CollapsedCategoryKeys.Remove(CollapseKeyCopy);
				}
				else
				{
					CollapsedCategoryKeys.Add(CollapseKeyCopy);
				}
				RebuildInspector();
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(bIsCollapsed ? TEXT("▸") : TEXT("▾")))
					.Font(S.FontCaption)
					.ColorAndOpacity(CategoryHeadingColor)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Bucket.CategoryName))
					.Font(S.FontSection)
					.ColorAndOpacity(CategoryHeadingColor)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(&S.CountPillBrush)
					.Padding(FMargin(6.f, 1.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%d 项"), Bucket.Entries.Num())))
						.Font(S.FontCaption)
						.ColorAndOpacity(S.TextMuted)
					]
				]
			]
		];

		if (!bIsCollapsed)
		{
			CardContent->AddSlot().AutoHeight()
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SBorder).BorderImage(&S.DividerBrush)
				]
			];

			TSharedRef<SVerticalBox> RowsBox = SNew(SVerticalBox);
			for (int32 RowIdx = 0; RowIdx < Bucket.Entries.Num(); ++RowIdx)
			{
				RowsBox->AddSlot().AutoHeight().Padding(FMargin(5.f, RowIdx == 0 ? 5.f : 2.5f, 5.f, RowIdx == Bucket.Entries.Num() - 1 ? 5.f : 1.5f))
				[
					BuildPropertyRow(Bucket.Entries[RowIdx], RowIdx)
				];
			}
			CardContent->AddSlot().AutoHeight()
			[
				RowsBox
			];
		}

		InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 7.f))
		[
			SNew(SBorder)
			.BorderImage(TierCardBrush)
			.Padding(0.f)
			[
				CardContent
			]
		];
	}
}

void URuntimePropertyTunerWidget::RebuildInspector()
{
	if (!InspectorListBox.IsValid() || !Style)
	{
		return;
	}
	const FRuntimePropertyTunerStyle& S = *Style;
	InspectorListBox->ClearChildren();

	if (BackNavButtonContainer.IsValid())
	{
		BackNavButtonContainer->SetVisibility(NavigationHistory.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
	}

	const TArray<FRuntimeTunerPropertyEntry> AllProps = Model.CollectProperties(ActiveTarget, bIncludeAllEngineProperties);

	// 按 4 层严格拆分并过滤搜索词与“仅看已改”
	TArray<FRuntimeTunerPropertyEntry> ProjectEntries;
	TArray<FRuntimeTunerPropertyEntry> CombatStatEntries;
	TArray<FRuntimeTunerPropertyEntry> EngineCoreEntries;
	TArray<FRuntimeTunerPropertyEntry> EngineExtendedEntries;

	for (const FRuntimeTunerPropertyEntry& Entry : AllProps)
	{
		if (bOnlyShowModified && !Model.IsModified(Entry.UniqueKey))
		{
			continue;
		}
		if (!FRuntimePropertyTunerModel::MatchesSearchFilter(Entry, SearchFilter))
		{
			continue;
		}
		switch (Entry.Tier)
		{
		case ERuntimeTunerPropertyTier::ProjectCustom:
			ProjectEntries.Add(Entry);
			break;
		case ERuntimeTunerPropertyTier::CombatStats:
			CombatStatEntries.Add(Entry);
			break;
		case ERuntimeTunerPropertyTier::EngineCore:
			EngineCoreEntries.Add(Entry);
			break;
		case ERuntimeTunerPropertyTier::EngineExtended:
			EngineExtendedEntries.Add(Entry);
			break;
		}
	}

	const int32 TotalVisible = ProjectEntries.Num() + CombatStatEntries.Num() + EngineCoreEntries.Num() + EngineExtendedEntries.Num();

	// 顶部对象摘要与三段式数量统计条
	InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
	[
		BuildInspectorOverviewBar(
			ProjectEntries.Num(),
			CombatStatEntries.Num(),
			EngineCoreEntries.Num(),
			EngineExtendedEntries.Num())
	];

	if (TotalVisible == 0)
	{
		InspectorListBox->AddSlot().AutoHeight().Padding(FMargin(8.f, 24.f))
		[
			SNew(SBorder)
			.BorderImage(&S.CategoryCardBrush)
			.Padding(FMargin(16.f, 22.f))
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(bOnlyShowModified
					? TEXT("当前对象暂无已修改的参数")
					: (SearchFilter.IsEmpty()
						? TEXT("当前对象没有默认核心参数（可尝试点击右上角「完整引擎参数」展开全部底层属性）")
						: TEXT("未找到匹配该关键词的参数"))))
				.Font(S.FontLabel)
				.ColorAndOpacity(S.TextSecondary)
			]
		];
		return;
	}

	// 严格按三段式顺序渲染：核心自研参数区（默认展开）→ 战斗数值区（GAS）→ 引擎基座核心参数（分组可折叠）→ 可选引擎进阶区
	const bool bHasHigherPriorityContent = !ProjectEntries.IsEmpty() || !CombatStatEntries.IsEmpty();

	AppendTierSection(ERuntimeTunerPropertyTier::ProjectCustom, ProjectEntries, false);
	AppendTierSection(ERuntimeTunerPropertyTier::CombatStats, CombatStatEntries, false);
	AppendTierSection(ERuntimeTunerPropertyTier::EngineCore, EngineCoreEntries, bHasHigherPriorityContent);
	AppendTierSection(ERuntimeTunerPropertyTier::EngineExtended, EngineExtendedEntries, true);
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::BuildPropertyRow(const FRuntimeTunerPropertyEntry& Entry, int32 RowIndex)
{
	const FRuntimePropertyTunerStyle& S = *Style;
	const FString UniqueKey = Entry.UniqueKey;
	const bool bShowSecondaryCodeName = !Entry.DisplayName.Equals(Entry.PropertyPath, ESearchCase::IgnoreCase);

	const FString FullTooltip = FString::Printf(TEXT("[%s] %s\n%s.%s\n%s"),
		*FRuntimePropertyTunerModel::GetTierDisplayName(Entry.Tier),
		*Entry.DisplayName,
		*Entry.ObjectClassName,
		*Entry.PropertyPath,
		*Entry.Tooltip);

	// 名称列（若是 GAS 战斗属性，前缀带专属色点便于一眼区分生命/耐力/架势/攻防）
	TSharedRef<SHorizontalBox> LabelTitleRow = SNew(SHorizontalBox);
	if (Entry.bIsGASAttribute)
	{
		const FLinearColor DotColor = GASStatAccentColor(Entry.PropertyPath);
		LabelTitleRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("●")))
			.Font(S.FontCaption)
			.ColorAndOpacity(DotColor)
		];
	}
	LabelTitleRow->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Entry.DisplayName))
		.Font(S.FontLabel)
		.ColorAndOpacity_Lambda([this, UniqueKey]()
		{
			return Model.IsModified(UniqueKey) ? FSlateColor(Style->AccentGoldBright) : FSlateColor(Style->TextPrimary);
		})
	];

	return SNew(SBorder)
		.BorderImage_Lambda([this, UniqueKey, RowIndex]() -> const FSlateBrush*
		{
			if (Model.IsModified(UniqueKey))
			{
				return &Style->RowModifiedBrush;
			}
			return (RowIndex % 2 == 0) ? &Style->RowEvenBrush : &Style->RowOddBrush;
		})
		.Padding(FMargin(8.f, 6.f, 7.f, 6.f))
		.ToolTipText(FText::FromString(FullTooltip))
		[
			SNew(SHorizontalBox)
			// 左侧已修改鎏金指示竖条
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 1.f, 8.f, 1.f)
			[
				SNew(SBox).WidthOverride(3.f)
				[
					SNew(SBorder)
					.BorderImage(&S.GoldBarBrush)
					.Visibility_Lambda([this, UniqueKey]()
					{
						return Model.IsModified(UniqueKey) ? EVisibility::Visible : EVisibility::Hidden;
					})
				]
			]
			// 名称列（统一 42% 宽：中文主标题 + 英文代码名副标签）
			+ SHorizontalBox::Slot().FillWidth(0.42f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					LabelTitleRow
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Entry.PropertyPath))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.TextMuted)
					.Visibility(bShowSecondaryCodeName ? EVisibility::Visible : EVisibility::Collapsed)
				]
			]
			// 值编辑控件列（统一 58% 宽，所有控件右边缘严格对齐）
			+ SHorizontalBox::Slot().FillWidth(0.58f).VAlign(VAlign_Center)
			[
				BuildValueEditor(Entry)
			]
			// 单项恢复按钮固定占位槽（保证所有行右侧对齐不跳动）
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(24.f).HeightOverride(24.f)
				[
					SNew(SButton)
					.ButtonStyle(&S.ResetIconButtonStyle)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ContentPadding(0.f)
					.ToolTipText(FText::FromString(TEXT("恢复此项初始值")))
					.Visibility_Lambda([this, UniqueKey]()
					{
						return Model.IsModified(UniqueKey) ? EVisibility::Visible : EVisibility::Hidden;
					})
					.OnClicked_Lambda([this, Entry]()
					{
						if (Model.ResetProperty(Entry))
						{
							SetStatusFeedback(FString::Printf(TEXT("已恢复「%s」的初始值"), *Entry.DisplayName), false);
							if (bOnlyShowModified)
							{
								RebuildInspector();
							}
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("↺")))
						.Font(S.FontValue)
						.ColorAndOpacity(S.AccentGoldBright)
					]
				]
			]
		];
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::BuildAxisSpinBox(
	const FString& AxisLabel,
	const FLinearColor& AxisColor,
	double Delta,
	TAttribute<double> ValueAttr,
	TFunction<void(double)> OnWrite)
{
	const FRuntimePropertyTunerStyle& S = *Style;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(AxisLabel))
			.Font(S.FontBadge)
			.ColorAndOpacity(AxisColor)
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(SSpinBox<double>)
			.Style(&S.SpinBoxStyle)
			.Font(S.FontValue)
			.Delta(Delta)
			.MaxFractionalDigits(2)
			.Value(ValueAttr)
			.OnValueChanged_Lambda([OnWrite](double NewVal)
			{
				OnWrite(NewVal);
			})
		];
}

TSharedRef<SWidget> URuntimePropertyTunerWidget::BuildValueEditor(const FRuntimeTunerPropertyEntry& Entry)
{
	const FRuntimePropertyTunerStyle& S = *Style;

	switch (Entry.Kind)
	{
	case ERuntimeTunerValueKind::Bool:
	{
		bool bInitialVal = false;
		Model.TryReadBool(Entry, bInitialVal);
		TSharedPtr<SButton> BoolBtn;
		TSharedRef<SWidget> BoolWidget = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(BoolBtn, SButton)
				.ButtonStyle(bInitialVal ? &S.BoolOnButtonStyle : &S.BoolOffButtonStyle)
				.ContentPadding(FMargin(11.f, 3.5f))
				[
					SNew(STextBlock)
					.Font(S.FontBadge)
					.Text_Lambda([this, Entry]()
					{
						bool bVal = false;
						Model.TryReadBool(Entry, bVal);
						return FText::FromString(bVal ? TEXT("● 已启用") : TEXT("○ 已关闭"));
					})
					.ColorAndOpacity_Lambda([this, Entry]()
					{
						bool bVal = false;
						Model.TryReadBool(Entry, bVal);
						return bVal ? FSlateColor(Style->AccentTealBright) : FSlateColor(Style->TextMuted);
					})
				]
			];
		TWeakPtr<SButton> WeakBoolBtn = BoolBtn;
		BoolBtn->SetOnClicked(FOnClicked::CreateLambda([this, Entry, WeakBoolBtn]()
		{
			bool bVal = false;
			if (Model.TryReadBool(Entry, bVal))
			{
				const bool bNext = !bVal;
				Model.TryWriteBool(Entry, bNext);
				if (TSharedPtr<SButton> Pinned = WeakBoolBtn.Pin(); Pinned.IsValid() && Style)
				{
					Pinned->SetButtonStyle(bNext ? &Style->BoolOnButtonStyle : &Style->BoolOffButtonStyle);
				}
			}
			return FReply::Handled();
		}));
		return BoolWidget;
	}

	case ERuntimeTunerValueKind::Float:
	{
		TOptional<double> MinClamp = Entry.bHasClampMin ? TOptional<double>(Entry.ClampMin) : TOptional<double>();
		TOptional<double> MaxClamp = Entry.bHasClampMax ? TOptional<double>(Entry.ClampMax) : TOptional<double>();
		TOptional<double> MinSlider = Entry.bHasUIMin ? TOptional<double>(Entry.UIMin) : TOptional<double>();
		TOptional<double> MaxSlider = Entry.bHasUIMax ? TOptional<double>(Entry.UIMax) : TOptional<double>();

		TSharedRef<SWidget> SpinWidget = SNew(SSpinBox<double>)
			.Style(&S.SpinBoxStyle)
			.Font(S.FontValue)
			.MinValue(MinClamp)
			.MaxValue(MaxClamp)
			.MinSliderValue(MinSlider)
			.MaxSliderValue(MaxSlider)
			.SupportDynamicSliderMinValue(!Entry.bHasClampMin)
			.SupportDynamicSliderMaxValue(!Entry.bHasClampMax)
			.Delta(Entry.RecommendedDelta)
			.MaxFractionalDigits(Entry.bIsGASAttribute ? 1 : 3)
			.Value_Lambda([this, Entry]()
			{
				double Val = 0.0;
				Model.TryReadFloat(Entry, Val);
				return Val;
			})
			.OnValueChanged_Lambda([this, Entry](double NewVal)
			{
				Model.TryWriteFloat(Entry, NewVal);
			});

		// GAS 属性若存在 Buff/装备导致的 CurrentValue != BaseValue 差异，在滑块右侧额外展示实时「实际值」胶囊
		if (Entry.bIsGASAttribute)
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SpinWidget
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
				[
					SNew(SBorder)
					.BorderImage(&S.LiveCurrentPillBrush)
					.Padding(FMargin(6.f, 2.f))
					.Visibility_Lambda([this, Entry]()
					{
						double Cur = 0.0;
						double Base = 0.0;
						if (Model.TryReadGASAttributeValues(Entry, Cur, Base) && FMath::Abs(Cur - Base) > 0.05)
						{
							return EVisibility::Visible;
						}
						return EVisibility::Collapsed;
					})
					.ToolTipText(FText::FromString(TEXT("装备或 Buff 叠加后的当前实时生效值（左侧滑块调节基础值）")))
					[
						SNew(STextBlock)
						.Font(S.FontCaption)
						.ColorAndOpacity(S.AccentVitalMint)
						.Text_Lambda([this, Entry]()
						{
							double Cur = 0.0;
							double Base = 0.0;
							Model.TryReadGASAttributeValues(Entry, Cur, Base);
							return FText::FromString(FString::Printf(TEXT("实 %.1f"), Cur));
						})
					]
				];
		}

		return SpinWidget;
	}

	case ERuntimeTunerValueKind::Int:
	{
		TOptional<int64> MinClamp = Entry.bHasClampMin ? TOptional<int64>(FMath::CeilToInt64(Entry.ClampMin)) : TOptional<int64>();
		TOptional<int64> MaxClamp = Entry.bHasClampMax ? TOptional<int64>(FMath::FloorToInt64(Entry.ClampMax)) : TOptional<int64>();

		return SNew(SSpinBox<int64>)
			.Style(&S.SpinBoxStyle)
			.Font(S.FontValue)
			.MinValue(MinClamp)
			.MaxValue(MaxClamp)
			.Delta(1)
			.Value_Lambda([this, Entry]()
			{
				int64 Val = 0;
				Model.TryReadInt(Entry, Val);
				return Val;
			})
			.OnValueChanged_Lambda([this, Entry](int64 NewVal)
			{
				Model.TryWriteInt(Entry, NewVal);
			});
	}

	case ERuntimeTunerValueKind::Enum:
	{
		return SNew(SComboButton)
			.ComboButtonStyle(&S.ComboButtonStyle)
			.ContentPadding(FMargin(9.f, 4.f))
			.HasDownArrow(false)
			.ButtonContent()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(S.FontValue)
					.ColorAndOpacity(S.TextPrimary)
					.Text_Lambda([this, Entry]()
					{
						int64 CurVal = 0;
						Model.TryReadEnumValue(Entry, CurVal);
						for (const TPair<int64, FString>& Opt : Model.GetEnumOptions(Entry))
						{
							if (Opt.Key == CurVal)
							{
								return FText::FromString(Opt.Value);
							}
						}
						return FText::FromString(FString::Printf(TEXT("%lld"), CurVal));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("▾")))
					.Font(S.FontCaption)
					.ColorAndOpacity(S.AccentGold)
				]
			]
			.OnGetMenuContent_Lambda([this, Entry]() -> TSharedRef<SWidget>
			{
				const FRuntimePropertyTunerStyle& St = *Style;
				int64 CurVal = 0;
				Model.TryReadEnumValue(Entry, CurVal);

				TSharedRef<SVerticalBox> MenuBox = SNew(SVerticalBox);
				for (const TPair<int64, FString>& Opt : Model.GetEnumOptions(Entry))
				{
					const bool bSelected = (Opt.Key == CurVal);
					const int64 OptVal = Opt.Key;
					MenuBox->AddSlot().AutoHeight().Padding(FMargin(2.f, 1.f))
					[
						SNew(SButton)
						.ButtonStyle(bSelected ? &St.DropdownItemSelectedStyle : &St.DropdownItemStyle)
						.ContentPadding(FMargin(10.f, 4.f))
						.OnClicked_Lambda([this, Entry, OptVal]()
						{
							Model.TryWriteEnumValue(Entry, OptVal);
							FSlateApplication::Get().DismissAllMenus();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(Opt.Value))
							.Font(St.FontValue)
							.ColorAndOpacity(bSelected ? St.AccentTealBright : St.TextPrimary)
						]
					];
				}
				return SNew(SBox).MaxDesiredHeight(240.f).MinDesiredWidth(160.f)
					[
						SNew(SScrollBox)
						.ScrollBarStyle(&St.ScrollBarStyle)
						+ SScrollBox::Slot()[MenuBox]
					];
			});
	}

	case ERuntimeTunerValueKind::Vector:
	{
		const double Step = FMath::Max(0.05, Entry.RecommendedDelta);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("X"), S.AxisRed, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FVector V = FVector::ZeroVector; Model.TryReadVector(Entry, V); return V.X; }),
					[this, Entry](double Val) { FVector V = FVector::ZeroVector; if (Model.TryReadVector(Entry, V)) { V.X = Val; Model.TryWriteVector(Entry, V); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("Y"), S.AxisGreen, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FVector V = FVector::ZeroVector; Model.TryReadVector(Entry, V); return V.Y; }),
					[this, Entry](double Val) { FVector V = FVector::ZeroVector; if (Model.TryReadVector(Entry, V)) { V.Y = Val; Model.TryWriteVector(Entry, V); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildAxisSpinBox(TEXT("Z"), S.AxisBlue, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FVector V = FVector::ZeroVector; Model.TryReadVector(Entry, V); return V.Z; }),
					[this, Entry](double Val) { FVector V = FVector::ZeroVector; if (Model.TryReadVector(Entry, V)) { V.Z = Val; Model.TryWriteVector(Entry, V); } })
			];
	}

	case ERuntimeTunerValueKind::Rotator:
	{
		const double Step = 0.5;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("P"), S.AxisGreen, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FRotator R = FRotator::ZeroRotator; Model.TryReadRotator(Entry, R); return R.Pitch; }),
					[this, Entry](double Val) { FRotator R = FRotator::ZeroRotator; if (Model.TryReadRotator(Entry, R)) { R.Pitch = Val; Model.TryWriteRotator(Entry, R); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("Y"), S.AxisBlue, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FRotator R = FRotator::ZeroRotator; Model.TryReadRotator(Entry, R); return R.Yaw; }),
					[this, Entry](double Val) { FRotator R = FRotator::ZeroRotator; if (Model.TryReadRotator(Entry, R)) { R.Yaw = Val; Model.TryWriteRotator(Entry, R); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildAxisSpinBox(TEXT("R"), S.AxisRed, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FRotator R = FRotator::ZeroRotator; Model.TryReadRotator(Entry, R); return R.Roll; }),
					[this, Entry](double Val) { FRotator R = FRotator::ZeroRotator; if (Model.TryReadRotator(Entry, R)) { R.Roll = Val; Model.TryWriteRotator(Entry, R); } })
			];
	}

	case ERuntimeTunerValueKind::Vector2D:
	{
		const double Step = FMath::Max(0.05, Entry.RecommendedDelta);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 5.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("X"), S.AxisRed, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FVector2D V = FVector2D::ZeroVector; Model.TryReadVector2D(Entry, V); return V.X; }),
					[this, Entry](double Val) { FVector2D V = FVector2D::ZeroVector; if (Model.TryReadVector2D(Entry, V)) { V.X = Val; Model.TryWriteVector2D(Entry, V); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildAxisSpinBox(TEXT("Y"), S.AxisGreen, Step,
					TAttribute<double>::CreateLambda([this, Entry]() { FVector2D V = FVector2D::ZeroVector; Model.TryReadVector2D(Entry, V); return V.Y; }),
					[this, Entry](double Val) { FVector2D V = FVector2D::ZeroVector; if (Model.TryReadVector2D(Entry, V)) { V.Y = Val; Model.TryWriteVector2D(Entry, V); } })
			];
	}

	case ERuntimeTunerValueKind::LinearColor:
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("R"), S.AxisRed, 0.01,
					TAttribute<double>::CreateLambda([this, Entry]() { FLinearColor C = FLinearColor::White; Model.TryReadLinearColor(Entry, C); return C.R; }),
					[this, Entry](double Val) { FLinearColor C = FLinearColor::White; if (Model.TryReadLinearColor(Entry, C)) { C.R = static_cast<float>(Val); Model.TryWriteLinearColor(Entry, C); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("G"), S.AxisGreen, 0.01,
					TAttribute<double>::CreateLambda([this, Entry]() { FLinearColor C = FLinearColor::White; Model.TryReadLinearColor(Entry, C); return C.G; }),
					[this, Entry](double Val) { FLinearColor C = FLinearColor::White; if (Model.TryReadLinearColor(Entry, C)) { C.G = static_cast<float>(Val); Model.TryWriteLinearColor(Entry, C); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[
				BuildAxisSpinBox(TEXT("B"), S.AxisBlue, 0.01,
					TAttribute<double>::CreateLambda([this, Entry]() { FLinearColor C = FLinearColor::White; Model.TryReadLinearColor(Entry, C); return C.B; }),
					[this, Entry](double Val) { FLinearColor C = FLinearColor::White; if (Model.TryReadLinearColor(Entry, C)) { C.B = static_cast<float>(Val); Model.TryWriteLinearColor(Entry, C); } })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildAxisSpinBox(TEXT("A"), S.AxisAlpha, 0.01,
					TAttribute<double>::CreateLambda([this, Entry]() { FLinearColor C = FLinearColor::White; Model.TryReadLinearColor(Entry, C); return C.A; }),
					[this, Entry](double Val) { FLinearColor C = FLinearColor::White; if (Model.TryReadLinearColor(Entry, C)) { C.A = static_cast<float>(Val); Model.TryWriteLinearColor(Entry, C); } })
			];
	}

	case ERuntimeTunerValueKind::Name:
	case ERuntimeTunerValueKind::String:
		return SNew(SEditableTextBox)
			.Style(&S.TextInputStyle)
			.Text_Lambda([this, Entry]()
			{
				FString Val;
				Model.TryReadTextValue(Entry, Val);
				return FText::FromString(Val);
			})
			.OnTextCommitted_Lambda([this, Entry](const FText& NewText, ETextCommit::Type)
			{
				Model.TryWriteTextValue(Entry, NewText.ToString());
			});

	case ERuntimeTunerValueKind::ObjectLink:
	{
		TWeakObjectPtr<UObject> WeakLinked = Entry.LinkedInspectObject;
		const FString Badge = Entry.LinkedAssetTag;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBorder)
				.BorderImage(&S.BadgeChipBrush)
				.Padding(FMargin(5.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Badge))
					.Font(S.FontBadge)
					.ColorAndOpacity(BadgeAccentColor(Badge))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Entry.LinkedObjectLabel))
				.Font(S.FontValue)
				.ColorAndOpacity(S.TextSecondary)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&S.LinkJumpButtonStyle)
				.ContentPadding(FMargin(8.f, 3.f))
				.OnClicked_Lambda([this, WeakLinked, Badge]()
				{
					if (UObject* TargetObj = WeakLinked.Get())
					{
						DrillIntoObject(TargetObj, Badge);
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("检视 →")))
					.Font(S.FontBadge)
					.ColorAndOpacity(S.AccentTealBright)
				]
			];
	}
	}

	return SNullWidget::NullWidget;
}

void URuntimePropertyTunerWidget::SelectTargetById(const FString& TargetId, bool bClearHistory)
{
	for (const FRuntimeTunerTargetEntry& Candidate : Targets)
	{
		if (Candidate.TargetId == TargetId)
		{
			if (bClearHistory)
			{
				NavigationHistory.Reset();
			}
			ActiveTarget = Candidate;
			RebuildSidebar();
			RebuildInspector();
			UpdateQuickPreviewVisibility();
			if (InspectorScrollBox.IsValid())
			{
				InspectorScrollBox->ScrollToStart();
			}
			return;
		}
	}
}

void URuntimePropertyTunerWidget::DrillIntoObject(UObject* TargetObject, const FString& BadgeText)
{
	if (!IsValid(TargetObject))
	{
		return;
	}
	NavigationHistory.Add(ActiveTarget);
	ActiveTarget = Model.MakeSingleObjectTarget(TargetObject, TEXT("下钻检视"), BadgeText);
	RebuildSidebar();
	RebuildInspector();
	UpdateQuickPreviewVisibility();
	if (InspectorScrollBox.IsValid())
	{
		InspectorScrollBox->ScrollToStart();
	}
}

void URuntimePropertyTunerWidget::NavigateBack()
{
	if (NavigationHistory.IsEmpty())
	{
		return;
	}
	ActiveTarget = NavigationHistory.Pop();
	RebuildSidebar();
	RebuildInspector();
	UpdateQuickPreviewVisibility();
}

void URuntimePropertyTunerWidget::UpdateQuickPreviewVisibility()
{
	if (!QuickPreviewRibbon.IsValid())
	{
		return;
	}
	const bool bHasFeedbackComp = Model.FindCameraFeedbackComponent(GetOwningPlayer()) != nullptr;
	const bool bCameraContext =
		ActiveTarget.TargetId == TEXT("Preset::CameraAll") ||
		ActiveTarget.DisplayName.Contains(TEXT("Camera"), ESearchCase::IgnoreCase) ||
		ActiveTarget.DisplayName.Contains(TEXT("Shake"), ESearchCase::IgnoreCase) ||
		ActiveTarget.Subtitle.Contains(TEXT("Camera"), ESearchCase::IgnoreCase) ||
		ActiveTarget.Subtitle.Contains(TEXT("Shake"), ESearchCase::IgnoreCase);
	QuickPreviewRibbon->SetVisibility(bHasFeedbackComp && bCameraContext ? EVisibility::Visible : EVisibility::Collapsed);
}

void URuntimePropertyTunerWidget::ApplyWindowOffsetDelta(const FVector2D& LocalDelta)
{
	WindowOffset += LocalDelta;
	FVector2D ViewportSize(1920.f, 1080.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	const float DPIScale = FMath::Max(0.5f, ViewportSize.Y / 1080.f);
	const FVector2D LogicalViewport = ViewportSize / DPIScale;
	const float ActiveW = bCollapsedToMiniBar ? 380.f : WindowSize.X;
	WindowOffset.X = FMath::Clamp(WindowOffset.X, 0.f, FMath::Max(0.f, LogicalViewport.X - FMath::Min(ActiveW, 240.f)));
	WindowOffset.Y = FMath::Clamp(WindowOffset.Y, 0.f, FMath::Max(0.f, LogicalViewport.Y - 44.f));
}

void URuntimePropertyTunerWidget::ApplyWindowResizeDelta(const FVector2D& LocalDelta)
{
	WindowSize.X = FMath::Clamp(WindowSize.X + LocalDelta.X, 620.f, 1360.f);
	WindowSize.Y = FMath::Clamp(WindowSize.Y + LocalDelta.Y, 400.f, 960.f);
}

FMargin URuntimePropertyTunerWidget::GetWindowSlotPadding() const
{
	return FMargin(WindowOffset.X, WindowOffset.Y, 0.f, 0.f);
}

FOptionalSize URuntimePropertyTunerWidget::GetWindowWidthOverride() const
{
	return bCollapsedToMiniBar ? FOptionalSize(430.f) : FOptionalSize(WindowSize.X);
}

FOptionalSize URuntimePropertyTunerWidget::GetWindowHeightOverride() const
{
	return bCollapsedToMiniBar ? FOptionalSize() : FOptionalSize(WindowSize.Y);
}

FLinearColor URuntimePropertyTunerWidget::GetShellTintColor() const
{
	return FLinearColor(1.f, 1.f, 1.f, bGhostTranslucentMode ? 0.72f : 1.0f);
}

void URuntimePropertyTunerWidget::SetStatusFeedback(const FString& Message, bool bIsAccent)
{
	StatusToastMessage = Message;
	bStatusToastIsAccent = bIsAccent;
}

FText URuntimePropertyTunerWidget::GetHeaderTitleBadgeText() const
{
	return FText::FromString(FString::Printf(TEXT("已改 %d"), Model.GetModifiedCount()));
}

FText URuntimePropertyTunerWidget::GetModifiedCountBadgeText() const
{
	const int32 Count = Model.GetModifiedCount();
	return Count > 0
		? FText::FromString(FString::Printf(TEXT("仅看已改 (%d)"), Count))
		: FText::FromString(TEXT("仅看已改"));
}

FText URuntimePropertyTunerWidget::GetFooterStatusText() const
{
	if (!StatusToastMessage.IsEmpty())
	{
		return FText::FromString(StatusToastMessage);
	}
	const int32 Modified = Model.GetModifiedCount();
	if (Modified > 0)
	{
		return FText::FromString(FString::Printf(TEXT("● 已修改 %d 项参数 · 可直接体验或点击右侧同步/复制"), Modified));
	}
	return FText::FromString(TEXT("● 三段式分层：核心自研置顶 → GAS 数值直调 → 引擎基座可折叠"));
}

FSlateColor URuntimePropertyTunerWidget::GetFooterStatusColor() const
{
	if (!Style)
	{
		return FSlateColor(FLinearColor::White);
	}
	if (!StatusToastMessage.IsEmpty() && bStatusToastIsAccent)
	{
		return FSlateColor(Style->AccentTealBright);
	}
	return Model.GetModifiedCount() > 0 ? FSlateColor(Style->AccentGoldBright) : FSlateColor(Style->TextMuted);
}

FReply URuntimePropertyTunerWidget::HandleCloseClicked()
{
	OnCloseRequested.ExecuteIfBound();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleToggleCollapseClicked()
{
	bCollapsedToMiniBar = !bCollapsedToMiniBar;
	if (MainBodyContainer.IsValid())
	{
		MainBodyContainer->SetVisibility(bCollapsedToMiniBar ? EVisibility::Collapsed : EVisibility::Visible);
	}
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleToggleGhostOpacityClicked()
{
	bGhostTranslucentMode = !bGhostTranslucentMode;
	if (BackdropBlur.IsValid())
	{
		BackdropBlur->SetBlurStrength(bGhostTranslucentMode ? 2.5f : 7.0f);
	}
	if (GhostOpacityButton.IsValid() && Style)
	{
		GhostOpacityButton->SetButtonStyle(bGhostTranslucentMode ? &Style->PillButtonActiveStyle : &Style->PillButtonStyle);
	}
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleToggleLockInputClicked()
{
	bLockGameplayInput = !bLockGameplayInput;
	if (LockInputButton.IsValid() && Style)
	{
		LockInputButton->SetButtonStyle(bLockGameplayInput ? &Style->PillButtonGoldActiveStyle : &Style->PillButtonStyle);
	}
	OnInputLockToggled.ExecuteIfBound();
	SetStatusFeedback(bLockGameplayInput ? TEXT("已锁定游戏移动与镜头旋转") : TEXT("已恢复游戏可操作（可边操作边调参）"), false);
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleToggleOnlyModifiedClicked()
{
	bOnlyShowModified = !bOnlyShowModified;
	if (OnlyModifiedButton.IsValid() && Style)
	{
		OnlyModifiedButton->SetButtonStyle(bOnlyShowModified ? &Style->PillButtonGoldActiveStyle : &Style->PillButtonStyle);
	}
	RebuildInspector();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleToggleAllEngineClicked()
{
	bIncludeAllEngineProperties = !bIncludeAllEngineProperties;
	if (AllEngineButton.IsValid() && Style)
	{
		AllEngineButton->SetButtonStyle(bIncludeAllEngineProperties ? &Style->PillButtonActiveStyle : &Style->PillButtonStyle);
	}
	SetStatusFeedback(bIncludeAllEngineProperties
		? TEXT("已展开官方引擎组件全部进阶/继承参数（追加在最底部）")
		: TEXT("已恢复精简视图（仅展示核心自研 + GAS 数值 + 引擎常用项）"), false);
	RebuildInspector();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleRefreshClicked()
{
	RefreshAllTargets();
	SetStatusFeedback(FString::Printf(TEXT("已刷新对象与数值列表（共 %d 个目标）"), Targets.Num()), false);
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleClearSearchClicked()
{
	SearchFilter.Reset();
	if (SearchTextBox.IsValid())
	{
		SearchTextBox->SetText(FText::GetEmpty());
	}
	RebuildInspector();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleNavigateBackClicked()
{
	NavigateBack();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleResetAllClicked()
{
	const int32 Restored = Model.ResetAllModified();
	SetStatusFeedback(Restored > 0
		? FString::Printf(TEXT("✓ 已还原全部 %d 项参数到初始值"), Restored)
		: TEXT("当前没有需要恢复的参数"), Restored > 0);
	RebuildInspector();
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleCopyDiffClicked()
{
	const FString Summary = Model.FormatModifiedSummary();
	FPlatformApplicationMisc::ClipboardCopy(*Summary);
	UE_LOG(LogEscapeGame, Log, TEXT("\n%s"), *Summary);
	SetStatusFeedback(Model.GetModifiedCount() > 0
		? FString::Printf(TEXT("✓ 已复制 %d 项变更清单到剪贴板并写入日志"), Model.GetModifiedCount())
		: TEXT("当前尚无修改项（提示信息已复制到剪贴板）"), true);
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleSyncToArchetypesClicked()
{
	if (Model.GetModifiedCount() == 0)
	{
		SetStatusFeedback(TEXT("当前尚无修改项需要同步"), false);
		return FReply::Handled();
	}
	const FRuntimeTunerArchetypeSyncResult SyncResult = Model.SyncModifiedToArchetypes();
	const FString PkgSummary = FString::Join(SyncResult.DirtyPackageNames, TEXT(", "));
	UE_LOG(LogEscapeGame, Log, TEXT("[参数调优台] 已同步 %d 项到资产 CDO（跳过 %d 项），待保存包：%s"),
		SyncResult.SyncedPropertyCount, SyncResult.SkippedCount, *PkgSummary);
	if (SyncResult.SyncedPropertyCount > 0)
	{
		SetStatusFeedback(FString::Printf(TEXT("✓ 已同步 %d 项到资产 CDO（%d 个包已标脏，退出 PIE 后 Ctrl+S 保存）"),
			SyncResult.SyncedPropertyCount, SyncResult.DirtyPackageNames.Num()), true);
	}
	else
	{
		SetStatusFeedback(TEXT("没有可回写到磁盘资产的项（可使用「复制清单」记录）"), false);
	}
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandlePreviewShakeClicked(ECombatCameraFeedback Feedback)
{
	if (UCombatCameraFeedbackComponent* Comp = Model.FindCameraFeedbackComponent(GetOwningPlayer()))
	{
		const bool bPlayed = Comp->PlayFeedback(Feedback);
		SetStatusFeedback(bPlayed ? TEXT("⚡ 已试播战斗镜头震动") : TEXT("震动未播放（请检查启用开关、全局倍率或冷却间隔）"), bPlayed);
	}
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleStopShakeClicked()
{
	if (UCombatCameraFeedbackComponent* Comp = Model.FindCameraFeedbackComponent(GetOwningPlayer()))
	{
		Comp->StopFeedback(true);
		SetStatusFeedback(TEXT("已停止当前战斗镜头震动"), false);
	}
	return FReply::Handled();
}

FReply URuntimePropertyTunerWidget::HandleCombatQuickActionClicked(
	TWeakObjectPtr<AActor> WeakActor,
	ERuntimeTunerCombatQuickAction Action)
{
	FString FeedbackMsg;
	const bool bOk = Model.ExecuteCombatQuickAction(WeakActor.Get(), Action, FeedbackMsg);
	SetStatusFeedback(FeedbackMsg, bOk);
	return FReply::Handled();
}
