"""清理星辉背包裁切纹理的外轮廓底色，保留内部深色底板。

依赖 Pillow、NumPy。输入为 Unreal 导出的原始 TGA，输出为原尺寸 RGBA PNG。
示例：python Tools/Art/clean_inventory_alpha.py --input-dir Saved/UE_MCP_Bridge/inventory_edges
仅处理本套素材；不是通用的颜色抠图工具，不把内部相近颜色一起删除。
"""

import argparse
from collections import deque
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def clean_outer_background(image):
    pixels = np.asarray(image.convert("RGBA")).copy()
    if pixels[:, :, 3].min() < 255:
        # 已有透明通道的成品原样保留，防止重复抠图侵蚀边框。
        return Image.fromarray(pixels)
    rgb = pixels[:, :, :3].astype(np.float32)
    height, width = rgb.shape[:2]
    corners = np.concatenate([
        rgb[:2, :2].reshape(-1, 3), rgb[:2, -2:].reshape(-1, 3),
        rgb[-2:, :2].reshape(-1, 3), rgb[-2:, -2:].reshape(-1, 3),
    ])
    background = np.median(corners, axis=0)
    distance = np.max(np.abs(rgb - background), axis=2)
    background_candidates = distance < 60
    exterior = np.zeros((height, width), dtype=bool)
    queue = deque()
    perimeter = ([(0, x) for x in range(width)]
                 + [(height - 1, x) for x in range(width)]
                 + [(y, 0) for y in range(height)]
                 + [(y, width - 1) for y in range(height)])
    for y, x in perimeter:
        if background_candidates[y, x] and not exterior[y, x]:
            exterior[y, x] = True
            queue.append((y, x))
    # 只删除与图片外缘相连的背景；闭合边框里的底板保持不透明。
    while queue:
        y, x = queue.popleft()
        for ny, nx in [(y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)]:
            if (0 <= ny < height and 0 <= nx < width
                    and background_candidates[ny, nx] and not exterior[ny, nx]):
                exterior[ny, nx] = True
                queue.append((ny, nx))

    silhouette = ~exterior
    mask = Image.fromarray((silhouette * 255).astype("uint8"))
    core = np.asarray(mask.filter(ImageFilter.MinFilter(3))) > 0
    edge = np.asarray(mask.filter(ImageFilter.MaxFilter(5))) > 0
    alpha = core.astype(np.float32)
    # 在轮廓内外的窄边带估计覆盖率，再解除原背景与金边/银边的混色。
    for y, x in zip(*np.nonzero(edge & ~core)):
        y0, y1 = max(0, y - 4), min(height, y + 5)
        x0, x1 = max(0, x - 4), min(width, x + 5)
        ys, xs = np.nonzero(core[y0:y1, x0:x1])
        if not len(ys):
            alpha[y, x] = float(silhouette[y, x])
            continue
        ys += y0
        xs += x0
        nearest = np.argmin((ys - y) ** 2 + (xs - x) ** 2)
        foreground = rgb[ys[nearest], xs[nearest]]
        delta = foreground - background
        coverage = np.clip(np.dot(rgb[y, x] - background, delta)
                           / max(1, np.dot(delta, delta)), 0, 1)
        if coverage < 0.06:
            coverage = 0
        alpha[y, x] = coverage
        if 0 < coverage < 1:
            pixels[y, x, :3] = np.clip(
                (rgb[y, x] - background * (1 - coverage)) / coverage,
                0, 255,
            ).astype("uint8")
    pixels[:, :, 3] = np.round(alpha * 255).astype("uint8")

    # 向全透明区域扩散四像素边缘颜色，缩放过滤不再采到原底色。
    known = alpha > 0
    for _ in range(4):
        expanded = np.asarray(Image.fromarray((known * 255).astype("uint8"))
                              .filter(ImageFilter.MaxFilter(3))) > 0
        for y, x in zip(*np.nonzero(expanded & ~known)):
            neighborhood = known[max(0, y - 1):y + 2, max(0, x - 1):x + 2]
            colors = pixels[max(0, y - 1):y + 2, max(0, x - 1):x + 2, :3]
            pixels[y, x, :3] = np.mean(colors[neighborhood], axis=0).astype("uint8")
        known = expanded
    return Image.fromarray(pixels)


def main():
    project = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, default=project / "SourceArt/UI/Inventory")
    arguments = parser.parse_args()
    files = sorted(arguments.input_dir.glob("T_*.tga"))
    if not files:
        raise RuntimeError("输入目录没有 T_*.tga。")
    arguments.output_dir.mkdir(parents=True, exist_ok=True)
    preview = Image.new("RGB", (1200, ((len(files) + 3) // 4) * 145), "#b99e80")
    draw = ImageDraw.Draw(preview)
    report = []
    for index, source in enumerate(files):
        original = Image.open(source).convert("RGBA")
        result = clean_outer_background(original)
        rgba = np.asarray(result)
        if result.size != original.size or rgba[rgba.shape[0] // 2, rgba.shape[1] // 2, 3] != 255:
            raise RuntimeError("主体被误删或尺寸变化：" + source.name)
        if rgba[:, :, 3].min() != 0 or not np.any((rgba[:, :, 3] > 0) & (rgba[:, :, 3] < 255)):
            raise RuntimeError("缺少透明背景或抗锯齿边缘：" + source.name)
        result.save(arguments.output_dir / (source.stem + ".png"))
        report.append(dict(name=source.stem, width=result.width, height=result.height,
                           transparent_pixels=int(np.count_nonzero(rgba[:, :, 3] == 0)),
                           soft_edge_pixels=int(np.count_nonzero((rgba[:, :, 3] > 0) & (rgba[:, :, 3] < 255)))))
        result.thumbnail((285, 108))
        x = index % 4 * 300 + (300 - result.width) // 2
        y = index // 4 * 145 + 25
        preview.paste(result, (x, y), result)
        draw.text((index % 4 * 300 + 5, index // 4 * 145 + 5), source.stem[2:], fill="black")
    preview.save(arguments.input_dir / "cleaned_preview.png")
    (arguments.input_dir / "cleanup_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"已处理 {len(report)} 张纹理：{arguments.output_dir}")


if __name__ == "__main__":
    main()
