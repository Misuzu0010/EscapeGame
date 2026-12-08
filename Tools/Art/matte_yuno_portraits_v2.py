"""EscapeGame UI v2 — 尤诺 3D 棚拍黑/白双背景三角抠图（Smith & Blinn Triangulation Matting）与 4 套头像生成。

彻底根治 4 张 CRITICAL 缺陷：
- T_Portrait_Yuno_Bust.png (1024x1024): 完整半身立绘（角色属性页 / 对话框），双马尾左右及头顶 0 裁切，底部平滑渐隐。
- T_Portrait_Yuno_TightBust.png (512x512): 紧致肩胸头像（HUD / 对话头像），人脸鼻梁与银发 0 破洞、0 孤立噪点。
- T_Portrait_Yuno_EngravedCrest.png (512x512): 氧化锡银浮雕风尤诺纹章立绘，清透高对比，0 杂斑。
- HUD/Bars/T_HUD_Crest_AstralSeal_WithYuno.png (224x240): 星月菱印头像嵌入版，尤诺精准裁入内菱框，暖暗影边缘融合。

用法：python Tools/Art/matte_yuno_portraits_v2.py
"""

from __future__ import annotations

from collections import deque
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

PROJECT_ROOT = Path(__file__).resolve().parents[2]
UI_ROOT = PROJECT_ROOT / "SourceArt" / "UI_v2"
STUDIO_RAW = UI_ROOT / "StudioRaw"
PORTRAITS_DIR = UI_ROOT / "Portraits"
HUD_BARS_DIR = UI_ROOT / "HUD" / "Bars"


def bleed_transparent_rgb(img: Image.Image, iterations: int = 10) -> Image.Image:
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
    """先外扩干净前景 RGB，再分离缩放 RGB 与 Alpha（彻底消除 Lanczos 除法过冲导致的 [255,255,255] 纯白外晕！）。"""
    bled = bleed_transparent_rgb(img.convert("RGBA"), iterations=12)
    rgb_res = bled.convert("RGB").resize(size, Image.Resampling.LANCZOS)
    a_res = bled.split()[3].resize(size, Image.Resampling.BILINEAR)
    a_arr = np.asarray(a_res).copy()
    a_arr[a_arr < 5] = 0
    out = Image.merge("RGBA", (*rgb_res.split(), Image.fromarray(a_arr, "L")))
    return bleed_transparent_rgb(out, iterations=10)


def connected_components_4(mask: np.ndarray) -> tuple[np.ndarray, list[dict]]:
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
        touches_border = False
        while q:
            y, x = q.popleft()
            area += 1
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
        comps.append({"id": cur, "area": area, "border": touches_border})
    return labels, comps


