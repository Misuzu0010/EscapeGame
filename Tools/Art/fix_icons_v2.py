"""EscapeGame UI v2 — 2D 道具图标精准去底 + 3D 武器图标赛璐璐精修管线。

修复 1:1 像素质检发现的 5 项图标瑕疵：
1. T_Icon_Potion_Stamina: 从纯 #7E7E7E 灰底原图做外缘漫水去底，彻底消除瓶身玻璃高光被误抠出的 2 个破洞。
2. T_Icon_Potion_Buff: 外缘漫水去底 + 仅挖空左上弯月与瓶身之间单块中性灰封闭缝隙，保留右下金属弯角高光 0 破洞。
3. T_Icon_Key_Sanctum: 外缘漫水去底 + 完整挖空钥匙柄古铜雕花内部所有中性灰镂空腔，保留古铜与月雾青宝石。
4. T_Icon_Weapon_Katana_Yuno & T_Icon_Weapon_Sashimi: 去除 UE 深褐棚拍背景混色黑边，提亮刀锋金属对比，
   加极克制的 1.5px 赛璐璐暗墨描边（#1A1814）并优化太刀在 64px 快捷栏下的轮廓存在感，与 2D 图标画风统一。

用法：python Tools/Art/fix_icons_v2.py
"""

from __future__ import annotations

from collections import deque
from pathlib import Path
import numpy as np
from PIL import Image, ImageEnhance, ImageFilter

PROJECT_ROOT = Path(__file__).resolve().parents[2]
UI_ROOT = PROJECT_ROOT / "SourceArt" / "UI_v2"
ICONS_DIR = UI_ROOT / "Icons"
STUDIO_RAW = UI_ROOT / "StudioRaw"
ARTIFACT_DIR = Path(r"C:\Users\李\.gemini\antigravity\brain\78396a27-8fb9-4302-9107-0c0762e43d66")


def bleed_transparent_rgb(img: Image.Image, iterations: int = 8) -> Image.Image:
    """向全透明外缘扩散前景色 RGB，防止 UE 双线性滤波缩放产生黑边或灰边。"""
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


def premult_resize(img: Image.Image, size: tuple[int, int]) -> Image.Image:
    """先外扩干净前景 RGB，再分离缩放 RGB 与 Alpha（杜绝 Lanczos 除法过冲产生的 [255,255,255] 白边噪点！）。"""
    bled = bleed_transparent_rgb(img.convert("RGBA"), iterations=12)
    rgb_res = bled.convert("RGB").resize(size, Image.Resampling.LANCZOS)
    a_res = bled.split()[3].resize(size, Image.Resampling.BILINEAR)
    a_arr = np.asarray(a_res).copy()
    a_arr[a_arr < 5] = 0
    out = Image.merge("RGBA", (*rgb_res.split(), Image.fromarray(a_arr, "L")))
    return bleed_transparent_rgb(out, iterations=8)


def connected_components_4(mask: np.ndarray) -> tuple[np.ndarray, list[dict]]:
    """纯 NumPy/Python 快速 4-邻域连通域标记（不依赖 scipy）。"""
    h, w = mask.shape
    labels = np.zeros((h, w), dtype=np.int32)
    comps: list[dict] = []
    cur = 0
    ys, xs = np.nonzero(mask)
    for y0, x0 in zip(ys.tolist(), xs.tolist()):
        if labels[y0, x0] != 0:
            continue
        cur += 1
        q = deque([(y0, x0)])
        labels[y0, x0] = cur
        area = 0
        sy = 0
        sx = 0
        miny, maxy, minx, maxx = y0, y0, x0, x0
        touches_border = False
        while q:
            y, x = q.popleft()
            area += 1
            sy += y
            sx += x
            if y < miny:
                miny = y
            if y > maxy:
                maxy = y
            if x < minx:
                minx = x
            if x > maxx:
                maxx = x
            if y == 0 or y == h - 1 or x == 0 or x == w - 1:
                touches_border = True
            if y > 0 and mask[y - 1, x] and labels[y - 1, x] == 0:
                labels[y - 1, x] = cur
                q.append((y - 1, x))
            if y + 1 < h and mask[y + 1, x] and labels[y + 1, x] == 0:
                labels[y + 1, x] = cur
                q.append((y + 1, x))
            if x > 0 and mask[y, x - 1] and labels[y, x - 1] == 0:
                labels[y, x - 1] = cur
                q.append((y, x - 1))
            if x + 1 < w and mask[y, x + 1] and labels[y, x + 1] == 0:
                labels[y, x + 1] = cur
                q.append((y, x + 1))
        comps.append(
            {
                "id": cur,
                "area": area,
                "cy": sy / area,
                "cx": sx / area,
                "bbox": (minx, miny, maxx, maxy),
                "border": touches_border,
            }
        )
    return labels, comps


