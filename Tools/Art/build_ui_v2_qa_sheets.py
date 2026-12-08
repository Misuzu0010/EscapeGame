"""EscapeGame UI v2 — 生成双底质检对比图（深炭 #151410 / 浅石 #B8B4A7），供 1:1 边缘/Alpha 验收。

输出：
- SourceArt/UI_v2/Preview/QA_HUD_Kit_DualBG.png
- SourceArt/UI_v2/Preview/QA_Icons_Portraits_DualBG.png
并同步拷贝一份到当前会话 Artifact 目录供报告内嵌展示。
"""

from __future__ import annotations

import shutil
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

PROJECT_ROOT = Path(__file__).resolve().parents[2]
UI_ROOT = PROJECT_ROOT / "SourceArt" / "UI_v2"
PREVIEW_DIR = UI_ROOT / "Preview"
ARTIFACT_DIR = Path(r"C:\Users\李\.gemini\antigravity\brain\78396a27-8fb9-4302-9107-0c0762e43d66")

DARK_BG = (21, 20, 16, 255)
LIGHT_BG = (184, 180, 167, 255)
HEADER_BG = (28, 27, 22, 255)
GRID_LINE = (72, 69, 56, 255)
TITLE_COL = (194, 181, 154, 255)
LABEL_DARK = (212, 208, 198, 255)
LABEL_LIGHT = (34, 32, 26, 255)


def load_font(size: int, serif: bool = False) -> ImageFont.FreeTypeFont:
    candidates = (
        [r"C:\Windows\Fonts\NotoSerifSC-VF.ttf", r"C:\Windows\Fonts\NotoSansSC-VF.ttf", r"C:\Windows\Fonts\msyh.ttc"]
        if serif
        else [r"C:\Windows\Fonts\NotoSansSC-VF.ttf", r"C:\Windows\Fonts\msyh.ttc", r"C:\Windows\Fonts\segoeui.ttf"]
    )
    for fp in candidates:
        if Path(fp).exists():
            return ImageFont.truetype(fp, size)
    return ImageFont.load_default()


def paste_fit(canvas: Image.Image, src: Image.Image, box: tuple[int, int, int, int]) -> None:
    x0, y0, x1, y1 = box
    bw, bh = x1 - x0, y1 - y0
    sw, sh = src.size
    scale = min(bw / sw, bh / sh, 1.0)
    nw = max(1, int(round(sw * scale)))
    nh = max(1, int(round(sh * scale)))
    im = src.resize((nw, nh), Image.Resampling.LANCZOS) if (nw, nh) != (sw, sh) else src
    ox = x0 + (bw - nw) // 2
    oy = y0 + (bh - nh) // 2
    canvas.alpha_composite(im, (ox, oy))


def build_dual_sheet(title: str, items: list[tuple[str, Path]], out_path: Path, cell_w: int = 340, cell_h: int = 165, cols: int = 3) -> None:
    f_title = load_font(26, serif=True)
    f_sub = load_font(15, serif=False)
    f_lbl = load_font(13, serif=False)

    rows = (len(items) + cols - 1) // cols
    header_h = 74
    pad = 18
    pair_w = cell_w * 2 + 6
    W = pad * 2 + cols * pair_w + (cols - 1) * 14
    H = header_h + pad * 2 + rows * cell_h + (rows - 1) * 12

    canvas = Image.new("RGBA", (W, H), (16, 15, 12, 255))
    d = ImageDraw.Draw(canvas)
    d.rectangle((0, 0, W, header_h), fill=HEADER_BG)
    d.line((0, header_h - 1, W, header_h - 1), fill=GRID_LINE, width=2)
    d.text((pad, 14), title, font=f_title, fill=TITLE_COL)
    d.text((pad, 46), "左格：深炭底 #151410（查暗边/外发光/发灰）  |  右格：浅石底 #B8B4A7（查黑边/脏晕/抠图残留）", font=f_sub, fill=(166, 158, 142, 255))

    for idx, (label, path) in enumerate(items):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * (pair_w + 14)
        y0 = header_h + pad + r * (cell_h + 12)
        im = Image.open(path).convert("RGBA")
        dim_str = f"{label} ({im.size[0]}×{im.size[1]})"

        # Left dark half
        d.rectangle((x0, y0, x0 + cell_w, y0 + cell_h), fill=DARK_BG, outline=GRID_LINE, width=1)
        # Right light half
        rx0 = x0 + cell_w + 6
        d.rectangle((rx0, y0, rx0 + cell_w, y0 + cell_h), fill=LIGHT_BG, outline=GRID_LINE, width=1)

        d.text((x0 + 8, y0 + 5), dim_str, font=f_lbl, fill=LABEL_DARK)
        d.text((rx0 + 8, y0 + 5), "Light BG Check", font=f_lbl, fill=LABEL_LIGHT)

        paste_fit(canvas, im, (x0 + 10, y0 + 28, x0 + cell_w - 10, y0 + cell_h - 8))
        paste_fit(canvas, im, (rx0 + 10, y0 + 28, rx0 + cell_w - 10, y0 + cell_h - 8))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.convert("RGB").save(out_path)
    shutil.copy2(out_path, ARTIFACT_DIR / out_path.name)
    print(f"[QA SHEET] {out_path.name} ({W}x{H}) -> {len(items)} assets")