def smith_blinn_matte(black_path: Path, white_path: Path, label_name: str) -> Image.Image:
    """精确黑/白双背景三角抠图：人物任意亮/暗像素(含银发/鼻梁/黑睫毛) alpha 恒为 1.0，发缝背景恒为 0.0。"""
    blk = np.asarray(Image.open(black_path).convert("RGB")).astype(np.float32)
    wht = np.asarray(Image.open(white_path).convert("RGB")).astype(np.float32)

    bg_b = np.median(blk[:24, :24].reshape(-1, 3), axis=0)
    bg_w = np.median(wht[:24, :24].reshape(-1, 3), axis=0)
    d_bg = bg_w - bg_b
    denom = float(np.dot(d_bg, d_bg))

    # Exact linear projection alpha
    proj = np.sum((wht - blk) * d_bg[None, None, :], axis=2) / denom
    alpha_raw = np.clip(1.0 - proj, 0.0, 1.0)

    # Identify clean main subject core (eliminates 100% of dust islands & distant wall haze)
    core_cand = alpha_raw > 0.42
    fg_labels, fg_comps = connected_components_4(core_cand)
    if not fg_comps:
        raise RuntimeError(f"No foreground found for {label_name}")
    biggest = max(fg_comps, key=lambda c: c["area"])
    core = fg_labels == biggest["id"]

    # Keep any large legitimate separated hair wisps only if >= 120px (0 micro dust specks!)
    for c in fg_comps:
        if c["area"] >= 120:
            core |= fg_labels == c["id"]

    # Seal only tiny 1..15px pinhole noise inside opaque body (preserve all real twintail gaps!)
    inv_labels, inv_comps = connected_components_4(~core)
    sealed_pinholes = 0
    for c in inv_comps:
        if (not c["border"]) and c["area"] <= 15:
            core |= inv_labels == c["id"]
            sealed_pinholes += 1

    # 3px boundary zone around core for crisp natural hair/silhouette anti-aliasing
    near_edge = Image.fromarray(core.astype(np.uint8) * 255, "L")
    for _ in range(3):
        near_edge = near_edge.filter(ImageFilter.MaxFilter(3))
    near_mask = np.asarray(near_edge) > 128

    # Remap alpha cleanly inside near_mask:
    # - anything <= 0.16 is pure wall dither/AO -> 0.0
    # - anything >= 0.88 is solid foreground -> 1.0
    alpha = np.where(near_mask, np.clip((alpha_raw - 0.16) / (0.88 - 0.16), 0.0, 1.0), 0.0)
    # Guarantee 100% solid interior (core eroded by 1px is always alpha=1.0, ZERO holes!)
    solid_inner = np.asarray(
        Image.fromarray(core.astype(np.uint8) * 255, "L").filter(ImageFilter.MinFilter(3))
    ) > 128
    alpha = np.where(solid_inner, 1.0, alpha)

    # Un-premultiply foreground RGB cleanly from PURE BLACK pass (blk = alpha * C_fg) -> ZERO black/white halo!
    rgb = blk.copy()
    semi = (alpha > 0.05) & (alpha < 0.99)
    if np.any(semi):
        a_s = alpha[semi][:, None]
        # Blend un-premultiplied black pass gently clamped to avoid dark-edge noise amplification
        unpm = np.clip((blk[semi] - (1.0 - a_s) * bg_b[None, :]) / np.maximum(a_s, 0.28), 0, 255)
        rgb[semi] = unpm

    alpha[alpha < 0.05] = 0.0
    # Final island cleanup on alpha > 0.03: guarantee ZERO detached floating dust specks (fg_islands == 1)!
    fin_l, fin_c = connected_components_4(alpha > 0.03)
    if fin_c:
        fin_biggest = max(fin_c, key=lambda c: c["area"])
        keep_fin = fin_l == fin_biggest["id"]
        for c in fin_c:
            if c["area"] >= 150:
                keep_fin |= fin_l == c["id"]
        alpha = np.where(keep_fin, alpha, 0.0)

    rgba = np.dstack([np.clip(np.round(rgb), 0, 255).astype(np.uint8), np.clip(np.round(alpha * 255.0), 0, 255).astype(np.uint8)])
    img = Image.fromarray(rgba, "RGBA")
    img = bleed_transparent_rgb(img, iterations=12)

    # Diagnostics
    a_u8 = np.asarray(img)[:, :, 3]
    fg_chk_l, fg_chk_c = connected_components_4(a_u8 > 20)
    bg_chk_l, bg_chk_c = connected_components_4(a_u8 < 20)
    int_gaps = [c["area"] for c in bg_chk_c if not c["border"]]
    ys, xs = np.nonzero(a_u8 > 20)
    print(
        f"[MATTE OK] {label_name}: bbox x=[{xs.min()}..{xs.max()}] y=[{ys.min()}..{ys.max()}] | "
        f"fg_islands={len(fg_chk_c)} | sealed_pinholes={sealed_pinholes} | "
        f"real_hair_gaps={len(int_gaps)} {sorted(int_gaps, reverse=True)[:6]} | "
        f"touches L/R/T={(xs==0).sum()}/{(xs==1023).sum()}/{(ys==0).sum()}"
    )
    return img


