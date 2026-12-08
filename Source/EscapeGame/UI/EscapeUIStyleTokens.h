#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "UObject/SoftObjectPath.h"

/**
 * 《星月断章》(UI_v2) 运行时与编辑器共用的色调、纹理与 2× 9-Slice 画刷真源。
 * 所有 Hex 均按 sRGB 经 FLinearColor::FromSRGBColor 精确转换到线性空间，
 * 且所有 2× 素材均按 0.5x 逻辑尺寸写入 ImageSize，确保 1080p 9-Slice 护角厚度与设计稿 1:1 吻合。
 */
namespace EscapeUIv2
{
	inline FLinearColor Hex(const TCHAR* HexRGB, float Alpha = 1.0f)
	{
		FLinearColor Color = FLinearColor::FromSRGBColor(FColor::FromHex(HexRGB));
		Color.A = Alpha;
		return Color;
	}

	// ---- Surface & Scrim Tokens ----
	inline FLinearColor HudSmoke(float Alpha = 0.84f) { return Hex(TEXT("151410"), Alpha); }
	inline FLinearColor MenuBackingDark(float Alpha = 1.0f) { return Hex(TEXT("24231D"), Alpha); }
	inline FLinearColor MenuBackingMid(float Alpha = 1.0f) { return Hex(TEXT("333227"), Alpha); }
	inline FLinearColor SlotInterior(float Alpha = 1.0f) { return Hex(TEXT("1A1914"), Alpha); }
	inline FLinearColor SelectedInner(float Alpha = 1.0f) { return Hex(TEXT("53513F"), Alpha); }

	// ---- Metal Chrome Tokens ----
	inline FLinearColor BorderMuted(float Alpha = 1.0f) { return Hex(TEXT("3C3B34"), Alpha); }
	inline FLinearColor BorderStandard(float Alpha = 1.0f) { return Hex(TEXT("5C5846"), Alpha); }
	inline FLinearColor BorderHighlight(float Alpha = 1.0f) { return Hex(TEXT("8A846E"), Alpha); }
	inline FLinearColor BorderBrightTip(float Alpha = 1.0f) { return Hex(TEXT("B2A789"), Alpha); }

	// ---- Typography Tokens ----
	inline FLinearColor TitleGold(float Alpha = 1.0f) { return Hex(TEXT("C2B59A"), Alpha); }
	inline FLinearColor SubheadStone(float Alpha = 1.0f) { return Hex(TEXT("A69E8E"), Alpha); }
	inline FLinearColor BodyIvory(float Alpha = 1.0f) { return Hex(TEXT("D0CCC2"), Alpha); }
	inline FLinearColor LuminousIvory(float Alpha = 1.0f) { return Hex(TEXT("EFE9DA"), Alpha); }
	inline FLinearColor MutedCaption(float Alpha = 1.0f) { return Hex(TEXT("8A8578"), Alpha); }
	inline FLinearColor TextShadow(float Alpha = 0.85f) { return Hex(TEXT("0A0A08"), Alpha); }

	// ---- Restrained Anime & Combat Accents ----
	inline FLinearColor LunarMistTeal(float Alpha = 1.0f) { return Hex(TEXT("7CA8AE"), Alpha); }
	inline FLinearColor LuminousTeal(float Alpha = 1.0f) { return Hex(TEXT("92C8D4"), Alpha); }
	inline FLinearColor LunarMistHighlight(float Alpha = 1.0f) { return Hex(TEXT("A9CED2"), Alpha); }
	inline FLinearColor ExecutableGold(float Alpha = 1.0f) { return Hex(TEXT("C9AF76"), Alpha); }
	inline FLinearColor WarningCrimson(float Alpha = 1.0f) { return Hex(TEXT("9C3B32"), Alpha); }

	// ---- Low-Saturation Rarity Tokens ----
	inline FLinearColor RarityCommon() { return Hex(TEXT("6A675D")); }
	inline FLinearColor RarityUncommon() { return Hex(TEXT("4E8862")); }
	inline FLinearColor RarityRare() { return Hex(TEXT("4A7E9C")); }
	inline FLinearColor RarityEpic() { return Hex(TEXT("876891")); }
	inline FLinearColor RarityLegendary() { return Hex(TEXT("B29659")); }

	// ---- Canonical UI_v2 Texture Paths ----
	namespace Textures
	{
		// Menus / Common
		inline constexpr const TCHAR* PanelMain = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Panel_Main_9Slice.T_Menu_Panel_Main_9Slice");
		inline constexpr const TCHAR* PanelInset = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Panel_Inset_9Slice.T_Menu_Panel_Inset_9Slice");
		inline constexpr const TCHAR* ModalFrame = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Modal_Frame_9Slice.T_Menu_Modal_Frame_9Slice");
		inline constexpr const TCHAR* StarClasp = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Ornament_StarClasp.T_Menu_Ornament_StarClasp");
		inline constexpr const TCHAR* TooltipFrame = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Tooltip_Frame_9Slice.T_Menu_Tooltip_Frame_9Slice");
		inline constexpr const TCHAR* HeaderRibbon = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Header_Ribbon.T_Menu_Header_Ribbon");

