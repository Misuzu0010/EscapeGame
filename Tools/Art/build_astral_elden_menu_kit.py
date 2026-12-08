"""EscapeGame UI v2 —《星月断章》菜单 / 背包 / 角色属性 / 对话 / 任务日志 2x 原生透明 PNG 套件生成器。

严格复用 SourceArt/UI_v2/design_tokens.json 作为唯一配色与材质真源，并与第一套战斗 HUD 套件共享：
- 暖橄榄炭石基底（#24231D / #181713 / #151410）+ 羊皮矿物微颗粒
- 低饱和氧化锡古铜双线框（#3C3B34 / #5C5846 / #8A846E / #B2A789）+ 纵横向刷丝氧化质感
- 法环暖赭内晕选中态（#53513F -> #6B664F）+ 极克制月雾灰青（#7CA8AE）激活点睛（零冷蓝/零荧光）
- 原创几何语法：八角切角、内弯月微缺口、25° 太刀刀锋斜切、微型四芒星扣
- 工程铁律：4x 超采样渲染、先扩色后分离缩放（杜绝白边/暗边）、严格四向偶像素对称、9-Slice 安全边距清单

用法：python Tools/Art/build_astral_elden_menu_kit.py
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


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    denom = edge1 - edge0
    if abs(denom) < 1e-6:
        return np.zeros_like(x, dtype=np.float32)
    t = np.clip((x - edge0) / denom, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bleed_transparent_rgb(img: Image.Image, iterations: int = 8) -> Image.Image:
    """向全透明外缘扩散干净前景色 RGB，防止 UE 双线性滤波缩放时采到黑边或白边。"""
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
        rgb_f = arr[:, :, :3].astype(np.float32) * known[:, :, None]
        cnt = known.astype(np.float32)
        acc_rgb = np.zeros_like(rgb_f)
        acc_cnt = np.zeros_like(cnt)
        padded_rgb = np.pad(rgb_f, ((1, 1), (1, 1), (0, 0)), mode="edge")
        padded_cnt = np.pad(cnt, ((1, 1), (1, 1)), mode="edge")
        for dy in range(3):
            for dx in range(3):
                acc_rgb += padded_rgb[dy : dy + h, dx : dx + w]
                acc_cnt += padded_cnt[dy : dy + h, dx : dx + w]
        safe_cnt = np.maximum(acc_cnt[ys, xs], 1.0)[:, None]
        arr[ys, xs, :3] = np.clip(np.round(acc_rgb[ys, xs] / safe_cnt), 0, 255).astype(np.uint8)
        known = expanded
    return Image.fromarray(arr, "RGBA")


def clean_downsample(
    img: Image.Image,
    target_size: tuple[int, int],
    *,
    sym_lr: bool = False,
    sym_tb: bool = False,
    sym_rgba_lr: bool = False,
    sym_rgba_tb: bool = False,
    alpha_floor: int = 5,
) -> Image.Image:
    """无白边/暗边分离缩放：先外扩前景 RGB，再分别缩放 RGB 与 Alpha，可选四向严格对称。"""
    bled = bleed_transparent_rgb(img.convert("RGBA"), iterations=10)
    rgb_ds = bled.convert("RGB").resize(target_size, Image.Resampling.LANCZOS)
    a_ds = bled.split()[3].resize(target_size, Image.Resampling.BILINEAR)
    arr = np.dstack([np.asarray(rgb_ds), np.asarray(a_ds)]).astype(np.float32)

    if sym_rgba_lr:
        arr = 0.5 * (arr + arr[:, ::-1, :])
    elif sym_lr:
        arr[:, :, 3] = 0.5 * (arr[:, :, 3] + arr[:, ::-1, 3])

    if sym_rgba_tb:
        arr = 0.5 * (arr + arr[::-1, :, :])
    elif sym_tb:
        arr[:, :, 3] = 0.5 * (arr[:, :, 3] + arr[::-1, :, 3])

    arr[arr[:, :, 3] < float(alpha_floor), 3] = 0.0
    out = Image.fromarray(np.clip(np.round(arr), 0, 255).astype(np.uint8), "RGBA")
    return bleed_transparent_rgb(out, iterations=6)


def apply_vellum_grain(img: Image.Image, strength: float = 3.6, seed: int = 42) -> Image.Image:
    arr = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = arr.shape[:2]
    rng = np.random.default_rng(seed)
    fine = rng.normal(0.0, strength, (h, w))
    coarse = np.asarray(
        Image.fromarray(
            np.clip(rng.normal(128.0, 20.0, (max(2, h // 4), max(2, w // 4))), 0, 255).astype(np.uint8)
        ).resize((w, h), Image.Resampling.BILINEAR)
    ).astype(np.float32) - 128.0
    grain = fine * 0.62 + (coarse / 20.0) * strength * 0.62
    mask = (arr[:, :, 3] / 255.0)[:, :, None]
    tint = np.array([1.05, 1.00, 0.88], dtype=np.float32)[None, None, :]
    arr[:, :, :3] = np.clip(arr[:, :, :3] + grain[:, :, None] * tint * mask, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def apply_pewter_patina(img: Image.Image, top_boost: float = 15.0, seed: int = 77) -> Image.Image:
    arr = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = arr.shape[:2]
    rng = np.random.default_rng(seed)
    yy = np.linspace(1.0, -0.8, h, dtype=np.float32)[:, None]
    xx = np.linspace(0.0, math.pi * 2.5, w, dtype=np.float32)[None, :]
    patina = np.sin(xx) * 5.0 + np.cos(xx * 2.1 + 0.6) * 3.5
    streak = rng.normal(0.0, 2.0, (h, max(2, w // 6)))
    streak = np.asarray(
        Image.fromarray(np.clip(128.0 + streak * 8.0, 0, 255).astype(np.uint8))
        .resize((w, h), Image.Resampling.BILINEAR)
    ).astype(np.float32) - 128.0
    delta = yy * top_boost + patina + streak * 0.14
    mask = (arr[:, :, 3] > 8).astype(np.float32)[:, :, None]
    tint = np.array([1.04, 1.00, 0.88], dtype=np.float32)[None, None, :]
    arr[:, :, :3] = np.clip(arr[:, :, :3] + delta[:, :, None] * tint * mask, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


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


def save_asset(
    img: Image.Image,
    rel_path: str,
    manifest: list[dict],
    role: str,
    slice_margin: str = "DrawAs=Image",
) -> None:
    out_path = UI_ROOT / rel_path
    out_path.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_path)
    arr = np.asarray(img.convert("RGBA"))
    a = arr[:, :, 3]
    soft = int(((a > 0) & (a < 255)).sum())
    manifest.append(
        {
            "path": rel_path,
            "size": [img.size[0], img.size[1]],
            "role": role,
            "sliceMargin": slice_margin,
            "softEdgePixels": soft,
        }
    )


def apply_ochre_inner_sheen(
    base_img: Image.Image,
    p_surf: dict,
    pad_x: float,
    pad_y: float,
    strength: float = 0.52,
    edge_bias: float = 0.42,
    min_alpha: float = 120.0,
) -> Image.Image:
    """法环原版暖赭石内晕（#53513F -> #6B664F），绝无霓虹发光。"""
    arr = np.asarray(base_img.convert("RGBA")).astype(np.float32)
    h, w = arr.shape[:2]
    yy, xx = np.indices((h, w), dtype=np.float32)
    cx, cy = (w - 1) / 2.0, (h - 1) / 2.0
    rx = max(1.0, w / 2.0 - pad_x)
    ry = max(1.0, h / 2.0 - pad_y)
    # Rectangular Chebyshev-blended distance for uniform panel/button border glow
    dx = np.abs(xx - cx) / rx
    dy = np.abs(yy - cy) / ry
    r_box = np.clip(np.maximum(dx, dy) * 0.72 + np.sqrt(dx * dx + dy * dy) * 0.28, 0.0, 1.2)
    sheen = np.clip((r_box - edge_bias) / (1.0 - edge_bias), 0.0, 1.0) ** 1.45
    inside = arr[:, :, 3] > min_alpha
    s0 = np.array(hex_rgb(p_surf["slotInteriorSelectedInner"]), dtype=np.float32)
    s1 = np.array(hex_rgb(p_surf["slotInteriorSelectedEdge"]), dtype=np.float32)
    blend = s0 * (1.0 - sheen[:, :, None]) + s1 * sheen[:, :, None]
    w_sel = (0.28 + sheen * strength)[:, :, None]
    arr[inside, :3] = arr[inside, :3] * (1.0 - w_sel[inside]) + blend[inside] * w_sel[inside]
    return Image.fromarray(np.clip(np.round(arr), 0, 255).astype(np.uint8), "RGBA")


def draw_crescent_corner_brackets(
    dm: ImageDraw.ImageDraw,
    x0: float,
    y0: float,
    x1: float,
    y1: float,
    cut: float,
    arm: float,
    col_hi: tuple[int, int, int, int],
    col_tip: tuple[int, int, int, int],
    width: int = 6,
) -> None:
    """《星月断章》专属八角弯月护角金属构件（四角完全对称，安全落于 9-Slice 四角区）。"""
    # Four corner arcs hugging inner chamfer + short L-spurs
    r = cut * 1.15
    corners = [
        (x0 + cut * 0.45, y0 + cut * 0.45, 0, 90),
        (x1 - cut * 0.45, y0 + cut * 0.45, 90, 180),
        (x1 - cut * 0.45, y1 - cut * 0.45, 180, 270),
        (x0 + cut * 0.45, y1 - cut * 0.45, 270, 360),
    ]
    for ccx, ccy, a0, a1 in corners:
        dm.arc((ccx - r, ccy - r, ccx + r, ccy + r), start=a0, end=a1, fill=col_tip, width=max(3, width - 1))

    # Crisp corner reinforcement rails
    # Top-left
    dm.line((x0 + cut, y0, x0 + cut + arm, y0), fill=col_tip, width=width)
    dm.line((x0, y0 + cut, x0, y0 + cut + arm), fill=col_tip, width=width)
    # Top-right
    dm.line((x1 - cut - arm, y0, x1 - cut, y0), fill=col_tip, width=width)
    dm.line((x1, y0 + cut, x1, y0 + cut + arm), fill=col_tip, width=width)
    # Bottom-left
    dm.line((x0 + cut, y1, x0 + cut + arm, y1), fill=col_tip, width=width)
    dm.line((x0, y1 - cut - arm, x0, y1 - cut), fill=col_tip, width=width)
    # Bottom-right
    dm.line((x1 - cut - arm, y1, x1 - cut, y1), fill=col_tip, width=width)
    dm.line((x1, y1 - cut - arm, x1, y1 - cut), fill=col_tip, width=width)

    # Microscopic diamond rivets at the 4 inner corner pins
    pin_off = cut * 0.88
    for px, py in (
        (x0 + pin_off, y0 + pin_off),
        (x1 - pin_off, y0 + pin_off),
        (x0 + pin_off, y1 - pin_off),
        (x1 - pin_off, y1 - pin_off),
    ):
        draw_four_point_star(dm, px, py, max(6, width * 1.4), max(6, width * 1.4), 0.36, col_hi)