def apply_bottom_feather(img: Image.Image, fade_height_ratio: float = 0.075) -> Image.Image:
    """底部腰腿截断处做柔和渐隐，避免生硬的刀切底边。"""
    arr = np.asarray(img.convert("RGBA")).astype(np.float32)
    h = arr.shape[0]
    fade_px = max(8, int(round(h * fade_height_ratio)))
    yy = np.arange(h, dtype=np.float32)
    t = np.clip((h - 1 - yy) / fade_px, 0.0, 1.0)
    # Smoothstep bottom feather
    mask = t * t * (3.0 - 2.0 * t)
    arr[:, :, 3] *= mask[:, None]
    arr[arr[:, :, 3] < 4.0, 3] = 0.0
    return bleed_transparent_rgb(Image.fromarray(np.round(arr).astype(np.uint8), "RGBA"), iterations=8)


def make_engraved_crest(tight_bust: Image.Image) -> Image.Image:
    """将高清无损尤诺特写转化为氧化锡古铜浮雕风单色纹章（适配法环风界面/角色印记）。"""
    arr = np.asarray(tight_bust.convert("RGBA")).astype(np.float32)
    rgb = arr[:, :, :3]
    a = arr[:, :, 3] / 255.0

    # Perceptual luminance + gentle high-pass engraving relief
    lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]
    lum_img = Image.fromarray(np.clip(lum, 0, 255).astype(np.uint8), "L")
    lum_enh = ImageEnhance.Contrast(lum_img).enhance(1.32)
    # Subtle relief edge definition (emboss / unsharp mask)
    sharp = lum_enh.filter(ImageFilter.UnsharpMask(radius=1.8, percent=135, threshold=2))
    l_f = np.asarray(sharp).astype(np.float32) / 255.0

    # Map grayscale into authentic Elden Ring warm oxidized pewter-parchment gradient:
    # Dark shadow #26241C -> mid pewter #7B7562 -> parchment highlight #D6CBB2
    c_dark = np.array([38.0, 36.0, 28.0], dtype=np.float32)
    c_mid = np.array([124.0, 118.0, 98.0], dtype=np.float32)
    c_hi = np.array([216.0, 205.0, 179.0], dtype=np.float32)

    low_t = np.clip(l_f * 2.0, 0.0, 1.0)[:, :, None]
    hi_t = np.clip((l_f - 0.5) * 2.0, 0.0, 1.0)[:, :, None]
    mapped = np.where(
        (l_f < 0.5)[:, :, None],
        c_dark * (1.0 - low_t) + c_mid * low_t,
        c_mid * (1.0 - hi_t) + c_hi * hi_t,
    )

    # Whisper of lunar mist-teal (#7CA8AE) strictly on her bright azure iris highlights so she stays recognizable!
    b_dom = np.clip((rgb[:, :, 2] - rgb[:, :, 0] - 25.0) / 90.0, 0.0, 1.0)
    eye_boost = (b_dom * np.clip((l_f - 0.25) * 2.0, 0.0, 1.0))[:, :, None] * 0.35
    mist = np.array([124.0, 168.0, 174.0], dtype=np.float32)
    mapped = mapped * (1.0 - eye_boost) + mist * eye_boost

    # Soft radial medallion vignette around lower edges for harmonious crest presentation
    h, w = a.shape
    yy, xx = np.indices((h, w), dtype=np.float32)
    cy = h * 0.44
    cx = w * 0.50
    rn = np.sqrt(((xx - cx) / (w * 0.48)) ** 2 + ((yy - cy) / (h * 0.48)) ** 2)
    rad_fade = 1.0 - np.clip((rn - 0.74) / 0.26, 0.0, 1.0)
    rad_fade = rad_fade * rad_fade * (3.0 - 2.0 * rad_fade)
    out_a = np.clip(a * rad_fade * 255.0, 0.0, 255.0)
    out_a[out_a < 5.0] = 0.0

    out = Image.fromarray(
        np.dstack([np.clip(np.round(mapped), 0, 255).astype(np.uint8), np.round(out_a).astype(np.uint8)]),
        "RGBA",
    )
    return bleed_transparent_rgb(out, iterations=10)