def main() -> None:
    hud_items = [
        ("Crest_AstralSeal", UI_ROOT / "HUD/Bars/T_HUD_Crest_AstralSeal.png"),
        ("Crest_FrameOnly", UI_ROOT / "HUD/Bars/T_HUD_Crest_AstralSeal_FrameOnly.png"),
        ("Crest_LunarCore_Active", UI_ROOT / "HUD/Bars/T_HUD_Crest_LunarCore_Active.png"),
        ("Crest_AstralSeal_WithYuno", UI_ROOT / "HUD/Bars/T_HUD_Crest_AstralSeal_WithYuno.png"),
        ("Bar_Frame_9Slice", UI_ROOT / "HUD/Bars/T_HUD_Bar_Frame_9Slice.png"),
        ("Bar_Track_Empty", UI_ROOT / "HUD/Bars/T_HUD_Bar_Track_Empty.png"),
        ("Bar_Fill_HP", UI_ROOT / "HUD/Bars/T_HUD_Bar_Fill_HP.png"),
        ("Bar_Fill_HPGhost", UI_ROOT / "HUD/Bars/T_HUD_Bar_Fill_HPGhost.png"),
        ("Bar_Fill_Stamina", UI_ROOT / "HUD/Bars/T_HUD_Bar_Fill_Stamina.png"),
        ("Bar_Fill_Posture", UI_ROOT / "HUD/Bars/T_HUD_Bar_Fill_Posture.png"),
        ("Bar_Fill_Mask", UI_ROOT / "HUD/Bars/T_HUD_Bar_Fill_Mask.png"),
        ("Boss_Frame_9Slice", UI_ROOT / "HUD/Boss/T_HUD_Boss_Frame_9Slice.png"),
        ("Boss_Fill_HP", UI_ROOT / "HUD/Boss/T_HUD_Boss_Fill_HP.png"),
        ("Boss_Posture_Track", UI_ROOT / "HUD/Boss/T_HUD_Boss_Posture_Track.png"),
        ("Boss_Posture_Fill", UI_ROOT / "HUD/Boss/T_HUD_Boss_Posture_Fill.png"),
        ("Boss_Finial_Left", UI_ROOT / "HUD/Boss/T_HUD_Boss_Finial_Left.png"),
        ("Boss_Finial_Right", UI_ROOT / "HUD/Boss/T_HUD_Boss_Finial_Right.png"),
        ("Slot_Normal", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Normal.png"),
        ("Slot_Hover", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Hover.png"),
        ("Slot_Selected", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Selected.png"),
        ("Slot_Disabled", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Disabled.png"),
        ("Slot_KeyBadge", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_KeyBadge.png"),
        ("Slot_Rarity_Common", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Rarity_Common.png"),
        ("Slot_Rarity_Uncommon", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Rarity_Uncommon.png"),
        ("Slot_Rarity_Rare", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Rarity_Rare.png"),
        ("Slot_Rarity_Epic", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Rarity_Epic.png"),
        ("Slot_Rarity_Legendary", UI_ROOT / "HUD/Hotbar/T_HUD_Slot_Rarity_Legendary.png"),
        ("Interact_Ribbon", UI_ROOT / "HUD/Interact/T_HUD_Interact_Ribbon.png"),
        ("Keycap_Square", UI_ROOT / "HUD/Interact/T_HUD_Keycap_Square.png"),
        ("Quest_Ribbon", UI_ROOT / "HUD/QuestTracker/T_HUD_Quest_Ribbon.png"),
        ("Quest_StarPin_Active", UI_ROOT / "HUD/QuestTracker/T_HUD_Quest_StarPin_Active.png"),
        ("Quest_StarPin_Done", UI_ROOT / "HUD/QuestTracker/T_HUD_Quest_StarPin_Done.png"),
        ("Divider_CrescentRule", UI_ROOT / "HUD/QuestTracker/T_HUD_Divider_CrescentRule.png"),
        ("Compass_Rule", UI_ROOT / "HUD/Compass/T_HUD_Compass_Rule.png"),
        ("Compass_Marker_Quest", UI_ROOT / "HUD/Compass/T_HUD_Compass_Marker_Quest.png"),
        ("Reticle_Lock_Standard", UI_ROOT / "HUD/Reticle/T_HUD_Reticle_Lock_Standard.png"),
        ("Reticle_Lock_Executable", UI_ROOT / "HUD/Reticle/T_HUD_Reticle_Lock_Executable.png"),
    ]
    build_dual_sheet(
        "EscapeGame UI v2《星月断章》战斗 HUD 套件双底质检表（37 枚 2x 原生 Alpha）",
        hud_items,
        PREVIEW_DIR / "QA_HUD_Kit_DualBG.png",
        cell_w=310,
        cell_h=142,
        cols=3,
    )

    icon_portrait_items = [
        ("Icon_Potion_Health (2D)", UI_ROOT / "Icons/T_Icon_Potion_Health.png"),
        ("Icon_Potion_Stamina (2D)", UI_ROOT / "Icons/T_Icon_Potion_Stamina.png"),
        ("Icon_Potion_Buff (2D)", UI_ROOT / "Icons/T_Icon_Potion_Buff.png"),
        ("Icon_Key_Sanctum (2D)", UI_ROOT / "Icons/T_Icon_Key_Sanctum.png"),
        ("Icon_Armor_AstralLaurel (2D)", UI_ROOT / "Icons/T_Icon_Armor_AstralLaurel.png"),
        ("Icon_Armor_LunarCuirass (2D)", UI_ROOT / "Icons/T_Icon_Armor_LunarCuirass.png"),
        ("Icon_Accessory_Talisman (2D)", UI_ROOT / "Icons/T_Icon_Accessory_CrescentTalisman.png"),
        ("Icon_Accessory_LunarRing (2D)", UI_ROOT / "Icons/T_Icon_Accessory_LunarRing.png"),
        ("Icon_Weapon_Katana_Yuno (3D)", UI_ROOT / "Icons/T_Icon_Weapon_Katana_Yuno.png"),
        ("Icon_Weapon_Sashimi (3D)", UI_ROOT / "Icons/T_Icon_Weapon_Sashimi.png"),
        ("Portrait_Yuno_Bust (3D)", UI_ROOT / "Portraits/T_Portrait_Yuno_Bust.png"),
        ("Portrait_Yuno_TightBust (3D)", UI_ROOT / "Portraits/T_Portrait_Yuno_TightBust.png"),
        ("Portrait_Yuno_EngravedCrest", UI_ROOT / "Portraits/T_Portrait_Yuno_EngravedCrest.png"),
        ("HUD_Crest_AstralSeal_WithYuno", UI_ROOT / "HUD/Bars/T_HUD_Crest_AstralSeal_WithYuno.png"),
    ]
    build_dual_sheet(
        "EscapeGame UI v2 全量道具图标（8 枚 2D + 2 枚 3D 武器）与尤诺 3D 棚拍立绘双底质检表（14 枚）",
        icon_portrait_items,
        PREVIEW_DIR / "QA_Icons_Portraits_DualBG.png",
        cell_w=340,
        cell_h=270,
        cols=2,
    )

    # Phase 2 Menu, Character, Dialogue & Quest Journal Dual-BG QA Sheets (split into 2 crisp sheets so every pixel is readable!)
    menu_chrome_items = [
        ("Panel_Main_9Slice", UI_ROOT / "Menus/Common/T_Menu_Panel_Main_9Slice.png"),
        ("Panel_Inset_9Slice", UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png"),
        ("Modal_Frame_9Slice", UI_ROOT / "Menus/Common/T_Menu_Modal_Frame_9Slice.png"),
        ("Ornament_StarClasp", UI_ROOT / "Menus/Common/T_Menu_Ornament_StarClasp.png"),
        ("Tooltip_Frame_9Slice", UI_ROOT / "Menus/Common/T_Menu_Tooltip_Frame_9Slice.png"),
        ("Header_Ribbon", UI_ROOT / "Menus/Common/T_Menu_Header_Ribbon.png"),
        ("Btn_Primary_Normal", UI_ROOT / "Menus/Common/T_Menu_Btn_Primary_Normal.png"),
        ("Btn_Primary_Hover", UI_ROOT / "Menus/Common/T_Menu_Btn_Primary_Hover.png"),
        ("Btn_Primary_Pressed", UI_ROOT / "Menus/Common/T_Menu_Btn_Primary_Pressed.png"),
        ("Btn_Primary_Disabled", UI_ROOT / "Menus/Common/T_Menu_Btn_Primary_Disabled.png"),
        ("Btn_Close_Normal", UI_ROOT / "Menus/Common/T_Menu_Btn_Close_Normal.png"),
        ("Btn_Close_Hover", UI_ROOT / "Menus/Common/T_Menu_Btn_Close_Hover.png"),
        ("Btn_Close_Pressed", UI_ROOT / "Menus/Common/T_Menu_Btn_Close_Pressed.png"),
        ("Tab_Normal", UI_ROOT / "Menus/Common/T_Menu_Tab_Normal.png"),
        ("Tab_Hover", UI_ROOT / "Menus/Common/T_Menu_Tab_Hover.png"),
        ("Tab_Selected", UI_ROOT / "Menus/Common/T_Menu_Tab_Selected.png"),
        ("Input_Search_9Slice", UI_ROOT / "Menus/Common/T_Menu_Input_Search_9Slice.png"),
        ("Dropdown_9Slice", UI_ROOT / "Menus/Common/T_Menu_Dropdown_9Slice.png"),
        ("Scroll_Track", UI_ROOT / "Menus/Common/T_Menu_Scroll_Track.png"),
        ("Scroll_Thumb_Normal", UI_ROOT / "Menus/Common/T_Menu_Scroll_Thumb_Normal.png"),
        ("Scroll_Thumb_Hover", UI_ROOT / "Menus/Common/T_Menu_Scroll_Thumb_Hover.png"),
        ("Capacity_Track", UI_ROOT / "Menus/Common/T_Menu_Capacity_Track.png"),
        ("Capacity_Fill", UI_ROOT / "Menus/Common/T_Menu_Capacity_Fill.png"),
        ("Dlg_Panel_Main", UI_ROOT / "Menus/Dialogue/T_Dlg_Panel_Main_9Slice.png"),
        ("Dlg_Speaker_Nameplate", UI_ROOT / "Menus/Dialogue/T_Dlg_Speaker_Nameplate.png"),
        ("Dlg_Portrait_Frame", UI_ROOT / "Menus/Dialogue/T_Dlg_Portrait_Frame.png"),
        ("Dlg_Option_Normal", UI_ROOT / "Menus/Dialogue/T_Dlg_Option_Normal.png"),
        ("Dlg_Option_Hover", UI_ROOT / "Menus/Dialogue/T_Dlg_Option_Hover.png"),
        ("Dlg_Option_Disabled", UI_ROOT / "Menus/Dialogue/T_Dlg_Option_Disabled.png"),
        ("Dlg_Continue_Indicator", UI_ROOT / "Menus/Dialogue/T_Dlg_Continue_Indicator.png"),
        ("Quest_Row_Normal", UI_ROOT / "Menus/Quest/T_Quest_Row_Normal.png"),
        ("Quest_Row_Hover", UI_ROOT / "Menus/Quest/T_Quest_Row_Hover.png"),
        ("Quest_Row_Selected", UI_ROOT / "Menus/Quest/T_Quest_Row_Selected.png"),
        ("Quest_Objective_Row", UI_ROOT / "Menus/Quest/T_Quest_Objective_Row_9Slice.png"),
        ("Char_Portrait_AuraFrame", UI_ROOT / "Menus/Character/T_Char_Portrait_AuraFrame.png"),
        ("Char_StatRow_Bg", UI_ROOT / "Menus/Character/T_Char_StatRow_Bg_9Slice.png"),
        ("Char_CombatPower_Banner", UI_ROOT / "Menus/Character/T_Char_CombatPower_Banner.png"),
    ]
    build_dual_sheet(
        "EscapeGame UI v2《星月断章》菜单 / 对话 / 任务日志 窗体与控件双底质检表（37 枚）",
        menu_chrome_items,
        PREVIEW_DIR / "QA_Menu_Chrome_DualBG.png",
        cell_w=310,
        cell_h=142,
        cols=3,
    )

    menu_glyph_items = [
        ("Char_EqSlot_Locked", UI_ROOT / "Menus/Character/T_Char_EqSlot_LockedOverlay.png"),
        ("Eq_MainWeapon", UI_ROOT / "Menus/Character/T_EqSlot_Icon_MainWeapon.png"),
        ("Eq_Offhand", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Offhand.png"),
        ("Eq_Helmet", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Helmet.png"),
        ("Eq_Chest", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Chest.png"),
        ("Eq_Gloves", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Gloves.png"),
        ("Eq_Legs", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Legs.png"),
        ("Eq_Boots", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Boots.png"),
        ("Eq_Amulet", UI_ROOT / "Menus/Character/T_EqSlot_Icon_Amulet.png"),
        ("Eq_RelicBelt", UI_ROOT / "Menus/Character/T_EqSlot_Icon_RelicBelt.png"),
        ("Eq_RingLeft", UI_ROOT / "Menus/Character/T_EqSlot_Icon_RingLeft.png"),
        ("Eq_RingRight", UI_ROOT / "Menus/Character/T_EqSlot_Icon_RingRight.png"),
        ("Quest_Badge_Tracked", UI_ROOT / "Menus/Quest/T_Quest_Badge_Tracked.png"),
        ("Quest_Badge_Active", UI_ROOT / "Menus/Quest/T_Quest_Badge_Active.png"),
        ("Quest_Badge_Done", UI_ROOT / "Menus/Quest/T_Quest_Badge_Done.png"),
        ("Cat_Equipment", UI_ROOT / "Menus/Icons/T_Cat_Icon_Equipment.png"),
        ("Cat_Consumable", UI_ROOT / "Menus/Icons/T_Cat_Icon_Consumable.png"),
        ("Cat_Tool", UI_ROOT / "Menus/Icons/T_Cat_Icon_Tool.png"),
        ("Cat_Quest", UI_ROOT / "Menus/Icons/T_Cat_Icon_Quest.png"),
        ("Cat_Misc", UI_ROOT / "Menus/Icons/T_Cat_Icon_Misc.png"),
        ("Menu_Character", UI_ROOT / "Menus/Icons/T_Menu_Icon_Character.png"),
        ("Menu_MarkStar", UI_ROOT / "Menus/Icons/T_Menu_Icon_MarkStar.png"),
        ("Menu_Search", UI_ROOT / "Menus/Icons/T_Menu_Icon_Search.png"),
        ("Menu_Sort", UI_ROOT / "Menus/Icons/T_Menu_Icon_Sort.png"),
        ("Menu_ChevronDown", UI_ROOT / "Menus/Common/T_Menu_Icon_ChevronDown.png"),
        ("Dlg_History", UI_ROOT / "Menus/Dialogue/T_Dlg_Icon_History.png"),
        ("Dlg_Skip", UI_ROOT / "Menus/Dialogue/T_Dlg_Icon_Skip.png"),
    ]
    build_dual_sheet(
        "EscapeGame UI v2 11 装备空槽底纹与分类/功能单色图标双底质检表（27 枚）",
        menu_glyph_items,
        PREVIEW_DIR / "QA_Menu_Glyphs_DualBG.png",
        cell_w=270,
        cell_h=136,
        cols=3,
    )


if __name__ == "__main__":
    main()