		inline constexpr const TCHAR* BtnPrimaryNormal = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Primary_Normal.T_Menu_Btn_Primary_Normal");
		inline constexpr const TCHAR* BtnPrimaryHover = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Primary_Hover.T_Menu_Btn_Primary_Hover");
		inline constexpr const TCHAR* BtnPrimaryPressed = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Primary_Pressed.T_Menu_Btn_Primary_Pressed");
		inline constexpr const TCHAR* BtnPrimaryDisabled = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Primary_Disabled.T_Menu_Btn_Primary_Disabled");

		inline constexpr const TCHAR* BtnCloseNormal = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Close_Normal.T_Menu_Btn_Close_Normal");
		inline constexpr const TCHAR* BtnCloseHover = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Close_Hover.T_Menu_Btn_Close_Hover");
		inline constexpr const TCHAR* BtnClosePressed = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Btn_Close_Pressed.T_Menu_Btn_Close_Pressed");

		inline constexpr const TCHAR* TabNormal = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Tab_Normal.T_Menu_Tab_Normal");
		inline constexpr const TCHAR* TabHover = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Tab_Hover.T_Menu_Tab_Hover");
		inline constexpr const TCHAR* TabSelected = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Tab_Selected.T_Menu_Tab_Selected");

		inline constexpr const TCHAR* InputSearch = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Input_Search_9Slice.T_Menu_Input_Search_9Slice");
		inline constexpr const TCHAR* Dropdown = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Dropdown_9Slice.T_Menu_Dropdown_9Slice");
		inline constexpr const TCHAR* ChevronDown = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Icon_ChevronDown.T_Menu_Icon_ChevronDown");

		inline constexpr const TCHAR* ScrollTrack = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Scroll_Track.T_Menu_Scroll_Track");
		inline constexpr const TCHAR* ScrollThumbNormal = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Scroll_Thumb_Normal.T_Menu_Scroll_Thumb_Normal");
		inline constexpr const TCHAR* ScrollThumbHover = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Scroll_Thumb_Hover.T_Menu_Scroll_Thumb_Hover");

		inline constexpr const TCHAR* CapacityTrack = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Capacity_Track.T_Menu_Capacity_Track");
		inline constexpr const TCHAR* CapacityFill = TEXT("/Game/UI/UI_v2/Menus/Common/T_Menu_Capacity_Fill.T_Menu_Capacity_Fill");

		// Slots & Rarity
		inline constexpr const TCHAR* SlotNormal = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Normal.T_HUD_Slot_Normal");
		inline constexpr const TCHAR* SlotHover = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Hover.T_HUD_Slot_Hover");
		inline constexpr const TCHAR* SlotSelected = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Selected.T_HUD_Slot_Selected");
		inline constexpr const TCHAR* SlotDisabled = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Disabled.T_HUD_Slot_Disabled");
		inline constexpr const TCHAR* SlotKeyBadge = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_KeyBadge.T_HUD_Slot_KeyBadge");

		inline constexpr const TCHAR* RarityCommon = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Rarity_Common.T_HUD_Slot_Rarity_Common");
		inline constexpr const TCHAR* RarityUncommon = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Rarity_Uncommon.T_HUD_Slot_Rarity_Uncommon");
		inline constexpr const TCHAR* RarityRare = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Rarity_Rare.T_HUD_Slot_Rarity_Rare");
		inline constexpr const TCHAR* RarityEpic = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Rarity_Epic.T_HUD_Slot_Rarity_Epic");
		inline constexpr const TCHAR* RarityLegendary = TEXT("/Game/UI/UI_v2/HUD/Hotbar/T_HUD_Slot_Rarity_Legendary.T_HUD_Slot_Rarity_Legendary");

		// Quest & HUD Tracker
		inline constexpr const TCHAR* QuestRibbon = TEXT("/Game/UI/UI_v2/HUD/QuestTracker/T_HUD_Quest_Ribbon.T_HUD_Quest_Ribbon");
		inline constexpr const TCHAR* QuestStarPinActive = TEXT("/Game/UI/UI_v2/HUD/QuestTracker/T_HUD_Quest_StarPin_Active.T_HUD_Quest_StarPin_Active");
		inline constexpr const TCHAR* QuestStarPinDone = TEXT("/Game/UI/UI_v2/HUD/QuestTracker/T_HUD_Quest_StarPin_Done.T_HUD_Quest_StarPin_Done");
		inline constexpr const TCHAR* DividerCrescent = TEXT("/Game/UI/UI_v2/HUD/QuestTracker/T_HUD_Divider_CrescentRule.T_HUD_Divider_CrescentRule");