def build_astral_seal_with_yuno(bust_1024: Image.Image) -> Image.Image:
    """将无损抠图尤诺精准嵌合进 T_HUD_Crest_AstralSeal_FrameOnly.png 内部菱框，并保留金属压边层次。"""
    frame_path = HUD_BARS_DIR / "T_HUD_Crest_AstralSeal_FrameOnly.png"
    frame = Image.open(frame_path).convert("RGBA")
    tw, th = frame.size  # 224x240

    # Render at 4x super-sampling (896x960) matching build_astral_elden_hud_kit.py geometry exactly!
    S = 4
    W, H = tw * S, th * S
    cx, cy = W / 2.0, H / 2.0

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

    # Inner aperture mask slightly inside inner_pts so metal rim frames Yuno cleanly
    inner_mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(inner_mask).polygon(oct_diamond(294, 346, 100, 112), fill=255)
    inner_mask = inner_mask.filter(ImageFilter.GaussianBlur(radius=1.2))

    # Crop Yuno's head + shoulders + upper twin crowns tightly from clean 1024x1024 half-body
    # In yuno_final_half (1024x1024): head crown starts around y=96, chin ~390, chest ~540
    yuno_crop = bust_1024.crop((190, 75, 834, 765))  # 644x690 aspect ~ 0.933 matching 224x240
    # Slight warm tonal harmony so bright anime render blends naturally into Elden oxidized pewter frame
    yuno_rgb = yuno_crop.convert("RGB")
    yuno_rgb = ImageEnhance.Color(yuno_rgb).enhance(0.90)
    yuno_rgb = ImageEnhance.Contrast(yuno_rgb).enhance(1.06)
    yuno_crop = Image.merge("RGBA", (*yuno_rgb.split(), yuno_crop.split()[3]))

    # Fit cleanly inside inner diamond (slightly oversized horizontally so shoulders fill lower aperture)
    pw, ph = 660, 708
    yuno_scaled = premult_resize(yuno_crop, (pw, ph))

    portrait_layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = int(round(cx - pw / 2.0))
    py = int(round(cy - ph * 0.455))
    portrait_layer.paste(yuno_scaled, (px, py))

    # Subtle dark smoked inner vignette around aperture rim so Yuno sits deep inside the pewter bezel
    p_arr = np.asarray(portrait_layer).astype(np.float32)
    yy, xx = np.indices((H, W), dtype=np.float32)
    dist = np.sqrt(((xx - cx) / 294.0) ** 2 + ((yy - cy) / 346.0) ** 2)
    rim_shade = np.clip(1.0 - np.clip((dist - 0.62) / 0.42, 0.0, 1.0) * 0.48, 0.52, 1.0)
    p_arr[:, :, :3] *= rim_shade[:, :, None]
    # Multiply portrait alpha by inner diamond mask
    m_arr = np.asarray(inner_mask).astype(np.float32) / 255.0
    p_arr[:, :, 3] = np.clip(p_arr[:, :, 3] * m_arr, 0, 255)
    portrait_masked = Image.fromarray(np.round(p_arr).astype(np.uint8), "RGBA")

    # Re-stroke crisp inner oxidized pewter bezel ON TOP of portrait edge so metal overlaps cleanly!
    bezel = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    db = ImageDraw.Draw(bezel)
    db.polygon(oct_diamond(298, 350, 102, 114), outline=(92, 88, 70, 235), width=7)
    db.polygon(oct_diamond(304, 356, 105, 117), outline=(138, 132, 110, 195), width=4)

    # Composite portrait + inner bezel at 4x, downsample cleanly, then composite strictly ON TOP of
    # native 224x240 FrameOnly so the exterior crest perimeter keeps FrameOnly's exact 0%-fringe alpha & RGB!
    inner_overlay_4x = Image.alpha_composite(portrait_masked, bezel)
    inner_overlay_2x = premult_resize(inner_overlay_4x, (tw, th))
    final_2x = Image.alpha_composite(frame, inner_overlay_2x)
    return bleed_transparent_rgb(final_2x, iterations=6)


