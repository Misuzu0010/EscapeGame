"""EscapeGame UI v2 —《星月断章》战斗 HUD 高精矢量程序化套件生成器。

读取 SourceArt/UI_v2/design_tokens.json 作为唯一配色/尺寸真源，采用 4x 超采样几何渲染、
暖橄榄羊皮矿物微颗粒、氧化锡古铜金属刷丝高光、油画低饱和渐变与边缘扩色（消除缩放黑边），
输出全套 2x 高清、原生真透明 Alpha、同组零尺寸抖动、9-Slice 友好的战斗 HUD 原子 PNG 套件。

用法：python Tools/Art/build_astral_elden_hud_kit.py
"""

from __future__ import annotations

import json
import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

PROJECT_ROOT = Path(__file__).resolve().parents[2]
UI_ROOT = PROJECT_ROOT / "SourceArt" / "UI_v2"
TOKENS_PATH = UI_ROOT / "design_tokens.json"


def hex_rgb(value: str) -> tuple[int, int, int]:
    value = value.lstrip("#")
    return (int(value[0:2], 16), int(value[2:4], 16), int(value[4:6], 16))


def hex_rgba(value: str, alpha: int = 255) -> tuple[int, int, int, int]:
    r, g, b = hex_rgb(value)
    return (r, g, b, alpha)