		inline constexpr const TCHAR* QuestRowNormal = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Row_Normal.T_Quest_Row_Normal");
		inline constexpr const TCHAR* QuestRowHover = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Row_Hover.T_Quest_Row_Hover");
		inline constexpr const TCHAR* QuestRowSelected = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Row_Selected.T_Quest_Row_Selected");
		inline constexpr const TCHAR* QuestObjectiveRow = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Objective_Row_9Slice.T_Quest_Objective_Row_9Slice");
		inline constexpr const TCHAR* QuestBadgeTracked = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Badge_Tracked.T_Quest_Badge_Tracked");
		inline constexpr const TCHAR* QuestBadgeActive = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Badge_Active.T_Quest_Badge_Active");
		inline constexpr const TCHAR* QuestBadgeDone = TEXT("/Game/UI/UI_v2/Menus/Quest/T_Quest_Badge_Done.T_Quest_Badge_Done");

		// Reticles
		inline constexpr const TCHAR* ReticleStandard = TEXT("/Game/UI/UI_v2/HUD/Reticle/T_HUD_Reticle_Lock_Standard.T_HUD_Reticle_Lock_Standard");
		inline constexpr const TCHAR* ReticleExecutable = TEXT("/Game/UI/UI_v2/HUD/Reticle/T_HUD_Reticle_Lock_Executable.T_HUD_Reticle_Lock_Executable");

		// Menu Icons
		inline constexpr const TCHAR* IconMarkStar = TEXT("/Game/UI/UI_v2/Menus/Icons/T_Menu_Icon_MarkStar.T_Menu_Icon_MarkStar");
	}

	/** 缓存加载 UI_v2 静态贴图，避免运行时频繁解析 FSoftObjectPath。 */
	inline UTexture2D* LoadTexture(const TCHAR* FullObjectPath)
	{
		if (!FullObjectPath || *FullObjectPath == TEXT('\0'))
		{
			return nullptr;
		}

		static TMap<FName, TWeakObjectPtr<UTexture2D>> Cache;
		const FName Key(FullObjectPath);
		if (const TWeakObjectPtr<UTexture2D>* Found = Cache.Find(Key))
		{
			if (UTexture2D* ValidTex = Found->Get())
			{
				return ValidTex;
			}
		}

		UTexture2D* Loaded = Cast<UTexture2D>(FSoftObjectPath(FullObjectPath).TryLoad());
		if (Loaded)
		{
			Cache.Add(Key, Loaded);
		}
		return Loaded;
	}

	/** 安全读取 2× UI 纹理原始像素尺寸：优先读取 GetImportedSize()，规避 UE 5.7 异步纹理编译态 GetSizeX() 返回 32 占位尺寸的缺陷。 */
	inline FVector2D GetTexturePixelSize(const UTexture2D* Texture)
	{
		if (!Texture)
		{
			return FVector2D(1.0f, 1.0f);
		}
		const FIntPoint Imported = Texture->GetImportedSize();
		int32 SizeX = Imported.X;
		int32 SizeY = Imported.Y;
		if (SizeX <= 0 || SizeY <= 0)
		{
			SizeX = Texture->GetSizeX();
			SizeY = Texture->GetSizeY();
		}
		return FVector2D(
			FMath::Max(1.0f, static_cast<float>(SizeX)),
			FMath::Max(1.0f, static_cast<float>(SizeY)));
	}