def cutout_flat_grey_2d_icon(
    src_path: Path,
    dst_path: Path,
    *,
    outer_dist_thresh: float = 20.0,
    outer_sat_thresh: float = 14.0,
    interior_cutout: bool = False,
    interior_dist_thresh: float = 22.0,
    interior_sat_thresh: float = 12.0,
    interior_min_area: int = 120,
    interior_region_filter=None,
    fit_ratio: float = 0.84,
) -> None:
    rgb = np.asarray(Image.open(src_path).convert("RGB")).astype(np.float32)
    h, w, _ = rgb.shape

    # Estimate flat studio grey background from outer 10px border median
    border = np.concatenate(
        [
            rgb[:10, :, :].reshape(-1, 3),
            rgb[-10:, :, :].reshape(-1, 3),
            rgb[:, :10, :].reshape(-1, 3),
            rgb[:, -10:, :].reshape(-1, 3),
        ],
        axis=0,
    )
    bg_col = np.median(border, axis=0)
    dist = np.linalg.norm(rgb - bg_col[None, None, :], axis=2)
    sat = rgb.max(axis=2) - rgb.min(axis=2)

    # 1. Outer background via perimeter-touching connected components
    outer_cand = (dist < outer_dist_thresh) & (sat < outer_sat_thresh)
    labels_out, comps_out = connected_components_4(outer_cand)
    bg_mask = np.zeros((h, w), dtype=bool)
    for c in comps_out:
        if c["border"]:
            bg_mask |= labels_out == c["id"]

    # 2. Optional targeted interior background cavities (e.g. Key filigree / Buff crescent loop)
    cut_cavities = []
    if interior_cutout:
        int_cand = (~bg_mask) & (dist < interior_dist_thresh) & (sat < interior_sat_thresh)
        labels_int, comps_int = connected_components_4(int_cand)
        lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]
        for c in comps_int:
            if c["area"] < interior_min_area:
                continue
            if interior_region_filter is not None and not interior_region_filter(c, w, h):
                continue
            comp_m = labels_int == c["id"]
            # For small cavities (< 220px at 1024x1024), verify they are enclosed by DARK cel-ink outline
            # rather than surrounded by bright silver/bronze metallic highlights!
            if c["area"] < 220:
                x0, y0, x1, y1 = c["bbox"]
                px0, py0 = max(0, x0 - 3), max(0, y0 - 3)
                px1, py1 = min(w, x1 + 4), min(h, y1 + 4)
                sub_m = comp_m[py0:py1, px0:px1]
                sub_dil = np.asarray(Image.fromarray(sub_m.astype(np.uint8) * 255, "L").filter(ImageFilter.MaxFilter(5))) > 128
                ring_m = sub_dil & (~sub_m)
                ring_lum = float(lum[py0:py1, px0:px1][ring_m].mean()) if np.any(ring_m) else 255.0
                if ring_lum > 88.0:
                    continue
            bg_mask |= comp_m
            cut_cavities.append(c)

    # 3. Clean up any tiny disconnected dust specks outside the main foreground object
    fg_raw = ~bg_mask
    fg_labels, fg_comps = connected_components_4(fg_raw)
    if fg_comps:
        max_area = max(c["area"] for c in fg_comps)
        keep_fg = np.zeros((h, w), dtype=bool)
        for c in fg_comps:
            if c["area"] >= max(60, int(max_area * 0.002)):
                keep_fg |= fg_labels == c["id"]
        bg_mask = ~keep_fg

    # 3b. Fill tiny accidental interior pinholes inside opaque fg (respect interior_min_area when cutting cavities!)
    bg_l2, bg_c2 = connected_components_4(bg_mask)
    pinhole_cap = interior_min_area if interior_cutout else 10**9
    for c in bg_c2:
        if (not c["border"]) and c["area"] < pinhole_cap:
            bg_mask[bg_l2 == c["id"]] = False

    # 4. Soft 1.5px edge transition + grey-fringe color unmixing on boundary ring
    # Find 2px boundary ring inside foreground adjacent to bg_mask
    bg_dil1 = np.asarray(Image.fromarray(bg_mask.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3))) > 0
    bg_dil2 = np.asarray(Image.fromarray(bg_dil1.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3))) > 0
    fg_edge1 = (~bg_mask) & bg_dil1
    fg_edge2 = (~bg_mask) & bg_dil2 & (~fg_edge1)

    alpha = np.where(bg_mask, 0.0, 1.0).astype(np.float32)

    # On the 1px outer fg rim, compute proportional alpha from distance to grey bg if close to bg
    edge_t1 = np.clip((dist - (outer_dist_thresh * 0.55)) / max(1.0, outer_dist_thresh * 1.45), 0.0, 1.0)
    alpha[fg_edge1] = np.minimum(alpha[fg_edge1], np.where(sat[fg_edge1] < 22.0, edge_t1[fg_edge1], np.maximum(0.65, edge_t1[fg_edge1])))

    # Slight feather on 2px rim only when still grey-ish
    edge_t2 = np.clip((dist - (outer_dist_thresh * 0.45)) / max(1.0, outer_dist_thresh * 1.15), 0.0, 1.0)
    alpha[fg_edge2] = np.where(
        (sat[fg_edge2] < 16.0) & (dist[fg_edge2] < outer_dist_thresh * 1.5),
        np.minimum(alpha[fg_edge2], edge_t2[fg_edge2]),
        alpha[fg_edge2],
    )

    # Color unmixing on semi-transparent boundary pixels so grey studio background never leaks as halo
    out_rgb = rgb.copy()
    semi = (alpha > 0.06) & (alpha < 0.99)
    if np.any(semi):
        a_s = alpha[semi][:, None]
        unmixed = (rgb[semi] - (1.0 - a_s) * bg_col[None, :]) / np.maximum(a_s, 0.25)
        out_rgb[semi] = np.clip(unmixed, 0, 255)

    # Dark cel-ink edge decontamination: bleed clean solid-interior RGB outward onto outermost semi-alpha rim
    # whenever a semi-alpha pixel is noticeably brighter/greyer than its adjacent solid dark outline!
    solid_inner = (~bg_mask) & (~bg_dil2)
    solid_rgba = Image.fromarray(
        np.dstack([np.clip(np.round(rgb), 0, 255).astype(np.uint8), np.where(solid_inner, 255, 0).astype(np.uint8)]),
        "RGBA",
    )
    solid_bled = np.asarray(bleed_transparent_rgb(solid_rgba, iterations=6))[:, :, :3].astype(np.float32)
    lum_out = 0.299 * out_rgb[:, :, 0] + 0.587 * out_rgb[:, :, 1] + 0.114 * out_rgb[:, :, 2]
    lum_ref = 0.299 * solid_bled[:, :, 0] + 0.587 * solid_bled[:, :, 1] + 0.114 * solid_bled[:, :, 2]
    # Replace grey-contaminated outer fringe pixels (semi-alpha or 1px outer fg rim) with clean adjacent interior color
    fringe_fix = (semi | fg_edge1) & ((lum_out > lum_ref + 18.0) | (sat < 16.0))
    out_rgb[fringe_fix] = solid_bled[fringe_fix]

    # Also zero out tiny alpha < 0.06
    alpha[alpha < 0.06] = 0.0

    # Slight 0.6px anti-alias smoothing ONLY on the alpha channel near boundary
    alpha_u8 = np.clip(np.round(alpha * 255.0), 0, 255).astype(np.uint8)
    alpha_smooth = np.asarray(Image.fromarray(alpha_u8, "L").filter(ImageFilter.GaussianBlur(radius=0.65)))
    # Preserve solid interior away from boundary (never dim solid glass/metal!)
    solid_core = (~bg_mask) & (~bg_dil2)
    alpha_final = np.where(solid_core, 255, alpha_smooth)
    alpha_final[bg_mask & (~fg_edge1)] = 0

    full = Image.fromarray(
        np.dstack([np.clip(np.round(out_rgb), 0, 255).astype(np.uint8), alpha_final]),
        "RGBA",
    )
    # Bleed ONLY from clean interior pixels (a >= 180) so pale residual outer edge never bleeds into alpha=0
    clean_seed = np.asarray(full).copy()
    clean_seed[clean_seed[:, :, 3] < 160, 3] = 0
    bled_clean_rgb = np.asarray(bleed_transparent_rgb(Image.fromarray(clean_seed, "RGBA"), iterations=10))[:, :, :3]
    full_arr = np.asarray(full).copy()
    weak_edge = full_arr[:, :, 3] < 180
    full_arr[weak_edge, :3] = bled_clean_rgb[weak_edge]
    full = Image.fromarray(full_arr, "RGBA")

    # Tight crop & center in 256x256 with fit_ratio
    a_arr = np.asarray(full)[:, :, 3]
    ys, xs = np.nonzero(a_arr > 16)
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    cropped = full.crop((x0, y0, x1, y1))

    cw, ch = cropped.size
    target_box = int(round(256 * fit_ratio))
    scale = min(target_box / cw, target_box / ch)
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resized = premult_resize(cropped, (nw, nh))

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    ox = (256 - nw) // 2
    oy = (256 - nh) // 2
    canvas.paste(resized, (ox, oy))
    canvas = bleed_transparent_rgb(canvas, iterations=8)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst_path)

    # Diagnostic summary
    ca = np.asarray(canvas)[:, :, 3]
    # Check interior transparent holes inside solid fg
    bg_check_labels, bg_check_comps = connected_components_4(ca < 24)
    int_holes = [c for c in bg_check_comps if not c["border"]]
    print(
        f"[2D OK] {dst_path.name}: bg={bg_col.round(1).tolist()} | cut_cavities={len(cut_cavities)} "
        f"{[(c['area'], (round(c['cx']), round(c['cy']))) for c in cut_cavities]} | "
        f"final_opaque={(ca > 200).sum()} | final_int_holes={len(int_holes)} "
        f"{[(c['area'], (round(c['cx']), round(c['cy']))) for c in int_holes]}"
    )