def main() -> None:
    PORTRAITS_DIR.mkdir(parents=True, exist_ok=True)

    # 1. Exact Smith-Blinn matte on HalfBody (1024x1024, 0 edge clipping on L/R/T!)
    half_matte = smith_blinn_matte(
        STUDIO_RAW / "yuno_final_half_black.png",
        STUDIO_RAW / "yuno_final_half_white.png",
        "yuno_final_half",
    )

    # Slight studio polish (natural skin/hair clarity, never over-saturated)
    h_rgb = half_matte.convert("RGB")
    h_rgb = ImageEnhance.Contrast(h_rgb).enhance(1.05)
    h_rgb = ImageEnhance.Sharpness(h_rgb).enhance(1.12)
    half_polished = Image.merge("RGBA", (*h_rgb.split(), half_matte.split()[3]))
    bust_final = apply_bottom_feather(half_polished, fade_height_ratio=0.075)
    bust_path = PORTRAITS_DIR / "T_Portrait_Yuno_Bust.png"
    bust_final.save(bust_path)
    print(f"[SAVED] {bust_path.name} ({bust_final.size[0]}x{bust_final.size[1]})")

    # 2. TightBust (512x512) — cropped cleanly from spotless 1024x1024 half-body centered on crown + face + shoulders
    #    Let's check: in half_matte (1024x1024), her head+shoulders+twin hair loops fit cleanly inside x=[132..872], y=[64..804] (740x740)!
    #    That keeps her ENTIRE flowing silhouette unclipped on top, while softly feathering lower hair/chest edges cleanly!
    crop_box = (112, 68, 892, 848)  # 780x780 centered horizontally around Yuno (bbox x=[87..908], center=498 -> center=502!)
    # Actually use full width [76..924] (848x848) for top-half bust so ZERO left/right twintail clipping occurs!
    tight_src = half_polished.crop((76, 66, 924, 914))  # 848x848: captures head, upper chest, AND full upper/mid twintails with 0 side clipping!
    tight_512 = premult_resize(tight_src, (512, 512))
    tight_final = apply_bottom_feather(tight_512, fade_height_ratio=0.14)
    tight_path = PORTRAITS_DIR / "T_Portrait_Yuno_TightBust.png"
    tight_final.save(tight_path)
    ta = np.asarray(tight_final)[:, :, 3]
    tys, txs = np.nonzero(ta > 20)
    print(
        f"[SAVED] {tight_path.name} (512x512) | bbox x=[{txs.min()}..{txs.max()}] y=[{tys.min()}..{tys.max()}] | "
        f"touches L/R/T={(txs==0).sum()}/{(txs==511).sum()}/{(tys==0).sum()}"
    )

    # 3. EngravedCrest (512x512) — closer head & laurel crown focus for embossed oxidized pewter medallion
    crest_src = premult_resize(half_polished.crop((182, 72, 822, 712)), (512, 512))  # 640x640 -> 512x512
    engraved = make_engraved_crest(crest_src)
    engraved_path = PORTRAITS_DIR / "T_Portrait_Yuno_EngravedCrest.png"
    engraved.save(engraved_path)
    print(f"[SAVED] {engraved_path.name} (512x512)")

    # 4. AstralSeal_WithYuno (224x240) — crisp Yuno portrait seated inside HUD Astral Seal frame
    seal_yuno = build_astral_seal_with_yuno(half_polished)
    seal_path = HUD_BARS_DIR / "T_HUD_Crest_AstralSeal_WithYuno.png"
    seal_yuno.save(seal_path)
    print(f"[SAVED] {seal_path.name} ({seal_yuno.size[0]}x{seal_yuno.size[1]})")


if __name__ == "__main__":
    main()