def lerp_color(c0: tuple[int, int, int], c1: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    t = max(0.0, min(1.0, t))
    return (
        int(round(c0[0] + (c1[0] - c0[0]) * t)),
        int(round(c0[1] + (c1[1] - c0[1]) * t)),
        int(round(c0[2] + (c1[2] - c0[2]) * t)),
    )


def bleed_transparent_rgb(img: Image.Image, iterations: int = 4) -> Image.Image:
    """向全透明外缘扩散前景色 RGB，防止 UE 双线性滤波缩放时采到黑边或脏边。"""
    arr = np.asarray(img.convert("RGBA")).copy()
    alpha = arr[:, :, 3]
    known = alpha > 0
    if known.all() or not known.any():
        return img
    h, w = alpha.shape
    for _ in range(iterations):
        expanded = np.asarray(
            Image.fromarray((known.astype(np.uint8)) * 255).filter(ImageFilter.MaxFilter(3))
        ) > 0
        ring = expanded & ~known
        ys, xs = np.nonzero(ring)
        if len(ys) == 0:
            break
        # Vectorized 3x3 neighbor average over known pixels
        rgb_f = arr[:, :, :3].astype(np.float32) * known[:, :, None]
        cnt = known.astype(np.float32)
        acc_rgb = np.zeros_like(rgb_f)
        acc_cnt = np.zeros_like(cnt)
        padded_rgb = np.pad(rgb_f, ((1, 1), (1, 1), (0, 0)), mode="edge")
        padded_cnt = np.pad(cnt, ((1, 1), (1, 1)), mode="edge")
        for dy in range(3):
            for dx in range(3):
                acc_rgb += padded_rgb[dy:dy + h, dx:dx + w]
                acc_cnt += padded_cnt[dy:dy + h, dx:dx + w]
        safe_cnt = np.maximum(acc_cnt[ys, xs], 1.0)[:, None]
        arr[ys, xs, :3] = np.clip(np.round(acc_rgb[ys, xs] / safe_cnt), 0, 255).astype(np.uint8)
        known = expanded
    return Image.fromarray(arr, "RGBA")


def downsample(img: Image.Image, target_size: tuple[int, int]) -> Image.Image:
    out = img.resize(target_size, Image.Resampling.LANCZOS)
    return bleed_transparent_rgb(out, iterations=4)


def apply_vellum_grain(img: Image.Image, strength: float = 4.2, seed: int = 42) -> Image.Image:
    """叠加极细腻的暖橄榄羊皮矿物微颗粒，仅作用于不透明/半透明内部。"""
    arr = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = arr.shape[:2]
    rng = np.random.default_rng(seed)
    # Mix fine 1px grain with slightly softer 2px mineral variation
    fine = rng.normal(0.0, strength, (h, w))
    coarse = np.asarray(
        Image.fromarray(
            np.clip(rng.normal(128.0, 22.0, (max(2, h // 3), max(2, w // 3))), 0, 255).astype(np.uint8)
        ).resize((w, h), Image.Resampling.BILINEAR)
    ).astype(np.float32) - 128.0
    grain = fine * 0.65 + (coarse / 22.0) * strength * 0.65
    mask = (arr[:, :, 3] / 255.0)[:, :, None]
    # Slightly warmer luminance grain matching olive-umber stone
    tint = np.array([1.05, 1.00, 0.88], dtype=np.float32)[None, None, :]
    arr[:, :, :3] = np.clip(arr[:, :, :3] + grain[:, :, None] * tint * mask, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def apply_pewter_patina(img: Image.Image, top_boost: float = 18.0, seed: int = 77) -> Image.Image:
    """为氧化锡古铜金属线赋予微妙的纵向明暗倒角、横向刷丝与局部微旧斑驳。"""
    arr = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = arr.shape[:2]
    rng = np.random.default_rng(seed)
    # Soft vertical catchlight (brighter upper half, darker lower edge)
    yy = np.linspace(1.0, -0.8, h, dtype=np.float32)[:, None]
    # Gentle horizontal oxidized wave variation so metal isn't flat digital vector
    xx = np.linspace(0.0, math.pi * 2.5, w, dtype=np.float32)[None, :]
    patina = np.sin(xx) * 6.0 + np.cos(xx * 2.3 + 0.7) * 4.0
    streak = rng.normal(0.0, 2.2, (h, max(2, w // 6)))
    streak = np.asarray(
        Image.fromarray(np.clip(128.0 + streak * 8.0, 0, 255).astype(np.uint8))
        .resize((w, h), Image.Resampling.BILINEAR)
    ).astype(np.float32) - 128.0
    delta = yy * top_boost + patina + streak * 0.16
    mask = (arr[:, :, 3] > 8).astype(np.float32)[:, :, None]
    tint = np.array([1.04, 1.00, 0.88], dtype=np.float32)[None, None, :]
    arr[:, :, :3] = np.clip(arr[:, :, :3] + delta[:, :, None] * tint * mask, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def draw_four_point_star(
    draw: ImageDraw.ImageDraw,
    cx: float,
    cy: float,
    rx: float,
    ry: float,
    inner_ratio: float,
    fill: tuple[int, int, int, int],
) -> None:
    irx = rx * inner_ratio
    iry = ry * inner_ratio
    pts = [
        (cx, cy - ry),
        (cx + irx, cy - iry),
        (cx + rx, cy),
        (cx + irx, cy + iry),
        (cx, cy + ry),
        (cx - irx, cy + iry),
        (cx - rx, cy),
        (cx - irx, cy - iry),
    ]
    draw.polygon(pts, fill=fill)


def chamfered_octagon_pts(x0: float, y0: float, x1: float, y1: float, cut: float) -> list[tuple[float, float]]:
    return [
        (x0 + cut, y0),
        (x1 - cut, y0),
        (x1, y0 + cut),
        (x1, y1 - cut),
        (x1 - cut, y1),
        (x0 + cut, y1),
        (x0, y1 - cut),
        (x0, y0 + cut),
    ]


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    denom = edge1 - edge0
    if abs(denom) < 1e-6:
        return np.zeros_like(x, dtype=np.float32)
    t = np.clip((x - edge0) / denom, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def save_asset(img: Image.Image, rel_path: str, manifest: list[dict], role: str, slice_margin: str = "None") -> None:
    dst = UI_ROOT / rel_path
    dst.parent.mkdir(parents=True, exist_ok=True)
    img.save(dst, "PNG")
    arr = np.asarray(img)
    manifest.append(
        {
            "path": rel_path.replace("\\", "/"),
            "size": [img.width, img.height],
            "role": role,
            "nineSliceMargin": slice_margin,
            "transparentPixels": int(np.count_nonzero(arr[:, :, 3] == 0)),
            "softEdgePixels": int(np.count_nonzero((arr[:, :, 3] > 0) & (arr[:, :, 3] < 255))),
        }
    )


# ---------------------------------------------------------------------------
# 1. PLAYER CREST: Elongated Diamond-Octagonal Astral Crescent Seal (星月菱印)
# ---------------------------------------------------------------------------
def build_astral_seal(tokens: dict, manifest: list[dict]) -> None:
    tw, th = 224, 240
    S = 4
    W, H = tw * S, th * S
    cx, cy = W / 2.0, H / 2.0

    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]

    def oct_diamond(rx: float, ry: float, flat_top: float, flat_side: float) -> list[tuple[float, float]]:
        return [
            (cx - flat_top, cy - ry),
            (cx + flat_top, cy - ry),
            (cx + rx, cy - flat_side),
            (cx + rx, cy + flat_side),
            (cx + flat_top, cy + ry),
            (cx - flat_top, cy + ry),
            (cx - rx, cy + flat_side),
            (cx - rx, cy - flat_side),
        ]

    # Base interior stone plate (dark smoked olive-umber with soft radial depth)
    base = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(base)
    outer_pts = oct_diamond(360, 415, 130, 145)
    mid_pts = oct_diamond(334, 388, 118, 132)
    inner_pts = oct_diamond(298, 350, 102, 114)

    # Outer shadow lip
    d.polygon(oct_diamond(374, 430, 136, 152), fill=(10, 10, 8, 180))
    d.polygon(outer_pts, fill=hex_rgba(p_surf["slotInterior"], 238))

    # Radial interior stone depth
    arr = np.asarray(base).astype(np.float32)
    yy, xx = np.indices((H, W))
    dist = np.sqrt(((xx - cx) / 360.0) ** 2 + ((yy - cy) / 415.0) ** 2)
    inside = arr[:, :, 3] > 200
    lift = np.clip(1.0 - dist * 0.85, 0.0, 1.0)
    arr[inside, 0] = np.clip(arr[inside, 0] + lift[inside] * 18.0, 0, 255)
    arr[inside, 1] = np.clip(arr[inside, 1] + lift[inside] * 17.0, 0, 255)
    arr[inside, 2] = np.clip(arr[inside, 2] + lift[inside] * 12.0, 0, 255)
    base = apply_vellum_grain(Image.fromarray(arr.astype(np.uint8), "RGBA"), strength=4.5, seed=11)

    # Metalwork frame layer
    metal = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dm = ImageDraw.Draw(metal)
    col_std = hex_rgba(p_met["borderStandard"], 255)
    col_hi = hex_rgba(p_met["borderHighlight"], 255)
    col_br = hex_rgba(p_met["borderBrightTip"], 255)
    col_mut = hex_rgba(p_met["borderMuted"], 235)

    # Double hairline diamond-octagon frame
    dm.polygon(outer_pts, outline=col_hi, width=10)
    dm.polygon(mid_pts, outline=col_mut, width=6)
    dm.polygon(inner_pts, outline=col_std, width=6)

    # Original asymmetric waxing-crescent bevel arc along left-upper flank
    arc_bbox = (cx - 386, cy - 386, cx + 386, cy + 386)
    dm.arc(arc_bbox, start=128, end=252, fill=col_hi, width=9)
    dm.arc((cx - 404, cy - 404, cx + 404, cy + 404), start=142, end=236, fill=col_std, width=4)

    # Vertical katana-pinch axis tips (top & bottom micro diamond-spurs)
    top_spur = [(cx, cy - 462), (cx + 22, cy - 414), (cx, cy - 392), (cx - 22, cy - 414)]
    bot_spur = [(cx, cy + 462), (cx + 22, cy + 414), (cx, cy + 392), (cx - 22, cy + 414)]
    dm.polygon(top_spur, fill=col_hi)
    dm.polygon(bot_spur, fill=col_hi)
    draw_four_point_star(dm, cx, cy - 418, 12, 18, 0.32, col_br)
    draw_four_point_star(dm, cx, cy + 418, 12, 18, 0.32, col_br)

    # Right-side horizontal join nib (connects cleanly toward triple bars)
    dm.polygon([(cx + 356, cy - 14), (cx + 416, cy), (cx + 356, cy + 14)], fill=col_hi)
    dm.polygon([(cx - 356, cy - 11), (cx - 402, cy), (cx - 356, cy + 11)], fill=col_std)

    # Subtle engraved inner corner ticks
    for vx, vy in inner_pts:
        dm.ellipse((vx - 7, vy - 7, vx + 7, vy + 7), fill=col_hi)

    metal = apply_pewter_patina(metal, top_boost=18.0, seed=19)
    frame_only = Image.alpha_composite(base, metal)
    save_asset(
        downsample(frame_only, (tw, th)),
        "HUD/Bars/T_HUD_Crest_AstralSeal_FrameOnly.png",
        manifest,
        "左上星月菱印空框（支持嵌入尤诺雕纹或 3D 棚拍头像）",
    )

    # Engraved inner monochrome silver-parchment lunar-katana sigil
    sigil = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ds = ImageDraw.Draw(sigil)
    col_eng = hex_rgba(tokens["palette"]["typography"]["titleGold"], 225)
    col_eng_soft = hex_rgba(p_met["borderHighlight"], 155)
    col_mist = hex_rgba(p_an["lunarMistTeal"], 195)

    # Faint astrolabe orbit ring
    ds.ellipse((cx - 195, cy - 195, cx + 195, cy + 195), outline=col_eng_soft, width=5)
    ds.ellipse((cx - 165, cy - 165, cx + 165, cy + 165), outline=col_eng_soft, width=3)

    # Crisp waxing crescent moon via high-res mask subtraction
    moon_mask = Image.new("L", (W, H), 0)
    dmm = ImageDraw.Draw(moon_mask)
    dmm.ellipse((cx - 150, cy - 150, cx + 150, cy + 150), fill=255)
    dmm.ellipse((cx - 88, cy - 172, cx + 188, cy + 104), fill=0)
    moon_layer = Image.new("RGBA", (W, H), col_eng)
    moon_layer.putalpha(moon_mask)
    sigil = Image.alpha_composite(sigil, moon_layer)

    # Vertical delicate katana needle piercing the crescent axis
    ds = ImageDraw.Draw(sigil)
    blade = [
        (cx + 8, cy - 245),
        (cx + 18, cy - 185),
        (cx + 15, cy + 165),
        (cx + 8, cy + 235),
        (cx + 1, cy + 165),
        (cx - 2, cy - 185),
    ]
    ds.polygon(blade, fill=col_eng)
    # Tsuba crossguard hairline
    ds.line((cx - 34, cy + 132, cx + 50, cy + 132), fill=col_eng, width=8)
    # Delicate mist-teal star core nestled in the crescent hollow
    draw_four_point_star(ds, cx + 52, cy - 42, 46, 58, 0.22, col_mist)
    draw_four_point_star(ds, cx + 52, cy - 42, 24, 32, 0.28, hex_rgba(p_an["lunarIvoryGlow"], 235))
    # Tiny secondary micro star
    draw_four_point_star(ds, cx - 75, cy + 92, 16, 20, 0.28, col_eng)

    full_seal = Image.alpha_composite(frame_only, apply_pewter_patina(sigil, top_boost=12.0, seed=23))
    save_asset(
        downsample(full_seal, (tw, th)),
        "HUD/Bars/T_HUD_Crest_AstralSeal.png",
        manifest,
        "左上原创星月菱印主徽章（暗古铜菱框 + 羊皮银星月太刀雕纹）",
    )

    # Active/Stance lunar core glow overlay (alpha-only blur so RGB never darkens to soot on light BG!)
    glow_a = Image.new("L", (W, H), 0)
    dg = ImageDraw.Draw(glow_a)
    draw_four_point_star(dg, cx + 52, cy - 42, 66, 82, 0.24, 190)
    glow_a = glow_a.filter(ImageFilter.GaussianBlur(radius=22))
    ga_arr = np.asarray(glow_a).copy()
    ga_arr[ga_arr < 6] = 0
    glow = Image.new("RGBA", (W, H), hex_rgba(p_an["lunarMistHighlight"], 255))
    glow.putalpha(Image.fromarray(ga_arr, "L"))
    # Crisp bright core star + subtle mist-teal outer frame accent composited cleanly over solid-RGB glow
    core_star = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dg2 = ImageDraw.Draw(core_star)
    draw_four_point_star(dg2, cx + 52, cy - 42, 42, 54, 0.22, hex_rgba(p_an["lunarIvoryGlow"], 245))
    dg2.polygon(outer_pts, outline=hex_rgba(p_an["lunarMistTeal"], 145), width=7)
    glow = Image.alpha_composite(glow, core_star)
    save_asset(
        downsample(glow, (tw, th)),
        "HUD/Bars/T_HUD_Crest_LunarCore_Active.png",
        manifest,
        "星月菱印激活态微光叠加层（纯色 Alpha 模糊，浅/深底均无灰黑晕）",
    )


# ---------------------------------------------------------------------------
# 2. PLAYER COMBAT BARS: Razor-Thin Katana-Bevel Rails & Oil-Painted Fills
# ---------------------------------------------------------------------------
def katana_bar_poly(x0: float, y0: float, x1: float, y1: float, bevel: float) -> list[tuple[float, float]]:
    """左端微微直切、右端 25° 太刀刀锋斜切。"""
    return [
        (x0 + 4, y0),
        (x1, y0),
        (x1 - bevel, y1),
        (x0, y1),
    ]


def build_player_bars(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_bar = tokens["palette"]["combatBars"]

    # 2A. Bar Frame 9-slice (512x36 @2x -> 256x18 @1080p, inner fill height ~18px@2x = 9px@1080p!)
    tw, th = 512, 36
    S = 4
    W, H = tw * S, th * S
    frame = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    df = ImageDraw.Draw(frame)

    bx0, bx1 = 44, W - 76
    by0, by1 = 36, H - 36  # inner height = 72px@4x -> 18px@2x -> 9px@1080p!
    bevel = 36

    # Dark recessed shadow rim
    outer_poly = katana_bar_poly(bx0 - 10, by0 - 10, bx1 + 14, by1 + 10, bevel + 6)
    df.polygon(outer_poly, fill=(10, 10, 8, 170))
    # Clear inner window so bar frame overlays cleanly over track + fill
    inner_poly = katana_bar_poly(bx0, by0, bx1, by1, bevel)
    df.polygon(inner_poly, fill=(0, 0, 0, 0))

    col_std = hex_rgba(p_met["borderStandard"], 255)
    col_hi = hex_rgba(p_met["borderHighlight"], 255)
    col_br = hex_rgba(p_met["borderBrightTip"], 255)

    # Crisp double metallic rail
    df.polygon(katana_bar_poly(bx0 - 4, by0 - 4, bx1 + 4, by1 + 4, bevel + 2), outline=col_hi, width=6)
    df.polygon(katana_bar_poly(bx0 - 10, by0 - 10, bx1 + 10, by1 + 10, bevel + 4), outline=col_std, width=3)

    # Left vertical bracket anchor
    df.line((bx0 - 14, by0 - 16, bx0 - 14, by1 + 16), fill=col_hi, width=6)
    df.polygon([(bx0 - 28, H / 2), (bx0 - 14, H / 2 - 14), (bx0 - 4, H / 2), (bx0 - 14, H / 2 + 14)], fill=col_br)

    # Right original katana-tip finial + microscopic 4-point star spark
    tip_x = bx1 + 26
    df.polygon([(bx1 + 6, by0 - 6), (tip_x + 28, by0 - 2), (bx1 - bevel + 12, by1 + 6), (bx1 - bevel + 2, by1 + 6)], fill=col_std)
    draw_four_point_star(df, tip_x + 12, by0 + 4, 24, 14, 0.28, col_br)

    # Subtle 25% / 50% / 75% micro measurement notches along bottom rail
    span = (bx1 - bevel) - bx0
    for frac in (0.25, 0.50, 0.75):
        nx = bx0 + span * frac
        notch_h = 16 if frac == 0.50 else 10
        df.line((nx, by1 + 6, nx, by1 + 6 + notch_h), fill=col_hi if frac == 0.50 else col_std, width=4)

    frame = apply_pewter_patina(frame, top_boost=16.0, seed=31)
    save_asset(
        downsample(frame, (tw, th)),
        "HUD/Bars/T_HUD_Bar_Frame_9Slice.png",
        manifest,
        "玩家战斗条氧化古铜极细外框（9px@1080p 槽高，25°刀锋收口 + 微刻度）",
        slice_margin="Left=24, Right=40, Top=10, Bottom=10",
    )

    # 2B. Bar Track + Fills + Mask (512x20 @2x -> 256x10 @1080p)
    fw, fh = 512, 20
    FW, FH = fw * S, fh * S
    poly_fill = katana_bar_poly(4, 4, FW - 4, FH - 4, 34)

    def make_bar_fill(c_dark: str, c_main: str, c_sheen: str, rel: str, role: str, seed: int, alpha_val: int = 255) -> None:
        mask_im = Image.new("L", (FW, FH), 0)
        ImageDraw.Draw(mask_im).polygon(poly_fill, fill=alpha_val)
        c0 = hex_rgb(c_sheen)
        c1 = hex_rgb(c_main)
        c2 = hex_rgb(c_dark)
        grad = np.zeros((FH, FW, 4), dtype=np.uint8)
        for y in range(FH):
            t = y / max(1, FH - 1)
            if t < 0.34:
                col = lerp_color(c0, c1, t / 0.34)
            else:
                col = lerp_color(c1, c2, (t - 0.34) / 0.66)
            grad[y, :, :3] = col
        # Subtle painterly horizontal sheen & gentle bright right leading edge
        xx = np.linspace(0.0, 1.0, FW, dtype=np.float32)[None, :]
        lead = np.power(np.clip((xx - 0.88) / 0.12, 0.0, 1.0), 2.0) * 28.0
        grad_f = grad.astype(np.float32)
        grad_f[:, :, :3] = np.clip(grad_f[:, :, :3] + lead[:, :, None], 0, 255)
        grad_f[:, :, 3] = np.asarray(mask_im, dtype=np.float32)
        im = apply_vellum_grain(Image.fromarray(grad_f.astype(np.uint8), "RGBA"), strength=3.4, seed=seed)
        save_asset(downsample(im, (fw, fh)), rel, manifest, role, slice_margin="Left=8, Right=18, Top=4, Bottom=4")

    make_bar_fill(p_surf["barEmptyTrack"], "#1B1A15", "#24231C", "HUD/Bars/T_HUD_Bar_Track_Empty.png", "玩家战斗条暗烟褐空槽底", 41, alpha_val=215)
    make_bar_fill(p_bar["hpFillDark"], p_bar["hpFillMain"], p_bar["hpFillSheen"], "HUD/Bars/T_HUD_Bar_Fill_HP.png", "生命值油画干血暗红填充条", 42)
    make_bar_fill("#8B7443", p_bar["hpGhostTrail"], "#D6BE82", "HUD/Bars/T_HUD_Bar_Fill_HPGhost.png", "扣血延迟暖赭金残影条", 43)
    make_bar_fill(p_bar["staminaFillDark"], p_bar["staminaFillMain"], p_bar["staminaFillSheen"], "HUD/Bars/T_HUD_Bar_Fill_Stamina.png", "耐力苍青松绿填充条", 44)
    make_bar_fill(p_bar["postureFillDark"], p_bar["postureFillMain"], p_bar["postureFillSheen"], "HUD/Bars/T_HUD_Bar_Fill_Posture.png", "架势氧化哑金填充条", 45)

    # Pure white bevel mask
    mask_only = Image.new("RGBA", (FW, FH), (0, 0, 0, 0))
    ImageDraw.Draw(mask_only).polygon(poly_fill, fill=(255, 255, 255, 255))
    save_asset(downsample(mask_only, (fw, fh)), "HUD/Bars/T_HUD_Bar_Fill_Mask.png", manifest, "25°刀锋斜切纯白蒙版（供后续 UI 材质用）", slice_margin="Left=8, Right=18, Top=4, Bottom=4")


# ---------------------------------------------------------------------------
# 3. BOSS BAR + ASYMMETRICAL CRESCENT-BLADE FINIALS
# ---------------------------------------------------------------------------
def build_boss_kit(tokens: dict, manifest: list[dict]) -> None:
    p_met = tokens["palette"]["metalChrome"]
    p_bar = tokens["palette"]["combatBars"]
    S = 4

    # Boss HP Frame (1024x36 @2x)
    tw, th = 1024, 36
    W, H = tw * S, th * S
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    col_std = hex_rgba(p_met["borderStandard"], 255)
    col_hi = hex_rgba(p_met["borderHighlight"], 255)
    col_br = hex_rgba(p_met["borderBrightTip"], 255)

    bx0, bx1, by0, by1 = 36, W - 36, 32, H - 32
    d.rectangle((bx0 - 8, by0 - 8, bx1 + 8, by1 + 8), fill=(10, 10, 8, 175))
    d.rectangle((bx0, by0, bx1, by1), fill=(0, 0, 0, 0))
    d.rectangle((bx0 - 4, by0 - 4, bx1 + 4, by1 + 4), outline=col_hi, width=6)
    d.rectangle((bx0 - 10, by0 - 10, bx1 + 10, by1 + 10), outline=col_std, width=3)
    # Center phase notch
    d.line((W / 2, by1 + 4, W / 2, by1 + 22), fill=col_br, width=5)
    draw_four_point_star(d, W / 2, by1 + 14, 14, 14, 0.30, col_br)
    im = apply_pewter_patina(im, top_boost=18.0, seed=51)
    save_asset(downsample(im, (tw, th)), "HUD/Boss/T_HUD_Boss_Frame_9Slice.png", manifest, "Boss 血条极细双轨古铜外框（带中央阶段微星刻痕）", slice_margin="Left=24, Right=24, Top=10, Bottom=10")

    # Boss HP Fill (1024x22 @2x)
    fw, fh = 1024, 22
    FW, FH = fw * S, fh * S
    c0, c1, c2 = hex_rgb(p_bar["bossHpFillSheen"]), hex_rgb(p_bar["bossHpFillMain"]), hex_rgb(p_bar["bossHpFillDark"])
    grad = np.zeros((FH, FW, 4), dtype=np.uint8)
    for y in range(FH):
        t = y / max(1, FH - 1)
        grad[y, :, :3] = lerp_color(c0, c1, t / 0.35) if t < 0.35 else lerp_color(c1, c2, (t - 0.35) / 0.65)
    grad[:, :, 3] = 255
    boss_fill = apply_vellum_grain(Image.fromarray(grad, "RGBA"), strength=3.6, seed=52)
    save_asset(downsample(boss_fill, (fw, fh)), "HUD/Boss/T_HUD_Boss_Fill_HP.png", manifest, "Boss 动脉暗血红填充条", slice_margin="Left=8, Right=8, Top=4, Bottom=4")

    # Boss Posture Track & Fill (640x14 @2x -> 320x7 @1080p)
    pw, ph = 640, 14
    PW, PH = pw * S, ph * S
    pt = Image.new("RGBA", (PW, PH), (0, 0, 0, 0))
    dpt = ImageDraw.Draw(pt)
    dpt.polygon([(20, 8), (PW - 20, 8), (PW - 6, PH / 2), (PW - 20, PH - 8), (20, PH - 8), (6, PH / 2)], fill=(18, 17, 13, 210), outline=col_std, width=4)
    save_asset(downsample(pt, (pw, ph)), "HUD/Boss/T_HUD_Boss_Posture_Track.png", manifest, "Boss 架势破防细槽底轨", slice_margin="Left=16, Right=16, Top=3, Bottom=3")

    pf_arr = np.zeros((PH, PW, 4), dtype=np.uint8)
    mask_pf = Image.new("L", (PW, PH), 0)
    ImageDraw.Draw(mask_pf).polygon([(24, 12), (PW - 24, 12), (PW - 10, PH / 2), (PW - 24, PH - 12), (24, PH - 12), (10, PH / 2)], fill=255)
    p0, p1, p2 = hex_rgb(p_bar["postureFillSheen"]), hex_rgb(p_bar["postureFillMain"]), hex_rgb(p_bar["postureFillDark"])
    for y in range(PH):
        t = y / max(1, PH - 1)
        pf_arr[y, :, :3] = lerp_color(p0, p1, t / 0.4) if t < 0.4 else lerp_color(p1, p2, (t - 0.4) / 0.6)
    # Gentle central flare (for center-out posture expansion)
    xx = np.abs(np.linspace(-1.0, 1.0, PW, dtype=np.float32))[None, :]
    flare = np.power(np.clip(1.0 - xx * 3.5, 0.0, 1.0), 2.0) * 34.0
    pf_f = pf_arr.astype(np.float32)
    pf_f[:, :, :3] = np.clip(pf_f[:, :, :3] + flare[:, :, None], 0, 255)
    pf_f[:, :, 3] = np.asarray(mask_pf, dtype=np.float32)
    save_asset(downsample(Image.fromarray(pf_f.astype(np.uint8), "RGBA"), (pw, ph)), "HUD/Boss/T_HUD_Boss_Posture_Fill.png", manifest, "Boss 氧化哑金架势填充条（中央微光）", slice_margin="Left=16, Right=16, Top=3, Bottom=3")

    # Original Asymmetrical Left Finial: Delicate Crescent-Embracing-Blade (128x96 @2x)
    lw, lh = 128, 96
    LW, LH = lw * S, lh * S
    lf = Image.new("RGBA", (LW, LH), (0, 0, 0, 0))
    dl = ImageDraw.Draw(lf)
    cy = LH / 2.0
    # Fine horizontal spear-blade entering from right edge
    dl.polygon([(64, cy), (LW, cy - 18), (LW, cy + 18)], fill=col_std)
    dl.polygon([(92, cy), (LW, cy - 10), (LW, cy + 10)], fill=col_hi)
    # Delicate waxing crescent hugging the blade
    cmask = Image.new("L", (LW, LH), 0)
    dcm = ImageDraw.Draw(cmask)
    dcm.ellipse((150, cy - 120, 390, cy + 120), fill=255)
    dcm.ellipse((196, cy - 112, 424, cy + 112), fill=0)
    clayer = Image.new("RGBA", (LW, LH), col_hi)
    clayer.putalpha(cmask)
    lf = Image.alpha_composite(lf, clayer)
    dl = ImageDraw.Draw(lf)
    # Fine accent ring + micro 4-point star
    dl.arc((122, cy - 146, 414, cy + 146), start=120, end=240, fill=col_std, width=5)
    draw_four_point_star(dl, 238, cy, 28, 34, 0.25, col_br)
    save_asset(downsample(apply_pewter_patina(lf, 18.0, 55), (lw, lh)), "HUD/Boss/T_HUD_Boss_Finial_Left.png", manifest, "Boss 血条左侧原创「新月抱刃」古铜端饰")

    # Original Asymmetrical Right Finial: Sleek Katana-Needle Spur + Micro Star (128x96 @2x)
    rf = Image.new("RGBA", (LW, LH), (0, 0, 0, 0))
    dr = ImageDraw.Draw(rf)
    dr.polygon([(0, cy - 18), (LW - 42, cy - 6), (LW - 12, cy), (LW - 72, cy + 14), (0, cy + 18)], fill=col_std)
    dr.polygon([(0, cy - 10), (LW - 52, cy - 3), (LW - 16, cy), (LW - 78, cy + 7), (0, cy + 10)], fill=col_hi)
    # Asymmetric angled crossguard ticks
    dr.line((110, cy - 58, 148, cy + 58), fill=col_hi, width=6)
    dr.line((136, cy - 38, 162, cy + 38), fill=col_std, width=4)
    draw_four_point_star(dr, 212, cy, 24, 30, 0.24, col_br)
    save_asset(downsample(apply_pewter_patina(rf, 18.0, 56), (lw, lh)), "HUD/Boss/T_HUD_Boss_Finial_Right.png", manifest, "Boss 血条右侧原创「孤刃星芒」古铜端饰")


# ---------------------------------------------------------------------------
# 4. HOTBAR & RARITY SLOTS: Strictly 256x256 Chamfered Crescent-Notch Frames
# ---------------------------------------------------------------------------
def build_hotbar_slots(tokens: dict, manifest: list[dict]) -> None:
    tw, th = 256, 256
    S = 4
    W, H = tw * S, th * S
    cx, cy = W / 2.0, H / 2.0

    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]

    def make_slot(
        mode: str,
        rel: str,
        role: str,
        seed: int,
        border_col: str | None = None,
        overlay_only: bool = False,
    ) -> None:
        im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        pad = 64
        cut = 44
        outer = chamfered_octagon_pts(pad, pad, W - pad, H - pad, cut)
        inner = chamfered_octagon_pts(pad + 22, pad + 22, W - pad - 22, H - pad - 22, cut - 8)

        if not overlay_only:
            # Soft shadow lip
            d = ImageDraw.Draw(im)
            d.polygon(chamfered_octagon_pts(pad - 10, pad - 10, W - pad + 10, H - pad + 10, cut + 4), fill=(8, 8, 6, 155))
            # Smoked olive-umber translucent interior
            fill_hex = p_surf["slotInteriorHover"] if mode == "hover" else p_surf["slotInterior"]
            fill_alpha = 185 if mode == "disabled" else 222
            d.polygon(outer, fill=hex_rgba(fill_hex, fill_alpha))

            # Radial interior shading (dark edge vignette OR Elden warm olive-ochre inner sheen for selected!)
            arr = np.asarray(im).astype(np.float32)
            yy, xx = np.indices((H, W))
            r_norm = np.sqrt(((xx - cx) / (W / 2 - pad)) ** 2 + ((yy - cy) / (H / 2 - pad)) ** 2)
            inside = arr[:, :, 3] > 160

            if mode == "selected":
                # Authentic Elden Ring warm olive-ochre inner edge sheen (#53513F -> #6B664F), ZERO neon!
                sheen = np.clip((r_norm - 0.35) / 0.75, 0.0, 1.0) ** 1.6
                s0 = np.array(hex_rgb(p_surf["slotInteriorSelectedInner"]), dtype=np.float32)
                s1 = np.array(hex_rgb(p_surf["slotInteriorSelectedEdge"]), dtype=np.float32)
                blend = s0 * (1.0 - sheen[:, :, None]) + s1 * sheen[:, :, None]
                # Blend subtly over dark interior so icons stay crisp
                w_sel = 0.42 + sheen[:, :, None] * 0.45
                arr[inside, :3] = arr[inside, :3] * (1.0 - w_sel[inside]) + blend[inside] * w_sel[inside]
            else:
                # Subtle classic vertical & radial depth
                vig = np.clip(r_norm * 0.55, 0.0, 0.55)
                arr[inside, :3] = np.clip(arr[inside, :3] * (1.08 - vig[inside, None] * 0.45), 0, 255)

            im = apply_vellum_grain(Image.fromarray(arr.astype(np.uint8), "RGBA"), strength=4.2, seed=seed)

        # Metalwork layer (double oxidized hairline + original inner crescent corner notches!)
        metal = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)

        if border_col is not None:
            c_out = hex_rgba(border_col, 250)
            c_in = hex_rgba(border_col, 165)
            c_tip = hex_rgba(border_col, 255)
        elif mode == "selected":
            c_out = hex_rgba(p_met["borderHighlight"], 255)
            c_in = hex_rgba(p_met["borderStandard"], 230)
            c_tip = hex_rgba(p_met["borderBrightTip"], 255)
        elif mode == "hover":
            c_out = hex_rgba("#76715D", 255)
            c_in = hex_rgba(p_met["borderStandard"], 195)
            c_tip = hex_rgba(p_met["borderHighlight"], 255)
        elif mode == "disabled":
            c_out = hex_rgba(p_met["borderMuted"], 180)
            c_in = hex_rgba(p_met["borderMuted"], 110)
            c_tip = hex_rgba(p_met["borderMuted"], 160)
        else:
            c_out = hex_rgba(p_met["borderStandard"], 240)
            c_in = hex_rgba(p_met["borderMuted"], 190)
            c_tip = hex_rgba(p_met["borderHighlight"], 220)

        w_out = 9 if mode == "selected" or overlay_only else 7
        dm.polygon(outer, outline=c_out, width=w_out)
        dm.polygon(inner, outline=c_in, width=4)

        # Original signature: microscopic crescent-cut inner corner arcs + crisp corner ticks
        corner_centers = [
            (pad + 18, pad + 18, 0, 90),
            (W - pad - 18, pad + 18, 90, 180),
            (W - pad - 18, H - pad - 18, 180, 270),
            (pad + 18, H - pad - 18, 270, 360),
        ]
        for ccx, ccy, a0, a1 in corner_centers:
            r_arc = 44
            dm.arc((ccx - r_arc, ccy - r_arc, ccx + r_arc, ccy + r_arc), start=a0, end=a1, fill=c_tip, width=6)

        # Subtle center-edge pins (top/bottom)
        if mode == "selected":
            # Single whisper-soft mist-teal 4-point star pip at top-center + oxidized bottom pin
            draw_four_point_star(dm, cx, pad, 24, 30, 0.28, hex_rgba(p_an["lunarMistTeal"], 235))
            draw_four_point_star(dm, cx, pad, 12, 16, 0.30, hex_rgba(p_an["lunarIvoryGlow"], 245))
            draw_four_point_star(dm, cx, H - pad, 16, 16, 0.32, c_tip)
        elif overlay_only:
            # Rarity bottom diamond accent notch (clean, subtle, non-obstructive)
            draw_four_point_star(dm, cx, H - pad, 24, 18, 0.32, c_tip)
            dm.line((cx - 120, H - pad, cx + 120, H - pad), fill=c_tip, width=8)
        else:
            dm.ellipse((cx - 7, pad - 7, cx + 7, pad + 7), fill=c_tip)
            dm.ellipse((cx - 7, H - pad - 7, cx + 7, H - pad + 7), fill=c_tip)

        metal = apply_pewter_patina(metal, top_boost=15.0, seed=seed + 100)
        final = Image.alpha_composite(im, metal)
        save_asset(
            downsample(final, (tw, th)),
            rel,
            manifest,
            role,
            slice_margin="Left=36, Right=36, Top=36, Bottom=36",
        )

    make_slot("normal", "HUD/Hotbar/T_HUD_Slot_Normal.png", "快捷栏/背包通用八角弯月暗石槽（常态）", 61)
    make_slot("hover", "HUD/Hotbar/T_HUD_Slot_Hover.png", "快捷栏/背包通用暗石槽（悬停态）", 62)
    make_slot("selected", "HUD/Hotbar/T_HUD_Slot_Selected.png", "快捷栏/背包选中态（法环暖赭内晕 + 顶部月雾微星，零霓虹）", 63)
    make_slot("disabled", "HUD/Hotbar/T_HUD_Slot_Disabled.png", "快捷栏/背包禁用或未开放占位暗槽", 64)

    for idx, (rk, rlabel) in enumerate(
        [
            ("common", "普通·氧化银灰"),
            ("uncommon", "精良·苍玉松绿"),
            ("rare", "稀有·月雾灰青"),
            ("epic", "史诗·暮烟紫褐"),
            ("legendary", "传说·古旧哑金"),
        ]
    ):
        make_slot(
            "rarity",
            f"HUD/Hotbar/T_HUD_Slot_Rarity_{rk.capitalize()}.png",
            f"低饱和稀有度透明叠加框（{rlabel}）",
            70 + idx,
            border_col=tokens["palette"]["rarity"][rk],
            overlay_only=True,
        )

    # External keybind plate underneath hotbar slot (64x44 @2x — exact L/R AND T/B symmetry, zero ringing!)
    kw, kh = 64, 44
    KW, KH = kw * S, kh * S
    kb = Image.new("RGBA", (KW, KH), (0, 0, 0, 0))
    dk = ImageDraw.Draw(kb)
    pts = chamfered_octagon_pts(16, 12, KW - 17, KH - 13, 16)
    dk.polygon(pts, fill=hex_rgba(p_surf["hudSmoke"], 220))
    dk.polygon(pts, outline=hex_rgba(p_met["borderHighlight"], 240), width=6)
    kb_ds = downsample(apply_pewter_patina(kb, 10.0, 79), (kw, kh))
    kba = np.asarray(kb_ds).copy()
    kba[kba[:, :, 3] < 8, 3] = 0
    # Enforce exact horizontal AND vertical symmetry on alpha (LR max_diff == 0 AND TB max_diff == 0!)
    a_sym = kba[:, :, 3].astype(np.float32)
    a_sym = 0.5 * (a_sym + a_sym[:, ::-1])
    a_sym = 0.5 * (a_sym + a_sym[::-1, :])
    a_sym[a_sym < 8.0] = 0.0
    kba[:, :, 3] = np.clip(np.round(a_sym), 0, 255).astype(np.uint8)
    save_asset(bleed_transparent_rgb(Image.fromarray(kba, "RGBA"), 4), "HUD/Hotbar/T_HUD_Slot_KeyBadge.png", manifest, "快捷栏底部外置序号小铭牌（1–5 用，四向完全对称、零遮挡图标）", slice_margin="Left=12, Right=12, Top=8, Bottom=8")


# ---------------------------------------------------------------------------
# 5. INTERACT RIBBON, KEYCAP, QUEST TRACKER RIBBON, DIVIDERS, COMPASS, RETICLES
# ---------------------------------------------------------------------------
def make_feathered_ribbon(
    tw: int,
    th: int,
    bg_hex: str,
    bg_alpha: float,
    line_hex: str,
    fade_left: float,
    fade_right: float,
    center_notch: bool,
    left_spine: bool,
    seed: int,
) -> Image.Image:
    S = 2
    W, H = tw * S, th * S
    yy, xx = np.indices((H, W), dtype=np.float32)
    xn = xx / max(1.0, W - 1.0)

    # Horizontal smoothstep feather
    h_mask = smoothstep(0.0, fade_left, xn) * smoothstep(1.0, 1.0 - fade_right, xn)
    # Soft vertical edge inside top/bottom rail
    pad_y = 14.0
    v_mask = smoothstep(pad_y - 4.0, pad_y + 4.0, yy) * smoothstep(H - pad_y + 4.0, H - pad_y - 4.0, yy)

    arr = np.zeros((H, W, 4), dtype=np.float32)
    br, bg, bb = hex_rgb(bg_hex)
    arr[:, :, 0] = br
    arr[:, :, 1] = bg
    arr[:, :, 2] = bb
    arr[:, :, 3] = h_mask * v_mask * (bg_alpha * 255.0)
    im = apply_vellum_grain(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA"), strength=3.0, seed=seed)

    # Fading top & bottom 1px oxidized pewter hairlines (NO left/right closed box borders!)
    lr, lg, lb = hex_rgb(line_hex)
    line_arr = np.zeros((H, W, 4), dtype=np.float32)
    line_fade = smoothstep(0.02, fade_left * 1.15, xn) * smoothstep(0.98, 1.0 - fade_right * 1.15, xn)
    top_y = int(pad_y)
    bot_y = int(H - pad_y)
    for y_row, strength in ((top_y, 0.92), (top_y + 1, 0.45), (bot_y, 0.65), (bot_y - 1, 0.30)):
        line_arr[y_row, :, 0] = lr
        line_arr[y_row, :, 1] = lg
        line_arr[y_row, :, 2] = lb
        line_arr[y_row, :, 3] = np.maximum(line_arr[y_row, :, 3], line_fade[y_row] * strength * 255.0)

    lines_im = Image.fromarray(np.clip(line_arr, 0, 255).astype(np.uint8), "RGBA")
    out = Image.alpha_composite(im, lines_im)
    d = ImageDraw.Draw(out)

    if center_notch:
        cx = W / 2.0
        draw_four_point_star(d, cx, top_y, 12, 8, 0.32, (lr, lg, lb, 235))
        draw_four_point_star(d, cx, bot_y, 9, 6, 0.32, (lr, lg, lb, 185))

    if left_spine:
        # Subtle fading vertical left pewter spine for Quest Tracker strip
        sx = int(W * 0.03)
        for y in range(top_y + 6, bot_y - 5):
            vt = 1.0 - abs((y - H / 2.0) / max(1.0, (bot_y - top_y) / 2.0))
            a = int(np.clip(vt * 235, 0, 235))
            d.line((sx, y, sx + 2, y), fill=(lr, lg, lb, a))

    return downsample(out, (tw, th))


def build_overlays_and_reticles(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    p_ty = tokens["palette"]["typography"]
    S = 4

    # 5A. Borderless Feathered Interact Ribbon (640x96 @2x)
    interact_rib = make_feathered_ribbon(
        640, 96, p_surf["hudSmoke"], 0.84, p_met["borderHighlight"],
        fade_left=0.20, fade_right=0.20, center_notch=True, left_spine=False, seed=81,
    )
    save_asset(interact_rib, "HUD/Interact/T_HUD_Interact_Ribbon.png", manifest, "法环风左右羽化黑烟交互提示底带（无竖边 + 中央微星扣）", slice_margin="DrawAs=Image（含居中微星扣，建议保持完整比例或宽屏水平居中；若需拉伸可改做无星扣版 9-Slice）")

    # 5B. Chamfered Dark-Stone Keycap Square (96x96 @2x)
    kw, kh = 96, 96
    KW, KH = kw * S, kh * S
    kc = Image.new("RGBA", (KW, KH), (0, 0, 0, 0))
    dk = ImageDraw.Draw(kc)
    pts_o = chamfered_octagon_pts(32, 32, KW - 32, KH - 32, 30)
    pts_i = chamfered_octagon_pts(48, 48, KW - 48, KH - 48, 22)
    dk.polygon(chamfered_octagon_pts(24, 24, KW - 24, KH - 24, 34), fill=(8, 8, 6, 165))
    dk.polygon(pts_o, fill=hex_rgba("#22211B", 242))
    kc = apply_vellum_grain(kc, 4.0, 82)
    km = Image.new("RGBA", (KW, KH), (0, 0, 0, 0))
    dkm = ImageDraw.Draw(km)
    dkm.polygon(pts_o, outline=hex_rgba(p_met["borderHighlight"], 255), width=8)
    dkm.polygon(pts_i, outline=hex_rgba(p_met["borderStandard"], 190), width=4)
    draw_four_point_star(dkm, KW / 2, 32, 12, 10, 0.30, hex_rgba(p_met["borderBrightTip"], 230))
    kc = Image.alpha_composite(kc, apply_pewter_patina(km, 14.0, 83))
    save_asset(downsample(kc, (kw, kh)), "HUD/Interact/T_HUD_Keycap_Square.png", manifest, "切角暗石氧化金键帽底框（[E]/[I]/[J]/[O] 通用，不烘死字母）", slice_margin="Left=22, Right=22, Top=22, Bottom=22")

    # 5C. Slim Feathered Quest Tracker Ribbon (640x128 @2x)
    quest_rib = make_feathered_ribbon(
        640, 128, p_surf["hudSmoke"], 0.78, p_met["dividerRule"],
        fade_left=0.05, fade_right=0.22, center_notch=False, left_spine=True, seed=84,
    )
    save_asset(quest_rib, "HUD/QuestTracker/T_HUD_Quest_Ribbon.png", manifest, "右上角轻量化羽化黑烟任务追踪底带（左细脊线、右自然渐隐）", slice_margin="Left=36, Right=140, Top=18, Bottom=18")

    # 5D. Quest Star Pins (48x48 @2x)
    for is_active, fname, desc in (
        (True, "HUD/QuestTracker/T_HUD_Quest_StarPin_Active.png", "进行中任务目标微星菱标记（羊皮银 + 月雾灰青芯）"),
        (False, "HUD/QuestTracker/T_HUD_Quest_StarPin_Done.png", "已完成任务目标镂空氧化灰菱标记"),
    ):
        pw, ph = 48, 48
        PW, PH = pw * S, ph * S
        pin = Image.new("RGBA", (PW, PH), (0, 0, 0, 0))
        dp = ImageDraw.Draw(pin)
        c = PW / 2.0
        if is_active:
            draw_four_point_star(dp, c, c, 66, 66, 0.28, hex_rgba(p_ty["titleGold"], 245))
            draw_four_point_star(dp, c, c, 34, 34, 0.34, hex_rgba(p_an["lunarMistTeal"], 235))
            draw_four_point_star(dp, c, c, 16, 16, 0.40, hex_rgba(p_an["lunarIvoryGlow"], 255))
        else:
            dp.polygon([(c, c - 46), (c + 46, c), (c, c + 46), (c - 46, c)], outline=hex_rgba(p_met["borderStandard"], 210), width=10)
        save_asset(downsample(pin, (pw, ph)), fname, manifest, desc)

    # 5E. Crescent-Star Hairline Divider (512x24 @2x)
    dw, dh = 512, 24
    DW, DH = dw * 2, dh * 2
    div_arr = np.zeros((DH, DW, 4), dtype=np.float32)
    xx = np.linspace(0.0, 1.0, DW, dtype=np.float32)
    fade = smoothstep(0.0, 0.26, xx) * smoothstep(1.0, 0.74, xx)
    lr, lg, lb = hex_rgb(p_met["borderHighlight"])
    cy = DH // 2
    div_arr[cy - 1:cy + 1, :, 0] = lr
    div_arr[cy - 1:cy + 1, :, 1] = lg
    div_arr[cy - 1:cy + 1, :, 2] = lb
    div_arr[cy - 1:cy + 1, :, 3] = fade * 225.0
    div_im = Image.fromarray(np.clip(div_arr, 0, 255).astype(np.uint8), "RGBA")
    dd = ImageDraw.Draw(div_im)
    draw_four_point_star(dd, DW / 2, cy, 18, 12, 0.28, hex_rgba(p_met["borderBrightTip"], 245))
    dd.arc((DW / 2 - 22, cy - 14, DW / 2 + 22, cy + 14), start=130, end=230, fill=hex_rgba(p_met["borderHighlight"], 210), width=2)
    dd.arc((DW / 2 - 22, cy - 14, DW / 2 + 22, cy + 14), start=-50, end=50, fill=hex_rgba(p_met["borderHighlight"], 210), width=2)
    save_asset(downsample(div_im, (dw, dh)), "HUD/QuestTracker/T_HUD_Divider_CrescentRule.png", manifest, "两端羽化氧化古铜星月细分隔线（全菜单通用）", slice_margin="DrawAs=Image（含居中星月纹章，建议等比缩放或按需定宽显示）")

    # 5F. Top Compass Fading Hairline Rule (1024x32 @2x) & Marker (48x48 @2x)
    cw, ch = 1024, 32
    CW, CH = cw * 2, ch * 2
    comp_arr = np.zeros((CH, CW, 4), dtype=np.float32)
    xx = np.linspace(0.0, 1.0, CW, dtype=np.float32)
    cfade = smoothstep(0.0, 0.22, xx) * smoothstep(1.0, 0.78, xx)
    cy = int(CH * 0.65)
    comp_arr[cy - 1:cy + 1, :, 0] = lr
    comp_arr[cy - 1:cy + 1, :, 1] = lg
    comp_arr[cy - 1:cy + 1, :, 2] = lb
    comp_arr[cy - 1:cy + 1, :, 3] = cfade * 215.0
    comp_im = Image.fromarray(np.clip(comp_arr, 0, 255).astype(np.uint8), "RGBA")
    dc = ImageDraw.Draw(comp_im)
    # Center vertical notch & micro star
    dc.line((CW / 2, cy - 14, CW / 2, cy + 10), fill=hex_rgba(p_met["borderBrightTip"], 235), width=2)
    draw_four_point_star(dc, CW / 2, cy - 18, 8, 8, 0.30, hex_rgba(p_ty["titleGold"], 230))
    save_asset(downsample(comp_im, (cw, ch)), "HUD/Compass/T_HUD_Compass_Rule.png", manifest, "法环风顶部无底框 1px 羽化罗盘细线", slice_margin="DrawAs=Image（含居中方向刻度与微星，建议整条定宽显示）")

    cm = Image.new("RGBA", (48 * S, 48 * S), (0, 0, 0, 0))
    dcm = ImageDraw.Draw(cm)
    c = 24 * S
    dcm.polygon([(c, c - 56), (c + 38, c), (c, c + 56), (c - 38, c)], fill=hex_rgba(p_ty["titleGold"], 235), outline=(14, 14, 10, 220), width=6)
    dcm.polygon([(c, c - 26), (c + 18, c), (c, c + 26), (c - 18, c)], fill=hex_rgba(p_surf["hudSmoke"], 220))
    save_asset(downsample(cm, (48, 48)), "HUD/Compass/T_HUD_Compass_Marker_Quest.png", manifest, "罗盘目标点古铜菱形标")

    # 5G. Two-State Lock-On Reticles
    # Standard Lock (128x128 @2x): exact 4-way mirror symmetry about true center (63.5, 63.5)
    rw, rh = 128, 128
    RW, RH = rw * S, rh * S
    rc = (RW - 1) / 2.0  # exact geometric center = 255.5 for indices 0..511!
    # Alpha-only blurred shadow behind pinpoint (exact symmetric center)
    shad_a = Image.new("L", (RW, RH), 0)
    ImageDraw.Draw(shad_a).ellipse((rc - 45.5, rc - 45.5, rc + 45.5, rc + 45.5), fill=95)
    shad_a = shad_a.filter(ImageFilter.GaussianBlur(radius=14))
    sa = np.asarray(shad_a).copy()
    sa[sa < 6] = 0
    r1 = Image.new("RGBA", (RW, RH), (16, 15, 12, 255))
    r1.putalpha(Image.fromarray(sa, "L"))
    # Crisp ring + exact pixel-symmetric cardinal rectangles centered at 255.5 (indices 252..259 -> exact 63..64 @2x!)
    fg1 = Image.new("RGBA", (RW, RH), (0, 0, 0, 0))
    dr1 = ImageDraw.Draw(fg1)
    ring_r = 147.5
    for a0, a1 in ((18, 72), (108, 162), (198, 252), (288, 342)):
        dr1.arc((rc - ring_r, rc - ring_r, rc + ring_r, rc + ring_r), start=a0, end=a1, fill=hex_rgba(p_an["lunarMistTeal"], 175), width=6)
    col_tick = hex_rgba(p_ty["titleGold"], 225)
    # Exact mirror indices around 255.5: [80..131] <-> [380..431] (511-80=431, 511-131=380!), thickness [252..259] (511-252=259!)
    dr1.rectangle((252, 80, 259, 131), fill=col_tick)   # TOP
    dr1.rectangle((252, 380, 259, 431), fill=col_tick)  # BOTTOM
    dr1.rectangle((80, 252, 131, 259), fill=col_tick)   # LEFT
    dr1.rectangle((380, 252, 431, 259), fill=col_tick)  # RIGHT
    dr1.ellipse((rc - 35.5, rc - 35.5, rc + 35.5, rc + 35.5), fill=(18, 17, 13, 215))
    dr1.ellipse((rc - 25.5, rc - 25.5, rc + 25.5, rc + 25.5), fill=hex_rgba(p_an["lunarIvoryGlow"], 255))
    r1 = Image.alpha_composite(r1, fg1)
    r1_ds = downsample(r1, (rw, rh))
    # Guarantee mathematically exact 0-diff L/R and T/B alpha & RGB symmetry about (63.5, 63.5)
    r1a = np.asarray(r1_ds).astype(np.float32)
    r1a = 0.25 * (r1a + r1a[:, ::-1, :] + r1a[::-1, :, :] + r1a[::-1, ::-1, :])
    r1a[r1a[:, :, 3] < 6.0, 3] = 0.0
    save_asset(bleed_transparent_rgb(Image.fromarray(np.clip(np.round(r1a), 0, 255).astype(np.uint8), "RGBA"), 4), "HUD/Reticle/T_HUD_Reticle_Lock_Standard.png", manifest, "常规锁定准星（四向刻度与圆环零误差完全中心对称 + 法环暖白圆芯）")

    # Executable / Stagger Lock (192x192 @2x): alpha-only gold radial glow (ZERO muddy olive outer ring!)
    ew, eh = 192, 192
    EW, EH = ew * S, eh * S
    ec = EW / 2.0
    aura_a = Image.new("L", (EW, EH), 0)
    ImageDraw.Draw(aura_a).ellipse((ec - 170, ec - 170, ec + 170, ec + 170), fill=115)
    aura_a = aura_a.filter(ImageFilter.GaussianBlur(radius=38))
    aa = np.asarray(aura_a).copy()
    aa[aa < 8] = 0
    r2 = Image.new("RGBA", (EW, EH), hex_rgba("#D8C18A", 255))
    r2.putalpha(Image.fromarray(aa, "L"))
    fg2 = Image.new("RGBA", (EW, EH), (0, 0, 0, 0))
    dr2 = ImageDraw.Draw(fg2)
    rr = 245
    for a0, a1 in ((12, 78), (102, 168), (192, 258), (282, 348)):
        dr2.arc((ec - rr, ec - rr, ec + rr, ec + rr), start=a0, end=a1, fill=hex_rgba(p_an["executableGold"], 240), width=8)
    diag_r = 210
    for ang in (45, 135, 225, 315):
        rad = math.radians(ang)
        tip = (ec + math.cos(rad) * diag_r, ec + math.sin(rad) * diag_r)
        perp = rad + math.pi / 2.0
        s1 = (ec + math.cos(perp) * 18, ec + math.sin(perp) * 18)
        s2 = (ec - math.cos(perp) * 18, ec - math.sin(perp) * 18)
        dr2.polygon([tip, s1, (ec, ec), s2], fill=hex_rgba(p_an["lunarMistTeal"], 205))
    draw_four_point_star(dr2, ec, ec, 290, 290, 0.14, hex_rgba(p_an["executableGold"], 250))
    draw_four_point_star(dr2, ec, ec, 165, 165, 0.22, hex_rgba(p_an["lunarIvoryGlow"], 255))
    r2 = Image.alpha_composite(r2, fg2)
    r2_ds = downsample(r2, (ew, eh))
    r2a = np.asarray(r2_ds).copy()
    r2a[r2a[:, :, 3] < 6, 3] = 0
    save_asset(bleed_transparent_rgb(Image.fromarray(r2a, "RGBA"), 4), "HUD/Reticle/T_HUD_Reticle_Lock_Executable.png", manifest, "可处决/破防锁定准星（纯金 Alpha 晕光，浅/深底零脏边零噪点）")


def main() -> None:
    tokens = json.loads(TOKENS_PATH.read_text(encoding="utf-8"))
    manifest: list[dict] = []

    build_astral_seal(tokens, manifest)
    build_player_bars(tokens, manifest)
    build_boss_kit(tokens, manifest)
    build_hotbar_slots(tokens, manifest)
    build_overlays_and_reticles(tokens, manifest)

    manifest_path = UI_ROOT / "hud_kit_manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Generated {len(manifest)} native-alpha 2x HUD kit PNGs -> {UI_ROOT / 'HUD'}")
    for entry in manifest:
        print(f"  {entry['path']}  {entry['size'][0]}x{entry['size'][1]}  softEdge={entry['softEdgePixels']}")


if __name__ == "__main__":
    main()