	/** 构造 2× 纹理的规范化 9-Slice 画刷（Margin 归一化到 [0, 0.49] 防 UV 翻转，ImageSize 折半为 1080p 1× 逻辑尺寸）。 */
	inline FSlateBrush MakeNineSliceBrush2x(
		UTexture2D* Texture,
		float LeftPx,
		float TopPx,
		float RightPx,
		float BottomPx,
		const FLinearColor& Tint = FLinearColor::White)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.TintColor = FSlateColor(Tint);
		if (Texture)
		{
			const FVector2D TexSize = GetTexturePixelSize(Texture);
			Brush.SetResourceObject(Texture);
			Brush.ImageSize = TexSize * 0.5f;
			Brush.Margin = FMargin(
				FMath::Clamp(LeftPx / TexSize.X, 0.0f, 0.49f),
				FMath::Clamp(TopPx / TexSize.Y, 0.0f, 0.49f),
				FMath::Clamp(RightPx / TexSize.X, 0.0f, 0.49f),
				FMath::Clamp(BottomPx / TexSize.Y, 0.0f, 0.49f));
		}
		return Brush;
	}

	/** 构造 2× 纹理的非拉伸 Image 画刷（ImageSize 折半为 1080p 1× 逻辑尺寸）。 */
	inline FSlateBrush MakeImageBrush2x(
		UTexture2D* Texture,
		const FLinearColor& Tint = FLinearColor::White)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.TintColor = FSlateColor(Tint);
		if (Texture)
		{
			const FVector2D TexSize = GetTexturePixelSize(Texture);
			Brush.SetResourceObject(Texture);
			Brush.ImageSize = TexSize * 0.5f;
		}
		return Brush;
	}

	/** 通用主操作按钮四态样式（水平 3-Slice 28/0，纵向按 2× 超采样平滑缩放适配 38–48px 高度）。 */
	inline FButtonStyle MakePrimaryButtonStyle()
	{
		FButtonStyle Style;
		Style.Normal = MakeNineSliceBrush2x(LoadTexture(Textures::BtnPrimaryNormal), 28.f, 0.f, 28.f, 0.f);
		Style.Hovered = MakeNineSliceBrush2x(LoadTexture(Textures::BtnPrimaryHover), 28.f, 0.f, 28.f, 0.f);
		Style.Pressed = MakeNineSliceBrush2x(LoadTexture(Textures::BtnPrimaryPressed), 28.f, 0.f, 28.f, 0.f);
		Style.Disabled = MakeNineSliceBrush2x(LoadTexture(Textures::BtnPrimaryDisabled), 28.f, 0.f, 28.f, 0.f, FLinearColor(0.78f, 0.76f, 0.72f, 0.85f));
		Style.NormalPadding = FMargin(0.0f);
		Style.PressedPadding = FMargin(0.0f, 1.0f, 0.0f, 0.0f);
		return Style;
	}

	/** 通用右上关闭按钮三态样式（Image 40×40）。 */
	inline FButtonStyle MakeCloseButtonStyle()
	{
		FButtonStyle Style;
		Style.Normal = MakeImageBrush2x(LoadTexture(Textures::BtnCloseNormal));
		Style.Hovered = MakeImageBrush2x(LoadTexture(Textures::BtnCloseHover));
		Style.Pressed = MakeImageBrush2x(LoadTexture(Textures::BtnClosePressed));
		Style.Disabled = MakeImageBrush2x(LoadTexture(Textures::BtnCloseNormal), FLinearColor(0.5f, 0.5f, 0.5f, 0.6f));
		Style.NormalPadding = FMargin(0.0f);
		Style.PressedPadding = FMargin(0.0f);
		return Style;
	}

	/** 通用顶部/分类页签样式（选中态使用含底部月雾微星的 Image 画刷且四态一致，未选中态使用水平 3-Slice 24/0）。 */
	inline FButtonStyle MakeTabButtonStyle(bool bSelected)
	{
		FButtonStyle Style;
		if (bSelected)
		{
			const FSlateBrush SelectedBrush = MakeImageBrush2x(LoadTexture(Textures::TabSelected));
			Style.Normal = SelectedBrush;
			Style.Hovered = SelectedBrush;
			Style.Pressed = SelectedBrush;
			Style.Disabled = SelectedBrush;
		}
		else
		{
			Style.Normal = MakeNineSliceBrush2x(LoadTexture(Textures::TabNormal), 24.f, 0.f, 24.f, 0.f);
			Style.Hovered = MakeNineSliceBrush2x(LoadTexture(Textures::TabHover), 24.f, 0.f, 24.f, 0.f);
			Style.Pressed = MakeImageBrush2x(LoadTexture(Textures::TabSelected));
			Style.Disabled = MakeNineSliceBrush2x(LoadTexture(Textures::TabNormal), 24.f, 0.f, 24.f, 0.f, FLinearColor(0.5f, 0.5f, 0.5f, 0.6f));
		}
		Style.NormalPadding = FMargin(0.0f);
		Style.PressedPadding = FMargin(0.0f);
		return Style;
	}

	/** 通用八角弯月槽位按钮样式（256×256 正方槽图按 Image 2× 超采样绘制，杜绝 9-Slice 护角双倍发胖）。 */
	inline FButtonStyle MakeSlotButtonStyle(bool bSelected)
	{
		FButtonStyle Style;
		const FSlateBrush SelectedBrush = MakeImageBrush2x(LoadTexture(Textures::SlotSelected));
		Style.Normal = bSelected
			? SelectedBrush
			: MakeImageBrush2x(LoadTexture(Textures::SlotNormal));
		Style.Hovered = bSelected
			? SelectedBrush
			: MakeImageBrush2x(LoadTexture(Textures::SlotHover));
		Style.Pressed = SelectedBrush;
		Style.Disabled = MakeImageBrush2x(LoadTexture(Textures::SlotDisabled));
		Style.NormalPadding = FMargin(0.0f);
		Style.PressedPadding = FMargin(0.0f);
		return Style;
	}
}