def polish_3d_weapon_icon(
    fg_path: Path,
    bg_path: Path,
    dst_path: Path,
    *,
    diff_thresh: float = 11.0,
    rotate_ccw_deg: float = 45.0,
    fit_ratio: float = 0.89,
    contrast_boost: float = 1.24,
    brightness_boost: float = 1.12,
    outline_px_1024: int = 5,
    outline_color: tuple[int, int, int] = (24, 21, 16),
    blade_bold_dilate: int = 0,
) -> None:
    """从 UE 5.7 0噪点 FG/BG 棚拍对重新精抠 3D 武器，消除深褐黑边、增强刃面质感并加克制赛璐璐暗墨描边。"""
    fg = np.asarray(Image.open(fg_path).convert("RGB")).astype(np.float32)
    bg = np.asarray(Image.open(bg_path).convert("RGB")).astype(np.float32)
    diff = np.linalg.norm(fg - bg, axis=2)

    # Clean binary mask of weapon from 0.00-noise studio shot
    raw_mask = diff > diff_thresh
    labels, comps = connected_components_4(raw_mask)
    if not comps:
        raise RuntimeError(f"No weapon pixels found in {fg_path}")
    biggest = max(comps, key=lambda c: c["area"])
    mask = labels == biggest["id"]

    # Fill any tiny interior holes inside weapon silhouette
    inv_labels, inv_comps = connected_components_4(~mask)
    for c in inv_comps:
        if not c["border"] and c["area"] < 1500:
            mask |= inv_labels == c["id"]

    # Clean 1px eroded interior so dark brown BG spill along 1px AA edge is stripped BEFORE outline!
    mask_u8 = mask.astype(np.uint8) * 255
    mask_eroded = np.asarray(Image.fromarray(mask_u8, "L").filter(ImageFilter.MinFilter(3))) > 128

    # Optionally broaden super-thin katana slightly (1px at 1024) by dilating interior RGB + mask gently
    if blade_bold_dilate > 0:
        # First bleed clean interior RGB outward 2px so dilated blade keeps steel brightness, never BG brown
        tmp_rgba = Image.fromarray(
            np.dstack([fg.astype(np.uint8), np.where(mask_eroded, 255, 0).astype(np.uint8)]),
            "RGBA",
        )
        tmp_bled = bleed_transparent_rgb(tmp_rgba, iterations=blade_bold_dilate + 2)
        fg_clean = np.asarray(tmp_bled)[:, :, :3].astype(np.float32)
        m_img = Image.fromarray(mask_u8, "L")
        for _ in range(blade_bold_dilate):
            m_img = m_img.filter(ImageFilter.MaxFilter(3))
        weapon_mask = np.asarray(m_img) > 128
    else:
        tmp_rgba = Image.fromarray(
            np.dstack([fg.astype(np.uint8), np.where(mask_eroded, 255, 0).astype(np.uint8)]),
            "RGBA",
        )
        tmp_bled = bleed_transparent_rgb(tmp_rgba, iterations=3)
        fg_clean = np.asarray(tmp_bled)[:, :, :3].astype(np.float32)
        weapon_mask = mask

    # Enhance blade steel contrast & clarity (subtle warm anime-metallic finish)
    fg_img = Image.fromarray(np.clip(np.round(fg_clean), 0, 255).astype(np.uint8), "RGB")
    fg_img = ImageEnhance.Brightness(fg_img).enhance(brightness_boost)
    fg_img = ImageEnhance.Contrast(fg_img).enhance(contrast_boost)
    fg_img = ImageEnhance.Sharpness(fg_img).enhance(1.35)
    fg_enh = np.asarray(fg_img).astype(np.float32)

    # Build crisp cel-ink outline around weapon_mask (matches 2D cel-ink icons seamlessly!)
    wmask_u8 = weapon_mask.astype(np.uint8) * 255
    # Exact Euclidean-like circular dilation via MaxFilter + gentle blur threshold
    out_img = Image.fromarray(wmask_u8, "L")
    for _ in range(max(1, outline_px_1024)):
        out_img = out_img.filter(ImageFilter.MaxFilter(3))
    outline_alpha = np.asarray(out_img.filter(ImageFilter.GaussianBlur(radius=1.0))).astype(np.float32) / 255.0
    outline_alpha = np.clip((outline_alpha - 0.12) / 0.72, 0.0, 1.0)

    # Inner weapon alpha (smooth 0.8px anti-alias between steel interior and dark ink outline)
    inner_alpha = np.asarray(Image.fromarray(wmask_u8, "L").filter(ImageFilter.GaussianBlur(radius=0.7))).astype(np.float32) / 255.0

    # Composite: crisp cel-ink outline underneath, clean steel weapon on top
    out_col = np.array(outline_color, dtype=np.float32)[None, None, :]
    comp_rgb = out_col * (1.0 - inner_alpha[:, :, None]) + fg_enh * inner_alpha[:, :, None]
    comp_a = np.maximum(outline_alpha, inner_alpha)
    comp_a[comp_a < 0.04] = 0.0

    full = Image.fromarray(
        np.dstack([np.clip(np.round(comp_rgb), 0, 255).astype(np.uint8), np.clip(np.round(comp_a * 255.0), 0, 255).astype(np.uint8)]),
        "RGBA",
    )
    full = bleed_transparent_rgb(full, iterations=8)

    # Rotate to classic RPG 45-deg diagonal (hilt bottom-left -> blade tip top-right) BEFORE cropping!
    # Separate bled-RGB + Alpha rotation avoids any division overshoot specks!
    if abs(rotate_ccw_deg) > 0.1:
        bled_r = bleed_transparent_rgb(full, iterations=12)
        rgb_rot = bled_r.convert("RGB").rotate(rotate_ccw_deg, resample=Image.Resampling.BICUBIC, expand=True)
        a_rot = bled_r.split()[3].rotate(rotate_ccw_deg, resample=Image.Resampling.BILINEAR, expand=True)
        ar = np.asarray(a_rot).copy()
        ar[ar < 6] = 0
        full = bleed_transparent_rgb(Image.merge("RGBA", (*rgb_rot.split(), Image.fromarray(ar, "L"))), iterations=8)

    # Tight crop & center in 256x256
    a_arr = np.asarray(full)[:, :, 3]
    ys, xs = np.nonzero(a_arr > 16)
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    cropped = full.crop((x0, y0, x1, y1))

    cw, ch = cropped.size
    target_box = int(round(256 * fit_ratio))
    scale = min(target_box / cw, target_box / ch)
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resized = premult_resize(cropped, (nw, nh))

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    ox = (256 - nw) // 2
    oy = (256 - nh) // 2
    canvas.paste(resized, (ox, oy))
    canvas = bleed_transparent_rgb(canvas, iterations=8)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst_path)

    ca = np.asarray(canvas)[:, :, 3]
    cov = (ca > 128).sum() / (256 * 256) * 100.0
    print(f"[3D OK] {dst_path.name}: crop={cw}x{ch} -> {nw}x{nh} | coverage={cov:.2f}% | opaque={(ca > 200).sum()}")


