"""为 Photoshop 1080p 分层装配母版预渲染精确 1:1 九宫格底板（确保四角弯月护角零拉伸变形，还原 UE5 UMG DrawAs=Box 真实效果）。"""

from __future__ import annotations

from pathlib import Path
from PIL import Image

PROJECT_ROOT = Path(__file__).resolve().parents[2]
UI_ROOT = PROJECT_ROOT / "SourceArt" / "UI_v2"
CACHE_DIR = UI_ROOT / "StudioRaw" / "PSD_9Slice_Cache"


def render_9slice(src_path: Path, target_w: int, target_h: int, margin: tuple[int, int, int, int], dst_name: str, src_scale: float = 0.5) -> None:
    """将 @2x 源图按 1080p(0.5x) 九宫格无损拼接到目标像素尺寸。"""
    im = Image.open(src_path).convert("RGBA")
    if src_scale != 1.0:
        im = im.resize((max(1, int(round(im.size[0] * src_scale))), max(1, int(round(im.size[1] * src_scale)))), Image.Resampling.LANCZOS)
        ml, mt, mr, mb = (max(1, int(round(m * src_scale))) for m in margin)
    else:
        ml, mt, mr, mb = margin

    sw, sh = im.size
    # Clamp margins if target is smaller than margins
    ml = min(ml, target_w // 2, sw // 2 - 1)
    mr = min(mr, target_w - ml, sw - ml - 1)
    mt = min(mt, target_h // 2, sh // 2 - 1)
    mb = min(mb, target_h - mt, sh - mt - 1)

    cw = max(1, target_w - ml - mr)
    ch = max(1, target_h - mt - mb)

    out = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    # 9 regions
    # Corners
    out.paste(im.crop((0, 0, ml, mt)), (0, 0))
    out.paste(im.crop((sw - mr, 0, sw, mt)), (target_w - mr, 0))
    out.paste(im.crop((0, sh - mb, ml, sh)), (0, target_h - mb))
    out.paste(im.crop((sw - mr, sh - mb, sw, sh)), (target_w - mr, target_h - mb))
    # Edges
    out.paste(im.crop((ml, 0, sw - mr, mt)).resize((cw, mt), Image.Resampling.BILINEAR), (ml, 0))
    out.paste(im.crop((ml, sh - mb, sw - mr, sh)).resize((cw, mb), Image.Resampling.BILINEAR), (ml, target_h - mb))
    out.paste(im.crop((0, mt, ml, sh - mb)).resize((ml, ch), Image.Resampling.BILINEAR), (0, mt))
    out.paste(im.crop((sw - mr, mt, sw, sh - mb)).resize((mr, ch), Image.Resampling.BILINEAR), (target_w - mr, mt))
    # Center
    out.paste(im.crop((ml, mt, sw - mr, sh - mb)).resize((cw, ch), Image.Resampling.BILINEAR), (ml, mt))

    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    out.save(CACHE_DIR / dst_name)


def main() -> None:
    # Main full menu window (1720x956 @1080p)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Main_9Slice.png", 1720, 956, (92, 92, 92, 92), "MainPanel_1720x956.png")
    # Character Menu right stat inset (530x744)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png", 530, 744, (52, 52, 52, 52), "Inset_CharStats_530x744.png")
    # Inventory Menu grid inset (1010x620) & right detail inset (540x760)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png", 1010, 616, (52, 52, 52, 52), "Inset_InvGrid_1010x616.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png", 550, 764, (52, 52, 52, 52), "Inset_InvDetail_550x764.png")
    # Quest Journal left list inset (630x770) & right detail inset (940x770)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png", 630, 770, (52, 52, 52, 52), "Inset_QuestLeft_630x770.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Panel_Inset_9Slice.png", 940, 770, (52, 52, 52, 52), "Inset_QuestRight_940x770.png")
    # Tooltip card (340x168)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Tooltip_Frame_9Slice.png", 340, 168, (48, 48, 48, 48), "Tooltip_340x168.png")
    # Stat row (476x52) & Combat Power banner (476x70)
    render_9slice(UI_ROOT / "Menus/Character/T_Char_StatRow_Bg_9Slice.png", 476, 52, (40, 10, 60, 10), "StatRow_476x52.png")
    render_9slice(UI_ROOT / "Menus/Character/T_Char_CombatPower_Banner.png", 476, 70, (64, 18, 36, 18), "CombatPower_476x70.png")
    # Search box (430x40) & Dropdowns (274x40 — flush-aligned to x=1164!)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Input_Search_9Slice.png", 430, 40, (28, 16, 28, 16), "Search_430x40.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Dropdown_9Slice.png", 274, 40, (28, 16, 28, 16), "Dropdown_274x40.png")
    # Capacity bar (260x12)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Capacity_Track.png", 260, 12, (18, 4, 18, 4), "CapTrack_260x12.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Capacity_Fill.png", 104, 10, (12, 2, 12, 2), "CapFill_104x10.png")
    # Quest rows (580x78) & objective row (840x48)
    for st in ("Normal", "Hover", "Selected"):
        render_9slice(UI_ROOT / f"Menus/Quest/T_Quest_Row_{st}.png", 580, 78, (42, 20, 48, 20), f"QuestRow_{st}_580x78.png")
    render_9slice(UI_ROOT / "Menus/Quest/T_Quest_Objective_Row_9Slice.png", 840, 48, (32, 10, 72, 10), "QuestObj_840x48.png")
    # Dialogue choices (520x52)
    for st in ("Normal", "Hover", "Disabled"):
        render_9slice(UI_ROOT / f"Menus/Dialogue/T_Dlg_Option_{st}.png", 520, 52, (86, 14, 120, 14), f"DlgOpt_{st}_520x52.png")
    # Primary buttons (172x44 for bottom action bar; 260x50 for main CTA)
    for st in ("Normal", "Hover", "Pressed", "Disabled"):
        render_9slice(UI_ROOT / f"Menus/Common/T_Menu_Btn_Primary_{st}.png", 172, 44, (42, 20, 42, 20), f"Btn_{st}_172x44.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Btn_Primary_Hover.png", 260, 52, (42, 20, 42, 20), "Btn_Hover_260x52.png")
    # Scrollbar track (10x540) & thumb (10x160)
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Scroll_Track.png", 10, 540, (4, 12, 4, 12), "ScrollTrack_10x540.png")
    render_9slice(UI_ROOT / "Menus/Common/T_Menu_Scroll_Thumb_Normal.png", 10, 160, (4, 12, 4, 12), "ScrollThumb_10x160.png")

    # Blurred/darkened pause-menu backdrop from courtyard vista (1920x1080)
    from PIL import ImageEnhance, ImageFilter
    bg = Image.open(UI_ROOT / "StudioRaw/courtyard_boss_backdrop_1080p.png").convert("RGB")
    bg = bg.filter(ImageFilter.GaussianBlur(radius=9))
    bg = ImageEnhance.Brightness(bg).enhance(0.46)
    bg.save(CACHE_DIR / "Menu_PauseBlur_BG_1080p.png")

    print(f"Prepared exact 9-slice cache -> {CACHE_DIR} ({len(list(CACHE_DIR.glob('*.png')))} files)")


if __name__ == "__main__":
    main()