# ---------------------------------------------------------------------------
# 1. COMMON MENU CHROME: Panels, Modals, Tooltips, Buttons, Tabs, Inputs, Scroll
# ---------------------------------------------------------------------------
def build_common_chrome(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    p_ty = tokens["palette"]["typography"]
    S = 2  # High-res 2x internal oversampling for large panels (4x for smaller buttons/icons)

    def make_panel(
        tw: int,
        th: int,
        bg_hex: str,
        bg_alpha: int,
        pad: int,
        cut: int,
        arm: int,
        rel: str,
        role: str,
        slice_margin: str,
        seed: int,
        *,
        double_border: bool = True,
        corner_brackets: bool = True,
        top_star_clasp: bool = False,
        outer_shadow_alpha: int = 165,
    ) -> None:
        W, H = tw * S, th * S
        p, c, a_len = pad * S, cut * S, arm * S
        x0, y0, x1, y1 = float(p), float(p), float(W - 1 - p), float(H - 1 - p)

        # Alpha-only soft drop shadow (never darkens straight RGB!)
        shad_a = Image.new("L", (W, H), 0)
        ImageDraw.Draw(shad_a).polygon(chamfered_octagon_pts(x0 - 4, y0 - 4, x1 + 4, y1 + 4, c + 3), fill=outer_shadow_alpha)
        shad_a = shad_a.filter(ImageFilter.GaussianBlur(radius=6))
        base = Image.new("RGBA", (W, H), (10, 10, 8, 255))
        base.putalpha(shad_a)

        plate = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        dp = ImageDraw.Draw(plate)
        outer = chamfered_octagon_pts(x0, y0, x1, y1, c)
        dp.polygon(outer, fill=hex_rgba(bg_hex, bg_alpha))

        # Subtle vertical & radial olive-stone depth
        arr = np.asarray(plate).astype(np.float32)
        yy, xx = np.indices((H, W), dtype=np.float32)
        inside = arr[:, :, 3] > 120
        v_grad = np.linspace(1.06, 0.90, H, dtype=np.float32)[:, None]
        cx, cy = (W - 1) / 2.0, (H - 1) / 2.0
        r_norm = np.sqrt(((xx - cx) / max(1.0, (x1 - x0) / 2.0)) ** 2 + ((yy - cy) / max(1.0, (y1 - y0) / 2.0)) ** 2)
        vig = np.clip(1.04 - np.clip(r_norm - 0.55, 0.0, 1.0) * 0.22, 0.82, 1.04)
        shade = v_grad * vig
        arr[inside, :3] = np.clip(arr[inside, :3] * shade[inside, None], 0, 255)
        plate = apply_vellum_grain(Image.fromarray(arr.astype(np.uint8), "RGBA"), strength=3.4, seed=seed)
        base = Image.alpha_composite(base, plate)

        metal = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)
        col_hi = hex_rgba(p_met["borderHighlight"], 248)
        col_std = hex_rgba(p_met["borderStandard"], 235)
        col_mut = hex_rgba(p_met["borderMuted"], 200)
        col_tip = hex_rgba(p_met["borderBrightTip"], 255)

        dm.polygon(outer, outline=col_hi, width=5)
        if double_border:
            inner = chamfered_octagon_pts(x0 + 12, y0 + 12, x1 - 12, y1 - 12, max(6.0, c - 5.0))
            dm.polygon(inner, outline=col_mut, width=3)
        if corner_brackets:
            draw_crescent_corner_brackets(dm, x0, y0, x1, y1, c, a_len, col_hi, col_tip, width=6)
        if top_star_clasp:
            draw_four_point_star(dm, cx, y0, 24, 16, 0.28, col_tip)
            draw_four_point_star(dm, cx, y0, 11, 8, 0.34, hex_rgba(p_an["lunarMistTeal"], 230))
            draw_four_point_star(dm, cx, y1, 18, 12, 0.30, col_hi)

        metal = apply_pewter_patina(metal, top_boost=14.0, seed=seed + 31)
        comp = Image.alpha_composite(base, metal)
        save_asset(clean_downsample(comp, (tw, th), sym_lr=True, sym_tb=True), rel, manifest, role, slice_margin=slice_margin)

    # 1A. Main Panel 9-Slice (512x512 @2x)
    make_panel(
        512, 512, p_surf["menuBackingDark"], 238, 16, 28, 38,
        "Menus/Common/T_Menu_Panel_Main_9Slice.png",
        "全菜单主窗体底板（暖橄榄炭石 + 八角弯月氧化古铜护角，9-Slice 可自由拉伸）",
        "Left=92, Right=92, Top=92, Bottom=92",
        101,
    )
    # 1B. Inset Sub-Panel 9-Slice (256x256 @2x)
    make_panel(
        256, 256, "#171612", 224, 10, 16, 20,
        "Menus/Common/T_Menu_Panel_Inset_9Slice.png",
        "次级内嵌分区暗石框（物品详情 / 属性栏 / 任务描述 / 历史对白面板通用）",
        "Left=52, Right=52, Top=52, Bottom=52",
        102,
        double_border=False,
        corner_brackets=True,
        outer_shadow_alpha=110,
    )
    # 1C. Modal Dialog Panel (512x384 @2x — 100% pure 9-slice-safe! Center star clasp decoupled below!)
    make_panel(
        512, 384, "#1F1E18", 246, 18, 28, 36,
        "Menus/Common/T_Menu_Modal_Frame_9Slice.png",
        "确认弹窗底框（纯 9-Slice 安全，顶部居中星月扣已解耦至 T_Menu_Ornament_StarClasp）",
        "Left=88, Right=88, Top=88, Bottom=88",
        103,
        top_star_clasp=False,
        outer_shadow_alpha=200,
    )
    # 1C-b. Decoupled Center Star-Crescent Clasp Ornament (128x48 @2x — fills ~108x36 so 0.5x @1080p is 54x18 razor-sharp!)
    ow_c, oh_c = 128, 48
    OWC, OHC = ow_c * 4, oh_c * 4
    oc = Image.new("RGBA", (OWC, OHC), (0, 0, 0, 0))
    doc_c = ImageDraw.Draw(oc)
    ocx, ocy = (OWC - 1) / 2.0, (OHC - 1) / 2.0
    doc_c.arc((ocx - 168, ocy - 86, ocx + 168, ocy + 86), start=148, end=212, fill=hex_rgba(p_met["borderHighlight"], 235), width=10)
    doc_c.arc((ocx - 168, ocy - 86, ocx + 168, ocy + 86), start=-32, end=32, fill=hex_rgba(p_met["borderHighlight"], 235), width=10)
    draw_four_point_star(doc_c, ocx, ocy, 118, 66, 0.24, hex_rgba(p_met["borderBrightTip"], 252))
    draw_four_point_star(doc_c, ocx, ocy, 48, 28, 0.32, hex_rgba(p_an["lunarMistTeal"], 245))
    draw_four_point_star(doc_c, ocx, ocy, 20, 12, 0.38, hex_rgba(p_an["lunarIvoryGlow"], 255))
    save_asset(
        clean_downsample(oc, (ow_c, oh_c), sym_rgba_lr=True, sym_rgba_tb=True),
        "Menus/Common/T_Menu_Ornament_StarClasp.png",
        manifest,
        "解耦式星月中央顶扣挂件（@2x 高精满幅绘制，1080p 按 0.5x 锐利叠加，零放大模糊）",
    )
    # 1D. Tooltip Floating Card (320x220 @2x)
    make_panel(
        320, 220, p_surf["hudSmoke"], 244, 10, 16, 18,
        "Menus/Common/T_Menu_Tooltip_Frame_9Slice.png",
        "物品与装备悬浮提示卡底框（高对比暗炭底 + 极细氧化铜双框，9-Slice）",
        "Left=48, Right=48, Top=48, Bottom=48",
        104,
        double_border=True,
        corner_brackets=True,
        outer_shadow_alpha=185,
    )

    # 1E. Wide Feathered Menu Header Ribbon (1024x96 @2x)
    tw, th = 1024, 96
    W, H = tw * 2, th * 2
    yy, xx = np.indices((H, W), dtype=np.float32)
    xn = xx / max(1.0, W - 1.0)
    h_fade = smoothstep(0.0, 0.06, xn) * smoothstep(1.0, 0.72, xn)
    v_fade = smoothstep(8.0, 18.0, yy) * smoothstep(H - 12.0, H - 22.0, yy)
    arr = np.zeros((H, W, 4), dtype=np.float32)
    br, bg, bb = hex_rgb(p_surf["hudSmoke"])
    arr[:, :, 0] = br
    arr[:, :, 1] = bg
    arr[:, :, 2] = bb
    arr[:, :, 3] = h_fade * v_fade * 212.0
    hdr = apply_vellum_grain(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA"), 2.8, 105)
    # Bottom oxidized pewter double rule + left diamond-crescent ornament
    lr, lg, lb = hex_rgb(p_met["borderHighlight"])
    sr, sg, sb = hex_rgb(p_met["borderStandard"])
    l_arr = np.zeros((H, W, 4), dtype=np.float32)
    lf = (smoothstep(0.01, 0.04, xn[0]) * smoothstep(0.99, 0.76, xn[0]))[None, :]
    bot_y = H - 22
    l_arr[bot_y : bot_y + 3, :, :3] = [lr, lg, lb]
    l_arr[bot_y : bot_y + 3, :, 3] = lf * 240.0
    l_arr[bot_y + 7 : bot_y + 9, :, :3] = [sr, sg, sb]
    l_arr[bot_y + 7 : bot_y + 9, :, 3] = lf * 160.0
    hdr = Image.alpha_composite(hdr, Image.fromarray(np.clip(l_arr, 0, 255).astype(np.uint8), "RGBA"))
    dh = ImageDraw.Draw(hdr)
    # Left crescent-star emblem on header start
    draw_four_point_star(dh, 74, H / 2.0 - 4, 24, 28, 0.26, hex_rgba(p_met["borderBrightTip"], 240))
    draw_four_point_star(dh, 74, H / 2.0 - 4, 10, 12, 0.34, hex_rgba(p_an["lunarMistTeal"], 235))
    dh.arc((36, H / 2.0 - 38, 112, H / 2.0 + 30), start=125, end=245, fill=hex_rgba(p_met["borderHighlight"], 215), width=4)
    save_asset(
        clean_downsample(hdr, (tw, th)),
        "Menus/Common/T_Menu_Header_Ribbon.png",
        manifest,
        "菜单页眉羽化标题底带（左端星月微章 + 右侧羽化双细轨，不烘字）",
        slice_margin="Left=110, Right=260, Top=16, Bottom=20",
    )

    # 1F. 4-State Primary Action Buttons (320x84 @2x, 4x supersampled, exact L/R & T/B symmetry!)
    bw, bh = 320, 84
    SB = 4
    BW, BH = bw * SB, bh * SB
    for state, role, seed in (
        ("Normal", "通用操作按钮（常态：暖炭暗石 + 氧化古铜双框）", 111),
        ("Hover", "通用操作按钮（悬停态：法环暖赭内晕 + 提亮金属边）", 112),
        ("Pressed", "通用操作按钮（按下态：沉陷深炭 + 月雾微星点睛）", 113),
        ("Disabled", "通用操作按钮（禁用态：低对比暗灰石）", 114),
    ):
        pad_x, pad_y, cut = 28.0, 20.0, 32.0
        x0, y0, x1, y1 = pad_x, pad_y, BW - 1 - pad_x, BH - 1 - pad_y
        outer = chamfered_octagon_pts(x0, y0, x1, y1, cut)
        inner = chamfered_octagon_pts(x0 + 14, y0 + 12, x1 - 14, y1 - 12, cut - 8)

        shad_a = Image.new("L", (BW, BH), 0)
        ImageDraw.Draw(shad_a).polygon(chamfered_octagon_pts(x0 - 6, y0 - 4, x1 + 6, y1 + 6, cut + 4), fill=140 if state != "Disabled" else 70)
        shad_a = shad_a.filter(ImageFilter.GaussianBlur(radius=8))
        im = Image.new("RGBA", (BW, BH), (10, 10, 8, 255))
        im.putalpha(shad_a)

        plate = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
        dp = ImageDraw.Draw(plate)
        fill_col = {
            "Normal": hex_rgba("#23221C", 238),
            "Hover": hex_rgba("#2D2C23", 244),
            "Pressed": hex_rgba("#161511", 246),
            "Disabled": hex_rgba("#1B1A16", 178),
        }[state]
        dp.polygon(outer, fill=fill_col)
        if state == "Hover":
            plate = apply_ochre_inner_sheen(plate, p_surf, pad_x, pad_y, strength=0.56, edge_bias=0.34)
        plate = apply_vellum_grain(plate, 3.8, seed)
        im = Image.alpha_composite(im, plate)

        metal = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)
        c_out = {
            "Normal": hex_rgba(p_met["borderStandard"], 242),
            "Hover": hex_rgba(p_met["borderBrightTip"], 255),
            "Pressed": hex_rgba(p_met["borderHighlight"], 245),
            "Disabled": hex_rgba(p_met["borderMuted"], 165),
        }[state]
        c_in = {
            "Normal": hex_rgba(p_met["borderMuted"], 185),
            "Hover": hex_rgba(p_met["borderHighlight"], 220),
            "Pressed": hex_rgba(p_an["lunarMistTeal"], 185),
            "Disabled": hex_rgba(p_met["borderMuted"], 100),
        }[state]
        dm.polygon(outer, outline=c_out, width=8 if state == "Hover" else 6)
        dm.polygon(inner, outline=c_in, width=4)
        # Subtle left & right inner diamond pins (symmetric, stays in left/right 9-slice margin!)
        cy = (BH - 1) / 2.0
        pin_col = hex_rgba(p_an["lunarMistTeal"], 230) if state == "Pressed" else c_out
        draw_four_point_star(dm, x0 + 38, cy, 12, 12, 0.34, pin_col)
        draw_four_point_star(dm, x1 - 38, cy, 12, 12, 0.34, pin_col)

        metal = apply_pewter_patina(metal, 14.0 if state != "Pressed" else -8.0, seed + 50)
        comp = Image.alpha_composite(im, metal)
        save_asset(
            clean_downsample(comp, (bw, bh), sym_lr=True, sym_tb=True),
            f"Menus/Common/T_Menu_Btn_Primary_{state}.png",
            manifest,
            role,
            slice_margin="Left=42, Right=42, Top=20, Bottom=20",
        )

    # 1G. 3-State Close Button [X] (80x80 @2x, exact 4-way mirror symmetry!)
    cw, ch = 80, 80
    CW, CH = cw * SB, ch * SB
    for state, role, seed in (
        ("Normal", "菜单右上关闭按钮 [×]（常态）", 121),
        ("Hover", "菜单右上关闭按钮 [×]（悬停暖赭内晕）", 122),
        ("Pressed", "菜单右上关闭按钮 [×]（按下深炭态）", 123),
    ):
        pad, cut = 26.0, 44.0
        x0, y0, x1, y1 = pad, pad, CW - 1 - pad, CH - 1 - pad
        outer = chamfered_octagon_pts(x0, y0, x1, y1, cut)
        inner = chamfered_octagon_pts(x0 + 14, y0 + 14, x1 - 14, y1 - 14, cut - 8)
        im = Image.new("RGBA", (CW, CH), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        fill_col = {"Normal": hex_rgba("#22211B", 236), "Hover": hex_rgba("#302E24", 246), "Pressed": hex_rgba("#151410", 246)}[state]
        d.polygon(outer, fill=fill_col)
        if state == "Hover":
            im = apply_ochre_inner_sheen(im, p_surf, pad, pad, strength=0.60, edge_bias=0.30)
        im = apply_vellum_grain(im, 3.6, seed)

        metal = Image.new("RGBA", (CW, CH), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)
        c_out = hex_rgba(p_met["borderBrightTip"] if state == "Hover" else p_met["borderHighlight"], 250)
        c_x = hex_rgba(p_ty["titleGold"] if state != "Pressed" else p_an["lunarMistTeal"], 250)
        dm.polygon(outer, outline=c_out, width=8)
        dm.polygon(inner, outline=hex_rgba(p_met["borderStandard"], 180), width=4)
        # Crisp symmetrical X cross with subtle flared center diamond
        cc = (CW - 1) / 2.0
        arm_x = 56.0
        dm.line((cc - arm_x, cc - arm_x, cc + arm_x, cc + arm_x), fill=c_x, width=12)
        dm.line((cc + arm_x, cc - arm_x, cc - arm_x, cc + arm_x), fill=c_x, width=12)
        draw_four_point_star(dm, cc, cc, 18, 18, 0.36, c_x)
        comp = Image.alpha_composite(im, metal)
        save_asset(
            clean_downsample(comp, (cw, ch), sym_rgba_lr=True, sym_rgba_tb=True),
            f"Menus/Common/T_Menu_Btn_Close_{state}.png",
            manifest,
            role,
        )

    # 1H. 3-State Category / Navigation Tab (240x76 @2x)
    tabw, tabh = 240, 76
    TW, TH = tabw * SB, tabh * SB
    for state, role, seed in (
        ("Normal", "菜单顶部/分类页签底框（常态：暗炭轻轨）", 131),
        ("Hover", "菜单顶部/分类页签底框（悬停态：柔和暖赭光泽）", 132),
        ("Selected", "菜单顶部/分类页签底框（选中态：暖赭内晕 + 底部月雾青细线与微星）", 133),
    ):
        x0, y0, x1, y1 = 16.0, 20.0, TW - 17.0, TH - 20.0
        cut = 28.0
        pts = [(x0 + cut, y0), (x1 - cut, y0), (x1, y0 + cut), (x1, y1), (x0, y1), (x0, y0 + cut)]
        im = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        fill_col = {
            "Normal": hex_rgba("#1C1B16", 195),
            "Hover": hex_rgba("#2B2A21", 225),
            "Selected": hex_rgba("#302E23", 242),
        }[state]
        d.polygon(pts, fill=fill_col)
        if state in ("Hover", "Selected"):
            im = apply_ochre_inner_sheen(im, p_surf, 16.0, 20.0, strength=0.62 if state == "Selected" else 0.35, edge_bias=0.32)
        im = apply_vellum_grain(im, 3.2, seed)

        metal = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)
        c_out = hex_rgba(p_met["borderBrightTip"] if state == "Selected" else (p_met["borderHighlight"] if state == "Hover" else p_met["borderStandard"]), 245)
        dm.line(pts, fill=c_out, width=7 if state == "Selected" else 5)
        dm.line((x0, y1, x1, y1), fill=hex_rgba(p_met["borderMuted"], 180) if state != "Selected" else hex_rgba(p_an["lunarMistTeal"], 235), width=9 if state == "Selected" else 4)
        if state == "Selected":
            cx = (TW - 1) / 2.0
            draw_four_point_star(dm, cx, y1, 26, 16, 0.28, hex_rgba(p_an["lunarMistHighlight"], 250))
            draw_four_point_star(dm, cx, y0, 14, 12, 0.32, hex_rgba(p_met["borderBrightTip"], 240))
        comp = Image.alpha_composite(im, apply_pewter_patina(metal, 12.0, seed + 10))
        save_asset(
            clean_downsample(comp, (tabw, tabh), sym_lr=True),
            f"Menus/Common/T_Menu_Tab_{state}.png",
            manifest,
            role,
            slice_margin="Left=36, Right=36, Top=20, Bottom=16" if state != "Selected" else "DrawAs=Image（含底部居中月雾微星；或定宽页签使用）",
        )

    # 1I. Input Search Field (400x68 @2x), Pure 9-Slice Dropdown Plate (320x68 @2x) & Decoupled ChevronDown (32x32 @2x)
    for tw_i, th_i, rel_i, role_i, seed in (
        (400, 68, "Menus/Common/T_Menu_Input_Search_9Slice.png", "背包搜索输入框凹陷暗石槽（纯 9-Slice）", 141),
        (320, 68, "Menus/Common/T_Menu_Dropdown_9Slice.png", "筛选/排序下拉选择框暗石槽（纯 9-Slice，下拉箭头已解耦为 T_Menu_Icon_ChevronDown 防拉伸）", 142),
    ):
        IW, IH = tw_i * SB, th_i * SB
        x0, y0, x1, y1 = 16.0, 16.0, IW - 17.0, IH - 17.0
        pts = chamfered_octagon_pts(x0, y0, x1, y1, 20.0)
        im = Image.new("RGBA", (IW, IH), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.polygon(pts, fill=hex_rgba(p_surf["barEmptyTrack"], 236))
        im = apply_vellum_grain(im, 3.0, seed)
        metal = Image.new("RGBA", (IW, IH), (0, 0, 0, 0))
        dm = ImageDraw.Draw(metal)
        dm.polygon(pts, outline=hex_rgba(p_met["borderStandard"], 242), width=6)
        dm.line((x0 + 24, y0 + 8, x1 - 24, y0 + 8), fill=(6, 6, 4, 150), width=5)
        comp = Image.alpha_composite(im, metal)
        save_asset(
            clean_downsample(comp, (tw_i, th_i), sym_lr=True, sym_tb=True),
            rel_i,
            manifest,
            role_i,
            slice_margin="Left=28, Right=28, Top=16, Bottom=16",
        )

    # Decoupled Dropdown ChevronDown (32x32 @2x — never squishes on 9-slice!)
    chv = Image.new("RGBA", (32 * SB, 32 * SB), (0, 0, 0, 0))
    dchv = ImageDraw.Draw(chv)
    cc_v = (32 * SB - 1) / 2.0
    dchv.polygon([(cc_v - 34, cc_v - 18), (cc_v + 34, cc_v - 18), (cc_v, cc_v + 24)], fill=hex_rgba("#CDC4AF", 242))
    save_asset(clean_downsample(chv, (32, 32), sym_rgba_lr=True), "Menus/Common/T_Menu_Icon_ChevronDown.png", manifest, "解耦式下拉框展开三角标（固定 1:1 比例叠加于下拉框右侧）")

    # 1J. Scrollbar Track (16x128 @2x — boosted hairline legibility on dark BG) & Thumbs (16x96 @2x)
    st_w, st_h = 16, 128
    im_st = Image.new("RGBA", (st_w * SB, st_h * SB), (0, 0, 0, 0))
    dst = ImageDraw.Draw(im_st)
    dst.rounded_rectangle((14, 8, st_w * SB - 15, st_h * SB - 9), radius=15, fill=(14, 13, 10, 215), outline=hex_rgba(p_met["borderStandard"], 215), width=5)
    save_asset(clean_downsample(im_st, (st_w, st_h), sym_rgba_lr=True, sym_rgba_tb=True), "Menus/Common/T_Menu_Scroll_Track.png", manifest, "极细滚动条暗轨（强化深底轮廓辨识度，UScrollBox 通用，9-Slice）", slice_margin="Left=4, Right=4, Top=12, Bottom=12")

    for state, col_hex, role in (
        ("Normal", p_met["borderStandard"], "极细氧化铜滚动条滑块（常态）"),
        ("Hover", p_met["borderBrightTip"], "极细氧化铜滚动条滑块（悬停/拖拽态）"),
    ):
        th_w, th_h = 16, 96
        im_th = Image.new("RGBA", (th_w * SB, th_h * SB), (0, 0, 0, 0))
        dth = ImageDraw.Draw(im_th)
        dth.rounded_rectangle((14, 8, th_w * SB - 15, th_h * SB - 9), radius=16, fill=hex_rgba(col_hex, 235))
        save_asset(clean_downsample(im_th, (th_w, th_h), sym_rgba_lr=True, sym_rgba_tb=True), f"Menus/Common/T_Menu_Scroll_Thumb_{state}.png", manifest, role, slice_margin="Left=4, Right=4, Top=12, Bottom=12")

    # 1K. Capacity Bar Track & Fill (400x18 @2x)
    cw_b, ch_b = 400, 18
    CBW, CBH = cw_b * SB, ch_b * SB
    tr = Image.new("RGBA", (CBW, CBH), (0, 0, 0, 0))
    dtr = ImageDraw.Draw(tr)
    dtr.polygon(chamfered_octagon_pts(10, 10, CBW - 11, CBH - 11, 14), fill=hex_rgba(p_surf["barEmptyTrack"], 235), outline=hex_rgba(p_met["borderStandard"], 235), width=5)
    save_asset(clean_downsample(tr, (cw_b, ch_b), sym_lr=True, sym_tb=True), "Menus/Common/T_Menu_Capacity_Track.png", manifest, "背包容量进度条暗石底轨（9-Slice）", slice_margin="Left=18, Right=18, Top=4, Bottom=4")

    fl = Image.new("RGBA", (CBW, CBH), (0, 0, 0, 0))
    dfl = ImageDraw.Draw(fl)
    dfl.polygon(chamfered_octagon_pts(18, 18, CBW - 19, CBH - 19, 10), fill=hex_rgba(p_met["borderHighlight"], 245))
    fl = apply_pewter_patina(fl, 22.0, 149)
    save_asset(clean_downsample(fl, (cw_b, ch_b), sym_tb=True), "Menus/Common/T_Menu_Capacity_Fill.png", manifest, "背包容量进度条古铜填充条", slice_margin="Left=12, Right=12, Top=2, Bottom=2")


# ---------------------------------------------------------------------------
# 2. CHARACTER ATTRIBUTES & 11 EQUIPMENT SLOT PLACEHOLDERS
# ---------------------------------------------------------------------------
def build_character_kit(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    p_ty = tokens["palette"]["typography"]
    S = 2

    # 2A. Character Portrait Astrolabe Crescent Halo Backdrop (512x640 @2x — light radial alpha <=62 for clean Light BG, crisper rings on Dark BG!)
    pw, ph = 512, 640
    PW, PH = pw * S, ph * S
    cx, cy = (PW - 1) / 2.0, PH * 0.44
    yy, xx = np.indices((PH, PW), dtype=np.float32)
    rn = np.sqrt(((xx - cx) / (PW * 0.45)) ** 2 + ((yy - cy) / (PH * 0.44)) ** 2)
    aura_a = np.clip((1.0 - rn) * 1.08, 0.0, 1.0) ** 1.8 * 64.0
    aura_a[aura_a < 4.0] = 0.0
    bg = np.zeros((PH, PW, 4), dtype=np.float32)
    br, bgg, bb = hex_rgb("#26241D")
    bg[:, :, 0] = br
    bg[:, :, 1] = bgg
    bg[:, :, 2] = bb
    bg[:, :, 3] = aura_a
    ped = Image.fromarray(np.clip(np.round(bg), 0, 255).astype(np.uint8), "RGBA")

    astro = Image.new("RGBA", (PW, PH), (0, 0, 0, 0))
    da = ImageDraw.Draw(astro)
    col_ring = hex_rgba("#76715C", 188)
    col_hi = hex_rgba("#A29A81", 225)
    col_mist = hex_rgba(p_an["lunarMistTeal"], 185)
    # Delicate concentric engraved astrolabe circles & cardinal axis hairlines
    for rad, col, w_px in ((340, col_ring, 3), (318, col_hi, 2), (242, col_ring, 2)):
        da.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), outline=col, width=w_px)
    # Waxing lunar crescent arc cradling left flank
    da.arc((cx - 368, cy - 368, cx + 368, cy + 368), start=122, end=248, fill=col_hi, width=5)
    da.arc((cx - 368, cy - 368, cx + 368, cy + 368), start=-52, end=52, fill=col_mist, width=4)
    # Subtle vertical & horizontal axis needle ticks
    da.line((cx, cy - 410, cx, cy - 344), fill=col_hi, width=3)
    da.line((cx, cy + 344, cx, cy + 440), fill=col_hi, width=3)
    draw_four_point_star(da, cx, cy - 376, 18, 26, 0.24, hex_rgba(p_met["borderBrightTip"], 225))
    draw_four_point_star(da, cx, cy - 376, 7, 11, 0.30, hex_rgba(p_an["lunarMistTeal"], 210))
    # Subtle pedestal hairline rule near bottom
    py_bot = PH - 110
    da.line((cx - 280, py_bot, cx + 280, py_bot), fill=col_hi, width=3)
    da.line((cx - 180, py_bot + 12, cx + 180, py_bot + 12), fill=col_ring, width=2)
    draw_four_point_star(da, cx, py_bot, 16, 10, 0.30, hex_rgba(p_met["borderBrightTip"], 220))
    ped = Image.alpha_composite(ped, astro)
    save_asset(
        clean_downsample(ped, (pw, ph)),
        "Menus/Character/T_Char_Portrait_AuraFrame.png",
        manifest,
        "角色属性页中央立绘背板星盘月环（置于尤诺立绘后方，极克制细线零喧宾夺主）",
    )

    # 2B. Attribute Stat Row Skin (512x68 @2x) & Combat Power Highlight Banner (512x88 @2x)
    S4 = 4
    rw, rh = 512, 68
    RW, RH = rw * 2, rh * 2
    yy, xx = np.indices((RH, RW), dtype=np.float32)
    xn = xx / max(1.0, RW - 1.0)
    fade = smoothstep(0.0, 0.03, xn) * smoothstep(1.0, 0.88, xn)
    arr = np.zeros((RH, RW, 4), dtype=np.float32)
    r0, g0, b0 = hex_rgb("#1B1A15")
    arr[:, :, 0] = r0
    arr[:, :, 1] = g0
    arr[:, :, 2] = b0
    arr[:, :, 3] = fade * 195.0
    row_im = apply_vellum_grain(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA"), 2.5, 201)
    dr = ImageDraw.Draw(row_im)
    # Crisp oxidized bottom divider hairline + left tiny diamond bullet
    lr, lg, lb = hex_rgb(p_met["dividerRule"])
    l_arr = np.zeros((RH, RW, 4), dtype=np.float32)
    l_arr[RH - 6 : RH - 4, :, :3] = [lr, lg, lb]
    l_arr[RH - 6 : RH - 4, :, 3] = (smoothstep(0.0, 0.05, xn[0]) * smoothstep(1.0, 0.85, xn[0]))[None, :] * 185.0
    row_im = Image.alpha_composite(row_im, Image.fromarray(np.clip(l_arr, 0, 255).astype(np.uint8), "RGBA"))
    dr = ImageDraw.Draw(row_im)
    draw_four_point_star(dr, 34, RH / 2.0, 12, 12, 0.34, hex_rgba(p_met["borderHighlight"], 215))
    save_asset(
        clean_downsample(row_im, (rw, rh)),
        "Menus/Character/T_Char_StatRow_Bg_9Slice.png",
        manifest,
        "角色属性单行底条（适配 UCharacterAttributeRowWidget，左菱标 + 底部羽化细线）",
        slice_margin="Left=40, Right=60, Top=10, Bottom=10",
    )

    # Combat Power Highlight Banner (512x88 @2x)
    cpw, cph = 512, 88
    CPW, CPH = cpw * 2, cph * 2
    x0, y0, x1, y1 = 14.0, 14.0, CPW - 15.0, CPH - 15.0
    pts = chamfered_octagon_pts(x0, y0, x1, y1, 22.0)
    cp = Image.new("RGBA", (CPW, CPH), (0, 0, 0, 0))
    ImageDraw.Draw(cp).polygon(pts, fill=hex_rgba("#27261E", 238))
    cp = apply_ochre_inner_sheen(cp, p_surf, 14.0, 14.0, strength=0.44, edge_bias=0.38)
    cp = apply_vellum_grain(cp, 3.2, 202)
    cpm = Image.new("RGBA", (CPW, CPH), (0, 0, 0, 0))
    dcpm = ImageDraw.Draw(cpm)
    dcpm.polygon(pts, outline=hex_rgba(p_met["borderHighlight"], 248), width=5)
    dcpm.polygon(chamfered_octagon_pts(x0 + 10, y0 + 10, x1 - 10, y1 - 10, 16.0), outline=hex_rgba(p_met["borderStandard"], 180), width=3)
    cy_cp = (CPH - 1) / 2.0
    draw_four_point_star(dcpm, x0 + 42, cy_cp, 18, 22, 0.28, hex_rgba(p_met["borderBrightTip"], 245))
    draw_four_point_star(dcpm, x0 + 42, cy_cp, 8, 10, 0.34, hex_rgba(p_an["lunarMistTeal"], 230))
    cp = Image.alpha_composite(cp, apply_pewter_patina(cpm, 14.0, 203))
    save_asset(
        clean_downsample(cp, (cpw, cph), sym_tb=True),
        "Menus/Character/T_Char_CombatPower_Banner.png",
        manifest,
        "角色综合战斗力重点铭牌底框（暖赭微晕 + 左侧星月标，不烘字）",
        slice_margin="Left=64, Right=36, Top=18, Bottom=18",
    )

    # 2C. Equipment Slot Locked Overlay (256x256 @2x — aligns pixel-for-pixel with T_HUD_Slot_*)
    lw, lh = 256, 256
    LW, LH = lw * S4, lh * S4
    lk = Image.new("RGBA", (LW, LH), (0, 0, 0, 0))
    dlk = ImageDraw.Draw(lk)
    pad, cut = 64, 44
    inner_poly = chamfered_octagon_pts(pad + 22, pad + 22, LW - 1 - pad - 22, LH - 1 - pad - 22, cut - 8)
    mask_l = Image.new("L", (LW, LH), 0)
    ImageDraw.Draw(mask_l).polygon(inner_poly, fill=255)
    hatch = Image.new("RGBA", (LW, LH), (14, 13, 10, 140))
    dhatch = ImageDraw.Draw(hatch)
    for k in range(-LW, LW * 2, 56):
        dhatch.line((k, 0, k + LH, LH), fill=(72, 68, 56, 75), width=6)
    hatch.putalpha(Image.fromarray(np.minimum(np.asarray(hatch)[:, :, 3], np.asarray(mask_l)), "L"))
    # Crisp antique lock emblem in center — shackle legs fused flush INTO padlock body (zero floating gap!)
    cc = (LW - 1) / 2.0
    col_lk = hex_rgba("#AEA68C", 232)
    dlk_s = ImageDraw.Draw(hatch)
    # Upper U-shackle arc + vertical legs extending cleanly down to y = cc-28 (14px inside body top at cc-42!)
    dlk_s.arc((cc - 58, cc - 134, cc + 58, cc - 18), start=180, end=360, fill=col_lk, width=18)
    dlk_s.line((cc - 49, cc - 78, cc - 49, cc - 28), fill=col_lk, width=18)
    dlk_s.line((cc + 49, cc - 78, cc + 49, cc - 28), fill=col_lk, width=18)
    dlk_s.polygon(chamfered_octagon_pts(cc - 84, cc - 42, cc + 84, cc + 94, 20), fill=(26, 25, 20, 238), outline=col_lk, width=13)
    dlk_s.ellipse((cc - 18, cc - 2, cc + 18, cc + 34), fill=col_lk)
    dlk_s.polygon([(cc - 10, cc + 24), (cc + 10, cc + 24), (cc + 16, cc + 64), (cc - 16, cc + 64)], fill=col_lk)
    save_asset(
        clean_downsample(hatch, (lw, lh), sym_lr=True),
        "Menus/Character/T_Char_EqSlot_LockedOverlay.png",
        manifest,
        "未解锁装备槽斜纹锁印叠加层（与 256×256 通用槽框精确叠合）",
    )

    # 2D. 11 Monochrome Oxidized-Silver Equipment Slot Placeholder Icons (128x128 @2x)
    # All drawn at 4x (512x512) in uniform muted parchment-pewter (#8E8875, alpha 165) for unmistakable empty-slot clarity!
    iw, ih = 128, 128
    IW, IH = iw * S4, ih * S4
    c_ic = hex_rgba("#9B9580", 180)
    c_ic_hi = hex_rgba("#BDB59C", 215)
    c_ic_dim = hex_rgba("#6E6A5A", 145)
    cc = (IW - 1) / 2.0

    def save_eq_icon(name: str, role: str, draw_fn, sym_lr: bool = False) -> None:
        im = Image.new("RGBA", (IW, IH), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        draw_fn(d, cc)
        save_asset(
            clean_downsample(im, (iw, ih), sym_rgba_lr=sym_lr),
            f"Menus/Character/T_EqSlot_Icon_{name}.png",
            manifest,
            f"装备空槽单色古铜底纹：{role}（适配 UCharacterEquipmentSlotWidget）",
        )

    def draw_main_weapon(d: ImageDraw.ImageDraw, c: float) -> None:
        # Elegant diagonal katana silhouette (BL hilt -> TR curved blade)
        d.polygon([(c - 156, c + 144), (c - 134, c + 166), (c - 56, c + 88), (c - 78, c + 66)], fill=c_ic_dim, outline=c_ic_hi, width=6)
        # Tsuba guard
        d.line((c - 98, c + 38, c - 36, c + 100), fill=c_ic_hi, width=16)
        # Graceful curved katana blade
        d.polygon([(c - 64, c + 66), (c - 52, c + 78), (c + 148, c - 118), (c + 168, c - 166), (c + 122, c - 144)], fill=c_ic, outline=c_ic_hi, width=6)

    def draw_offhand(d: ImageDraw.ImageDraw, c: float) -> None:
        # Wakizashi short blade + crescent parrying buckler ring
        d.arc((c - 132, c - 132, c + 132, c + 132), start=25, end=235, fill=c_ic, width=14)
        d.polygon([(c - 118, c + 106), (c - 98, c + 126), (c - 42, c + 70), (c - 62, c + 50)], fill=c_ic_dim, outline=c_ic_hi, width=6)
        d.line((c - 80, c + 28, c - 26, c + 82), fill=c_ic_hi, width=14)
        d.polygon([(c - 50, c + 52), (c - 38, c + 64), (c + 122, c - 96), (c + 136, c - 132), (c + 100, c - 118)], fill=c_ic, outline=c_ic_hi, width=6)

    def draw_helmet(d: ImageDraw.ImageDraw, c: float) -> None:
        # Stylized anime-soul laurel coronet / crescent diadem (echoes Yuno's winged laurel!)
        d.arc((c - 136, c - 86, c + 136, c + 150), start=185, end=355, fill=c_ic_hi, width=16)
        d.line((c - 136, c + 36, c - 108, c + 112, c + 108, c + 112, c + 136, c + 36), fill=c_ic, width=12)
        # Central crescent & star crest
        draw_four_point_star(d, c, c - 92, 34, 48, 0.28, c_ic_hi)
        # Winged side flares
        d.polygon([(c - 122, c + 12), (c - 178, c - 68), (c - 106, c - 36)], fill=c_ic, outline=c_ic_hi, width=5)
        d.polygon([(c + 122, c + 12), (c + 178, c - 68), (c + 106, c - 36)], fill=c_ic, outline=c_ic_hi, width=5)

    def draw_chest(d: ImageDraw.ImageDraw, c: float) -> None:
        # Armored haori cuirass with shoulder pauldrons & chest sigil
        pts = [
            (c - 54, c - 148), (c - 148, c - 94), (c - 124, c - 14),
            (c - 94, c - 22), (c - 106, c + 148), (c, c + 168),
            (c + 106, c + 148), (c + 94, c - 22), (c + 124, c - 14),
            (c + 148, c - 94), (c + 54, c - 148), (c, c - 104),
        ]
        d.polygon(pts, fill=c_ic_dim, outline=c_ic_hi, width=12)
        d.line((c, c - 100, c, c + 164), fill=c_ic, width=8)
        draw_four_point_star(d, c, c - 18, 28, 34, 0.30, c_ic_hi)

    def draw_gloves(d: ImageDraw.ImageDraw, c: float) -> None:
        # Articulated samurai bracer & gauntlet silhouette
        d.polygon([(c - 92, c + 144), (c + 92, c + 144), (c + 78, c + 10), (c - 78, c + 10)], fill=c_ic_dim, outline=c_ic_hi, width=12)
        # Fingers & thumb plates
        for dx, top_y in ((-60, -112), (-20, -144), (20, -138), (58, -104)):
            d.rounded_rectangle((c + dx - 16, c + top_y, c + dx + 16, c + 14), radius=12, fill=c_ic, outline=c_ic_hi, width=8)
        d.polygon([(c - 76, c + 46), (c - 134, c - 26), (c - 104, c - 48), (c - 64, c + 4)], fill=c_ic, outline=c_ic_hi, width=8)
        d.line((c - 82, c + 78, c + 82, c + 78), fill=c_ic_hi, width=8)

    def draw_legs(d: ImageDraw.ImageDraw, c: float) -> None:
        # Tassets & greave-culottes silhouette
        d.polygon([
            (c - 114, c - 142), (c + 114, c - 142), (c + 128, c + 150),
            (c + 34, c + 150), (c, c - 14), (c - 34, c + 150), (c - 128, c + 150),
        ], fill=c_ic_dim, outline=c_ic_hi, width=12)
        d.line((c - 114, c - 92, c + 114, c - 92), fill=c_ic_hi, width=10)
        draw_four_point_star(d, c, c - 116, 20, 18, 0.32, c_ic_hi)

    def draw_boots(d: ImageDraw.ImageDraw, c: float) -> None:
        # Armored shin greave & sabaton boot profile
        pts = [
            (c - 72, c - 150), (c + 34, c - 150), (c + 44, c + 42),
            (c + 148, c + 96), (c + 148, c + 146), (c - 86, c + 146), (c - 86, c + 56),
        ]
        d.polygon(pts, fill=c_ic_dim, outline=c_ic_hi, width=12)
        d.line((c - 76, c - 52, c + 36, c - 52), fill=c_ic_hi, width=8)
        d.line((c - 82, c + 54, c + 46, c + 54), fill=c_ic_hi, width=8)

    def draw_amulet(d: ImageDraw.ImageDraw, c: float) -> None:
        # Hanging chain + crescent-star talisman medallion
        d.arc((c - 112, c - 190, c + 112, c + 24), start=22, end=158, fill=c_ic, width=10)
        d.polygon([(c, c - 26), (c + 86, c + 64), (c, c + 154), (c - 86, c + 64)], fill=c_ic_dim, outline=c_ic_hi, width=12)
        draw_four_point_star(d, c, c + 64, 42, 48, 0.28, c_ic_hi)

    def draw_relic_belt(d: ImageDraw.ImageDraw, c: float) -> None:
        # Wide samurai sash / relic belt with octagonal buckle clasp
        d.rounded_rectangle((c - 164, c - 54, c + 164, c + 54), radius=18, fill=c_ic_dim, outline=c_ic, width=10)
        d.polygon(chamfered_octagon_pts(c - 64, c - 74, c + 64, c + 74, 24), fill=c_ic_dim, outline=c_ic_hi, width=12)
        draw_four_point_star(d, c, c, 34, 34, 0.30, c_ic_hi)

    def draw_ring(side: str):
        def _fn(d: ImageDraw.ImageDraw, c: float) -> None:
            d.ellipse((c - 110, c - 74, c + 110, c + 146), outline=c_ic_hi, width=22)
            d.ellipse((c - 82, c - 46, c + 82, c + 118), outline=c_ic, width=6)
            # Crown gem setting at top
            d.polygon([(c, c - 134), (c + 44, c - 86), (c, c - 46), (c - 44, c - 86)], fill=c_ic_hi)
            # Clear L/R star side marker so left & right ring slots read distinctly at 1080p
            mx = c - 142 if side == "L" else c + 142
            draw_four_point_star(d, mx, c + 36, 26, 26, 0.32, c_ic_hi)
        return _fn

    save_eq_icon("MainWeapon", "主武器", draw_main_weapon, sym_lr=False)
    save_eq_icon("Offhand", "副手", draw_offhand, sym_lr=False)
    save_eq_icon("Helmet", "头部防具", draw_helmet, sym_lr=True)
    save_eq_icon("Chest", "胸甲", draw_chest, sym_lr=True)
    save_eq_icon("Gloves", "护手", draw_gloves, sym_lr=False)
    save_eq_icon("Legs", "腿甲", draw_legs, sym_lr=True)
    save_eq_icon("Boots", "战靴", draw_boots, sym_lr=False)
    save_eq_icon("Amulet", "护符", draw_amulet, sym_lr=True)
    save_eq_icon("RelicBelt", "腰带圣物", draw_relic_belt, sym_lr=True)
    save_eq_icon("RingLeft", "左戒", draw_ring("L"), sym_lr=False)
    save_eq_icon("RingRight", "右戒", draw_ring("R"), sym_lr=False)


# ---------------------------------------------------------------------------
# 3. DIALOGUE & NARRATIVE KIT (UDialogueWidget & UDialogueOptionWidget)
# ---------------------------------------------------------------------------
def build_dialogue_kit(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    p_ty = tokens["palette"]["typography"]
    S = 2

    # 3A. Feathered Smoked Dialogue Main Band (1440x288 @2x)
    dw, dh = 1440, 288
    DW, DH = dw * S, dh * S
    yy, xx = np.indices((DH, DW), dtype=np.float32)
    xn = xx / max(1.0, DW - 1.0)
    h_mask = smoothstep(0.0, 0.09, xn) * smoothstep(1.0, 0.91, xn)
    pad_y = 26.0
    v_mask = smoothstep(pad_y - 6.0, pad_y + 8.0, yy) * smoothstep(DH - pad_y + 6.0, DH - pad_y - 8.0, yy)
    arr = np.zeros((DH, DW, 4), dtype=np.float32)
    r0, g0, b0 = hex_rgb(p_surf["hudSmoke"])
    arr[:, :, 0] = r0
    arr[:, :, 1] = g0
    arr[:, :, 2] = b0
    # Slight vertical tone lift in center so serif dialogue text is effortlessly legible
    arr[:, :, 3] = h_mask * v_mask * 228.0
    dlg = apply_vellum_grain(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA"), 2.8, 301)

    # Top & Bottom fading oxidized pewter double-hairlines
    lr, lg, lb = hex_rgb(p_met["borderHighlight"])
    sr, sg, sb = hex_rgb(p_met["borderStandard"])
    line_arr = np.zeros((DH, DW, 4), dtype=np.float32)
    lfade = (smoothstep(0.02, 0.12, xn[0]) * smoothstep(0.98, 0.88, xn[0]))[None, :]
    ty = int(pad_y)
    by = int(DH - pad_y)
    for y_row, col, mult in ((ty, (lr, lg, lb), 0.94), (ty + 8, (sr, sg, sb), 0.55), (by, (lr, lg, lb), 0.82), (by - 8, (sr, sg, sb), 0.45)):
        line_arr[y_row : y_row + 3, :, :3] = col
        line_arr[y_row : y_row + 3, :, 3] = lfade * mult * 255.0
    dlg = Image.alpha_composite(dlg, Image.fromarray(np.clip(line_arr, 0, 255).astype(np.uint8), "RGBA"))
    save_asset(
        clean_downsample(dlg, (dw, dh), sym_lr=True),
        "Menus/Dialogue/T_Dlg_Panel_Main_9Slice.png",
        manifest,
        "主对白底部羽化黑烟长带（100% 纯 9-Slice 安全，顶部居中星月扣已解耦至 T_Menu_Ornament_StarClasp）",
        slice_margin="Left=180, Right=180, Top=32, Bottom=32",
    )

    # 3B. Speaker Nameplate Ribbon (480x68 @2x, 25° katana-bevel right tip!)
    S4 = 4
    nw, nh = 480, 68
    NW, NH = nw * 2, nh * 2
    x0, y0, x1, y1 = 18.0, 14.0, NW - 24.0, NH - 15.0
    bevel = 48.0
    poly = [(x0 + 18, y0), (x1, y0), (x1 - bevel, y1), (x0, y1), (x0, y0 + 18)]
    np_im = Image.new("RGBA", (NW, NH), (0, 0, 0, 0))
    ImageDraw.Draw(np_im).polygon(poly, fill=hex_rgba("#24231D", 242))
    np_im = apply_vellum_grain(np_im, 3.4, 302)
    npm = Image.new("RGBA", (NW, NH), (0, 0, 0, 0))
    dnp = ImageDraw.Draw(npm)
    dnp.polygon(poly, outline=hex_rgba(p_met["borderHighlight"], 250), width=5)
    # Left mist-teal vertical spine + star
    dnp.line((x0 + 14, y0 + 26, x0 + 14, y1 - 18), fill=hex_rgba(p_an["lunarMistTeal"], 230), width=6)
    draw_four_point_star(dnp, x0 + 48, (NH - 1) / 2.0, 15, 18, 0.28, hex_rgba(p_met["borderBrightTip"], 245))
    np_im = Image.alpha_composite(np_im, apply_pewter_patina(npm, 14.0, 303))
    save_asset(
        clean_downsample(np_im, (nw, nh)),
        "Menus/Dialogue/T_Dlg_Speaker_Nameplate.png",
        manifest,
        "说话者名称太刀斜切铭牌（贴于对白框左上轨，不烘字）",
        slice_margin="Left=64, Right=60, Top=14, Bottom=14",
    )

    # 3C. Speaker Portrait Diamond-Octagon Frame (288x320 @2x — echoes HUD Astral Seal!)
    fw, fh = 288, 320
    FW, FH = fw * 2, fh * 2
    fcx, fcy = (FW - 1) / 2.0, (FH - 1) / 2.0

    def d_oct(rx: float, ry: float, ft: float, fs: float) -> list[tuple[float, float]]:
        return [
            (fcx - ft, fcy - ry), (fcx + ft, fcy - ry),
            (fcx + rx, fcy - fs), (fcx + rx, fcy + fs),
            (fcx + ft, fcy + ry), (fcx - ft, fcy + ry),
            (fcx - rx, fcy + fs), (fcx - rx, fcy - fs),
        ]

    pf = Image.new("RGBA", (FW, FH), (0, 0, 0, 0))
    dpf = ImageDraw.Draw(pf)
    o_pts = d_oct(232, 266, 98, 114)
    i_pts = d_oct(204, 236, 84, 98)
    dpf.polygon(d_oct(242, 276, 104, 120), fill=(10, 10, 8, 175))
    dpf.polygon(o_pts, fill=hex_rgba("#1A1914", 238))
    pf = apply_vellum_grain(pf, 3.8, 304)

    pfm = Image.new("RGBA", (FW, FH), (0, 0, 0, 0))
    dpfm = ImageDraw.Draw(pfm)
    dpfm.polygon(o_pts, outline=hex_rgba(p_met["borderHighlight"], 255), width=7)
    dpfm.polygon(i_pts, outline=hex_rgba(p_met["borderStandard"], 215), width=4)
    dpfm.arc((fcx - 250, fcy - 250, fcx + 250, fcy + 250), start=128, end=232, fill=hex_rgba(p_met["borderHighlight"], 220), width=5)
    draw_four_point_star(dpfm, fcx, fcy - 268, 16, 22, 0.28, hex_rgba(p_met["borderBrightTip"], 248))
    draw_four_point_star(dpfm, fcx, fcy + 268, 14, 18, 0.30, hex_rgba(p_met["borderHighlight"], 235))
    pf = Image.alpha_composite(pf, apply_pewter_patina(pfm, 16.0, 305))
    save_asset(
        clean_downsample(pf, (fw, fh), sym_tb=True),
        "Menus/Dialogue/T_Dlg_Portrait_Frame.png",
        manifest,
        "对话角色八角菱印头像框（与左上角星月菱印一脉相承，适配 T_Portrait_Yuno_TightBust）",
    )

    # 3D. 3-State Dialogue Choice Option Strip (720x76 @2x)
    ow, oh = 720, 76
    OW, OH = ow * 2, oh * 2
    for state, role, seed in (
        ("Normal", "对话分支选项行（常态：半透暗炭羽化条 + 左菱标）", 311),
        ("Hover", "对话分支选项行（悬停/焦点态：法环暖赭内晕 + 月雾星点）", 312),
        ("Disabled", "对话分支选项行（条件未满足禁用态：低饱和暗灰）", 313),
    ):
        yy, xx = np.indices((OH, OW), dtype=np.float32)
        xn = xx / max(1.0, OW - 1.0)
        h_f = smoothstep(0.0, 0.03, xn) * smoothstep(1.0, 0.84, xn)
        v_f = smoothstep(10.0, 16.0, yy) * smoothstep(OH - 10.0, OH - 16.0, yy)
        arr = np.zeros((OH, OW, 4), dtype=np.float32)
        bg_hex = {"Normal": "#1B1A15", "Hover": "#2E2C22", "Disabled": "#181714"}[state]
        r0, g0, b0 = hex_rgb(bg_hex)
        arr[:, :, 0] = r0
        arr[:, :, 1] = g0
        arr[:, :, 2] = b0
        arr[:, :, 3] = h_f * v_f * (232.0 if state == "Hover" else (212.0 if state == "Normal" else 198.0))
        opt = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")
        if state == "Hover":
            opt = apply_ochre_inner_sheen(opt, p_surf, 20.0, 14.0, strength=0.62, edge_bias=0.30, min_alpha=1.0)
        opt = apply_vellum_grain(opt, 2.8, seed)

        # Fading top/bottom hairlines + left spine & star marker
        l_arr = np.zeros((OH, OW, 4), dtype=np.float32)
        c_line = hex_rgb(p_met["borderBrightTip"] if state == "Hover" else (p_met["borderStandard"] if state == "Normal" else p_met["borderMuted"]))
        lf = (smoothstep(0.01, 0.04, xn[0]) * smoothstep(0.98, 0.82, xn[0]))[None, :]
        l_arr[14:17, :, :3] = c_line
        l_arr[14:17, :, 3] = lf * (240.0 if state == "Hover" else 165.0)
        l_arr[OH - 17 : OH - 14, :, :3] = c_line
        l_arr[OH - 17 : OH - 14, :, 3] = lf * (215.0 if state == "Hover" else 135.0)
        opt = Image.alpha_composite(opt, Image.fromarray(np.clip(l_arr, 0, 255).astype(np.uint8), "RGBA"))

        do = ImageDraw.Draw(opt)
        cy_o = (OH - 1) / 2.0
        if state == "Hover":
            do.rectangle((18, 16, 26, OH - 17), fill=hex_rgba(p_an["lunarMistTeal"], 240))
            draw_four_point_star(do, 58, cy_o, 18, 18, 0.28, hex_rgba(p_an["lunarIvoryGlow"], 255))
            draw_four_point_star(do, 58, cy_o, 10, 10, 0.34, hex_rgba(p_an["lunarMistTeal"], 240))
        elif state == "Normal":
            do.rectangle((18, 22, 23, OH - 23), fill=hex_rgba(p_met["borderHighlight"], 195))
            do.polygon([(58, cy_o - 11), (69, cy_o), (58, cy_o + 11), (47, cy_o)], outline=hex_rgba(p_met["borderHighlight"], 215), width=4)
        else:
            do.rectangle((18, 22, 23, OH - 23), fill=hex_rgba(p_met["borderStandard"], 175))
            do.polygon([(58, cy_o - 11), (69, cy_o), (58, cy_o + 11), (47, cy_o)], outline=hex_rgba("#7C7768", 205), width=4)

        save_asset(
            clean_downsample(opt, (ow, oh), sym_tb=True),
            f"Menus/Dialogue/T_Dlg_Option_{state}.png",
            manifest,
            role,
            slice_margin="Left=86, Right=120, Top=14, Bottom=14",
        )

    # 3E. Continue Advance Indicator (48x48 @2x) + Skip/History Icons (64x64 @2x)
    ci_w, ci_h = 48, 48
    CIW, CIH = ci_w * S4, ci_h * S4
    ci = Image.new("RGBA", (CIW, CIH), (0, 0, 0, 0))
    dci = ImageDraw.Draw(ci)
    cc = (CIW - 1) / 2.0
    dci.line((cc - 52, cc - 18, cc, cc + 36, cc + 52, cc - 18), fill=hex_rgba(p_ty["titleGold"], 245), width=12)
    draw_four_point_star(dci, cc, cc - 34, 24, 24, 0.28, hex_rgba(p_an["lunarMistHighlight"], 245))
    save_asset(clean_downsample(ci, (ci_w, ci_h), sym_rgba_lr=True), "Menus/Dialogue/T_Dlg_Continue_Indicator.png", manifest, "无选项对白继续推进微星箭头指示标（Image_ContinueIndicator）")


# ---------------------------------------------------------------------------
# 4. QUEST JOURNAL KIT (UQuestJournalWidget & UQuestListRowWidget)
# ---------------------------------------------------------------------------
def build_quest_journal_kit(tokens: dict, manifest: list[dict]) -> None:
    p_surf = tokens["palette"]["surfaces"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    p_ty = tokens["palette"]["typography"]

    # 4A. 3-State Quest List Row (640x104 @2x)
    qw, qh = 640, 104
    QW, QH = qw * 2, qh * 2
    for state, role, seed in (
        ("Normal", "任务日志左侧列表项（常态：暗石底 + 细底轨）", 401),
        ("Hover", "任务日志左侧列表项（悬停态：柔和暖赭光泽）", 402),
        ("Selected", "任务日志左侧列表项（选中预览态：暖赭内晕 + 左侧月雾青亮脊）", 403),
    ):
        x0, y0, x1, y1 = 14.0, 12.0, QW - 15.0, QH - 13.0
        pts = chamfered_octagon_pts(x0, y0, x1, y1, 20.0)
        im = Image.new("RGBA", (QW, QH), (0, 0, 0, 0))
        fill_col = {
            "Normal": hex_rgba("#1C1B16", 215),
            "Hover": hex_rgba("#29281F", 232),
            "Selected": hex_rgba("#2F2D23", 244),
        }[state]
        ImageDraw.Draw(im).polygon(pts, fill=fill_col)
        if state in ("Hover", "Selected"):
            im = apply_ochre_inner_sheen(im, p_surf, 14.0, 12.0, strength=0.60 if state == "Selected" else 0.34, edge_bias=0.34)
        im = apply_vellum_grain(im, 3.0, seed)

        m = Image.new("RGBA", (QW, QH), (0, 0, 0, 0))
        dm = ImageDraw.Draw(m)
        c_out = hex_rgba(p_met["borderBrightTip"] if state == "Selected" else (p_met["borderHighlight"] if state == "Hover" else p_met["borderMuted"]), 240)
        dm.polygon(pts, outline=c_out, width=5 if state == "Selected" else 4)
        if state == "Selected":
            dm.rectangle((x0 + 10, y0 + 26, x0 + 20, y1 - 26), fill=hex_rgba(p_an["lunarMistTeal"], 240))
            draw_four_point_star(dm, x1 - 36, (QH - 1) / 2.0, 14, 14, 0.30, hex_rgba(p_met["borderBrightTip"], 235))
        comp = Image.alpha_composite(im, apply_pewter_patina(m, 12.0, seed + 10))
        save_asset(
            clean_downsample(comp, (qw, qh), sym_tb=True),
            f"Menus/Quest/T_Quest_Row_{state}.png",
            manifest,
            role,
            slice_margin="Left=42, Right=48, Top=20, Bottom=20",
        )

    # 4B. Quest Objective Row Strip (640x64 @2x — boosted contrast over dark Quest Journal inset!)
    ow, oh = 640, 64
    OW, OH = ow * 2, oh * 2
    yy, xx = np.indices((OH, OW), dtype=np.float32)
    xn = xx / max(1.0, OW - 1.0)
    fade = smoothstep(0.0, 0.025, xn) * smoothstep(1.0, 0.88, xn)
    arr = np.zeros((OH, OW, 4), dtype=np.float32)
    r0, g0, b0 = hex_rgb("#26251D")
    arr[:, :, :3] = [r0, g0, b0]
    arr[:, :, 3] = fade * 224.0
    obj = apply_vellum_grain(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA"), 2.4, 410)
    # Subtle top & bottom oxidized pewter hairlines + crisp left accent spine
    l_arr = np.zeros((OH, OW, 4), dtype=np.float32)
    lr, lg, lb = hex_rgb(p_met["borderStandard"])
    lf = (smoothstep(0.01, 0.03, xn[0]) * smoothstep(0.98, 0.86, xn[0]))[None, :]
    l_arr[4:7, :, :3] = [lr, lg, lb]
    l_arr[4:7, :, 3] = lf * 165.0
    l_arr[OH - 7 : OH - 4, :, :3] = [lr, lg, lb]
    l_arr[OH - 7 : OH - 4, :, 3] = lf * 185.0
    obj = Image.alpha_composite(obj, Image.fromarray(np.clip(l_arr, 0, 255).astype(np.uint8), "RGBA"))
    do = ImageDraw.Draw(obj)
    do.rectangle((14, 14, 21, OH - 15), fill=hex_rgba(p_met["borderHighlight"], 230))
    save_asset(
        clean_downsample(obj, (ow, oh), sym_tb=True),
        "Menus/Quest/T_Quest_Objective_Row_9Slice.png",
        manifest,
        "任务日志右栏子目标行暗底条（高辨识度暖石底 + 上下细线与左脊，适配 UQuestObjectiveRowWidget）",
        slice_margin="Left=32, Right=72, Top=10, Bottom=10",
    )

    # 4C. Quest Status Badges (64x64 @2x)
    S4 = 4
    bw, bh = 64, 64
    BW, BH = bw * S4, bh * S4
    cc = (BW - 1) / 2.0

    # Tracked Star Badge (Antique Gold + Mist-Teal core)
    b1 = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
    d1 = ImageDraw.Draw(b1)
    d1.polygon([(cc, cc - 88), (cc + 88, cc), (cc, cc + 88), (cc - 88, cc)], fill=(22, 21, 16, 225), outline=hex_rgba(p_an["executableGold"], 248), width=10)
    draw_four_point_star(d1, cc, cc, 62, 62, 0.28, hex_rgba(p_an["executableGold"], 252))
    draw_four_point_star(d1, cc, cc, 28, 28, 0.34, hex_rgba(p_an["lunarIvoryGlow"], 255))
    save_asset(clean_downsample(b1, (bw, bh), sym_rgba_lr=True, sym_rgba_tb=True), "Menus/Quest/T_Quest_Badge_Tracked.png", manifest, "全局追踪任务古金星菱徽标（对应 ★）")

    # Active Badge (Mist-Teal Crescent-Star)
    b2 = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
    d2 = ImageDraw.Draw(b2)
    d2.ellipse((cc - 72, cc - 72, cc + 72, cc + 72), outline=hex_rgba(p_met["borderHighlight"], 220), width=8)
    draw_four_point_star(d2, cc, cc, 50, 50, 0.30, hex_rgba(p_an["lunarMistTeal"], 245))
    draw_four_point_star(d2, cc, cc, 22, 22, 0.36, hex_rgba(p_an["lunarIvoryGlow"], 255))
    save_asset(clean_downsample(b2, (bw, bh), sym_rgba_lr=True, sym_rgba_tb=True), "Menus/Quest/T_Quest_Badge_Active.png", manifest, "进行中任务月雾星徽标")

    # Done Badge (Engraved Parchment Check cleanly centered inside Diamond — 0 border collision, smooth rounded elbow!)
    b3 = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
    d3 = ImageDraw.Draw(b3)
    d3.polygon([(cc, cc - 84), (cc + 84, cc), (cc, cc + 84), (cc - 84, cc)], outline=hex_rgba(p_met["borderHighlight"], 225), width=10)
    chk_col = hex_rgba("#D2C6AC", 248)
    p0 = (cc - 30, cc + 2)
    p1 = (cc - 6, cc + 26)
    p2 = (cc + 34, cc - 20)
    w_chk = 13
    r_j = w_chk / 2.0
    d3.line([p0, p1], fill=chk_col, width=w_chk)
    d3.line([p1, p2], fill=chk_col, width=w_chk)
    for px, py in (p0, p1, p2):
        d3.ellipse((px - r_j, py - r_j, px + r_j, py + r_j), fill=chk_col)
    save_asset(clean_downsample(b3, (bw, bh)), "Menus/Quest/T_Quest_Badge_Done.png", manifest, "已完成任务氧化古铜菱形勾选标（居中无碰框 + 圆润拐角）")


# ---------------------------------------------------------------------------
# 5. MENU, CATEGORY & UTILITY MONOCHROME VECTOR GLYPHS (64x64 @2x)
# ---------------------------------------------------------------------------
def build_menu_glyph_icons(tokens: dict, manifest: list[dict]) -> None:
    p_ty = tokens["palette"]["typography"]
    p_met = tokens["palette"]["metalChrome"]
    p_an = tokens["palette"]["animeAccents"]
    S4 = 4
    iw, ih = 64, 64
    IW, IH = iw * S4, ih * S4
    cc = (IW - 1) / 2.0
    col_main = hex_rgba("#CFC6B0", 246)
    col_soft = hex_rgba("#A29B85", 215)
    col_dim = hex_rgba(p_met["borderStandard"], 150)

    def make_glyph(rel: str, role: str, draw_fn, sym_lr: bool = False) -> None:
        im = Image.new("RGBA", (IW, IH), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        draw_fn(d, cc)
        save_asset(clean_downsample(im, (iw, ih), sym_rgba_lr=sym_lr), rel, manifest, role)

    # 5 Inventory Category Icons
    def g_equip(d: ImageDraw.ImageDraw, c: float) -> None:
        # Crossed katana blades + diamond guard
        d.line((c - 72, c + 72, c + 74, c - 74), fill=col_main, width=14)
        d.line((c + 72, c + 72, c - 74, c - 74), fill=col_soft, width=12)
        d.line((c - 58, c + 24, c - 24, c + 58), fill=col_main, width=10)
        d.line((c + 58, c + 24, c + 24, c + 58), fill=col_main, width=10)
        draw_four_point_star(d, c, c, 24, 24, 0.34, col_main)

    def g_consumable(d: ImageDraw.ImageDraw, c: float) -> None:
        # Faceted alchemical tear phial
        d.rectangle((c - 20, c - 86, c + 20, c - 46), fill=col_soft, outline=col_main, width=6)
        d.line((c - 30, c - 84, c + 30, c - 84), fill=col_main, width=10)
        d.polygon([(c - 18, c - 46), (c + 18, c - 46), (c + 64, c + 22), (c + 44, c + 84), (c - 44, c + 84), (c - 64, c + 22)], fill=col_dim, outline=col_main, width=11)
        draw_four_point_star(d, c, c + 26, 22, 26, 0.30, col_main)

    def g_tool(d: ImageDraw.ImageDraw, c: float) -> None:
        # Engraved astrolabe compass tool
        d.ellipse((c - 74, c - 74, c + 74, c + 74), outline=col_main, width=11)
        d.ellipse((c - 44, c - 44, c + 44, c + 44), outline=col_soft, width=6)
        draw_four_point_star(d, c, c, 70, 70, 0.18, col_main)

    def g_quest(d: ImageDraw.ImageDraw, c: float) -> None:
        # Wax-sealed scroll
        d.rounded_rectangle((c - 62, c - 78, c + 62, c + 78), radius=14, fill=col_dim, outline=col_main, width=10)
        d.line((c - 34, c - 36, c + 34, c - 36), fill=col_soft, width=9)
        d.line((c - 34, c - 8, c + 34, c - 8), fill=col_soft, width=9)
        d.ellipse((c - 22, c + 18, c + 22, c + 62), fill=col_main)

    def g_misc(d: ImageDraw.ImageDraw, c: float) -> None:
        # Tied traveler pouch
        d.polygon([(c - 28, c - 78), (c + 28, c - 78), (c + 18, c - 42), (c - 18, c - 42)], fill=col_soft, outline=col_main, width=7)
        d.line((c - 38, c - 42, c + 38, c - 42), fill=col_main, width=11)
        d.polygon([(c - 26, c - 38), (c + 26, c - 38), (c + 72, c + 34), (c + 50, c + 84), (c - 50, c + 84), (c - 72, c + 34)], fill=col_dim, outline=col_main, width=11)

    # Top-level Menu Nav + Utility Icons
    def g_character(d: ImageDraw.ImageDraw, c: float) -> None:
        d.ellipse((c - 34, c - 82, c + 34, c - 14), fill=col_dim, outline=col_main, width=10)
        d.polygon([(c - 74, c + 82), (c - 58, c + 12), (c, c - 4), (c + 58, c + 12), (c + 74, c + 82)], fill=col_dim, outline=col_main, width=10)

    def g_mark_star(d: ImageDraw.ImageDraw, c: float) -> None:
        draw_four_point_star(d, c, c, 82, 82, 0.30, hex_rgba(p_an["executableGold"], 250))
        draw_four_point_star(d, c, c, 34, 34, 0.36, hex_rgba(p_an["lunarIvoryGlow"], 255))

    def g_search(d: ImageDraw.ImageDraw, c: float) -> None:
        d.ellipse((c - 74, c - 74, c + 28, c + 28), outline=col_main, width=12)
        d.line((c + 18, c + 18, c + 78, c + 78), fill=col_main, width=16)

    def g_sort(d: ImageDraw.ImageDraw, c: float) -> None:
        d.line((c - 74, c - 50, c + 74, c - 50), fill=col_main, width=12)
        d.line((c - 54, c, c + 54, c), fill=col_main, width=12)
        d.line((c - 30, c + 50, c + 30, c + 50), fill=col_main, width=12)

    def g_history(d: ImageDraw.ImageDraw, c: float) -> None:
        d.arc((c - 74, c - 74, c + 74, c + 74), start=-45, end=245, fill=col_main, width=12)
        d.polygon([(c - 86, c - 52), (c - 44, c - 72), (c - 56, c - 26)], fill=col_main)
        d.line((c, c - 40, c, c + 4, c + 32, c + 22), fill=col_main, width=11)

    def g_skip(d: ImageDraw.ImageDraw, c: float) -> None:
        d.polygon([(c - 70, c - 58), (c - 8, c), (c - 70, c + 58)], fill=col_main)
        d.polygon([(c - 6, c - 58), (c + 56, c), (c - 6, c + 58)], fill=col_main)
        d.line((c + 68, c - 58, c + 68, c + 58), fill=col_main, width=14)

    make_glyph("Menus/Icons/T_Cat_Icon_Equipment.png", "背包分类图标：装备", g_equip, sym_lr=True)
    make_glyph("Menus/Icons/T_Cat_Icon_Consumable.png", "背包分类图标：消耗品", g_consumable, sym_lr=True)
    make_glyph("Menus/Icons/T_Cat_Icon_Tool.png", "背包分类图标：工具", g_tool, sym_lr=True)
    make_glyph("Menus/Icons/T_Cat_Icon_Quest.png", "背包分类图标：任务道具/任务页", g_quest, sym_lr=True)
    make_glyph("Menus/Icons/T_Cat_Icon_Misc.png", "背包分类图标：其他/背包页", g_misc, sym_lr=True)
    make_glyph("Menus/Icons/T_Menu_Icon_Character.png", "主菜单导航图标：角色属性页", g_character, sym_lr=True)
    make_glyph("Menus/Icons/T_Menu_Icon_MarkStar.png", "背包物品玩家收藏星标", g_mark_star, sym_lr=True)
    make_glyph("Menus/Icons/T_Menu_Icon_Search.png", "搜索框放大镜图标", g_search, sym_lr=False)
    make_glyph("Menus/Icons/T_Menu_Icon_Sort.png", "排序操作图标", g_sort, sym_lr=True)
    make_glyph("Menus/Dialogue/T_Dlg_Icon_History.png", "对话历史回看图标（Button_History）", g_history, sym_lr=False)
    make_glyph("Menus/Dialogue/T_Dlg_Icon_Skip.png", "对话跳过/推进图标（Button_Skip）", g_skip, sym_lr=False)


def main() -> None:
    tokens = json.loads(TOKENS_PATH.read_text(encoding="utf-8"))
    manifest: list[dict] = []

    build_common_chrome(tokens, manifest)
    build_character_kit(tokens, manifest)
    build_dialogue_kit(tokens, manifest)
    build_quest_journal_kit(tokens, manifest)
    build_menu_glyph_icons(tokens, manifest)

    manifest_path = UI_ROOT / "menu_kit_manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Generated {len(manifest)} native-alpha 2x Menu & Dialogue kit PNGs -> {UI_ROOT / 'Menus'}")
    for entry in manifest:
        print(f"  {entry['path']}  {entry['size'][0]}x{entry['size'][1]}  softEdge={entry['softEdgePixels']}")


if __name__ == "__main__":
    main()