def main() -> None:
    # 1. Stamina Elixir (closed silhouette -> 0 interior cutout -> 0 glass holes!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "stamina_elixir_phial_icon_1796017862266.jpg",
        ICONS_DIR / "T_Icon_Potion_Stamina.png",
        outer_dist_thresh=20.0,
        outer_sat_thresh=14.0,
        interior_cutout=False,
        fit_ratio=0.84,
    )

    # 2. Astral Buff Flask (cut ONLY the single large neutral-grey crescent wedge >= 2500px at 1024x1024;
    #    metal horn tip stays 100% solid!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "icon_astral_buff_flask_final_1796017897893.jpg",
        ICONS_DIR / "T_Icon_Potion_Buff.png",
        outer_dist_thresh=22.0,
        outer_sat_thresh=15.0,
        interior_cutout=True,
        interior_dist_thresh=22.0,
        interior_sat_thresh=13.0,
        interior_min_area=2000,
        fit_ratio=0.84,
    )

    # 3. Sanctum Key (strict neutral-grey dist<24, sat<13 + dark-ink ring guard for small pockets -> 0 metal holes!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "icon_sanctumkey_bronze_v2_1796017876709.jpg",
        ICONS_DIR / "T_Icon_Key_Sanctum.png",
        outer_dist_thresh=22.0,
        outer_sat_thresh=15.0,
        interior_cutout=True,
        interior_dist_thresh=24.0,
        interior_sat_thresh=13.0,
        interior_min_area=18,
        interior_region_filter=lambda c, w, h: c["cx"] < 540 and c["cy"] < 540,
        fit_ratio=0.84,
    )

    # 4. 3D Weapon: Katana_Yuno (rotate +225 deg -> bottom-left hilt to top-right tip, +41% diagonal scale!)
    polish_3d_weapon_icon(
        STUDIO_RAW / "katana_topdown_fg.png",
        STUDIO_RAW / "katana_topdown_bg.png",
        ICONS_DIR / "T_Icon_Weapon_Katana_Yuno.png",
        diff_thresh=10.5,
        rotate_ccw_deg=225.0,
        fit_ratio=0.90,
        contrast_boost=1.30,
        brightness_boost=1.20,
        outline_px_1024=6,
        blade_bold_dilate=2,
    )

    # 5. 3D Weapon: Sashimi_V2 (rotate +45 deg -> bottom-left hilt to top-right tip, +41% diagonal scale!)
    polish_3d_weapon_icon(
        STUDIO_RAW / "sashimi_v2_lit.png",
        STUDIO_RAW / "sashimi_v2_bg.png",
        ICONS_DIR / "T_Icon_Weapon_Sashimi.png",
        diff_thresh=10.5,
        rotate_ccw_deg=45.0,
        fit_ratio=0.88,
        contrast_boost=1.24,
        brightness_boost=1.14,
        outline_px_1024=6,
        blade_bold_dilate=1,
    )

    # 6. Phase 2 Equipment Icons (4 new 2D cel-ink icons for Character 11-Slot & Inventory Grid)
    # 6a. Astral Laurel Diadem (Helmet — cut genuine enclosed gaps inside crown with dark-ink guard)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "t_icon_diadem_astrallaurel_1796031109402.jpg",
        ICONS_DIR / "T_Icon_Armor_AstralLaurel.png",
        outer_dist_thresh=22.0,
        outer_sat_thresh=15.0,
        interior_cutout=True,
        interior_dist_thresh=22.0,
        interior_sat_thresh=12.0,
        interior_min_area=200,
        fit_ratio=0.84,
    )
    # 6b. Lunar Silk & Pewter Cuirass (Chest — closed solid silhouette, 0 interior holes!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "lunar_silk_pewter_cuirass_icon_1796031097019.jpg",
        ICONS_DIR / "T_Icon_Armor_LunarCuirass.png",
        outer_dist_thresh=20.0,
        outer_sat_thresh=14.0,
        interior_cutout=False,
        fit_ratio=0.84,
    )
    # 6c. Astral Fragment Talisman (Amulet — cut top cord loop hole only, medallion stays 100% solid!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "astral_fragment_talisman_icon_v3_1796031133723.jpg",
        ICONS_DIR / "T_Icon_Accessory_CrescentTalisman.png",
        outer_dist_thresh=22.0,
        outer_sat_thresh=15.0,
        interior_cutout=True,
        interior_dist_thresh=22.0,
        interior_sat_thresh=12.0,
        interior_min_area=350,
        interior_region_filter=lambda c, w, h: c["cy"] < 380,
        fit_ratio=0.84,
    )
    # 6d. Band of the Waning Moon (Ring — cut central ring band opening cleanly!)
    cutout_flat_grey_2d_icon(
        ARTIFACT_DIR / "band_of_the_waning_moon_icon_1796031098365.jpg",
        ICONS_DIR / "T_Icon_Accessory_LunarRing.png",
        outer_dist_thresh=22.0,
        outer_sat_thresh=15.0,
        interior_cutout=True,
        interior_dist_thresh=24.0,
        interior_sat_thresh=13.0,
        interior_min_area=600,
        fit_ratio=0.84,
    )


if __name__ == "__main__":
    main()
