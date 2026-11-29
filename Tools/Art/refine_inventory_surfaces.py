"""背包素材二次精修：先保边降噪，再清除透明轮廓的零散残留。

读取已抠图并统一尺寸的 PNG；不重新缩放，不改图标、边框或内部底板。
默认只生成候选图和对照图；--apply 备份源 PNG 后原位替换。
依赖 Pillow、NumPy。应用后运行 Tools/Editor/reimport_inventory_alpha.py。
"""

import argparse
from collections import deque
from datetime import datetime
import hashlib
import json
from pathlib import Path
import shutil

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def denoise_rgb(pixels):
    """小半径双边滤波：平整色块降噪，跨金边和图标的像素权重迅速衰减。"""
    rgb = pixels[:, :, :3].astype(np.float32)
    height, width = rgb.shape[:2]
    padded = np.pad(rgb, ((2, 2), (2, 2), (0, 0)), mode="edge")
    alpha = pixels[:, :, 3].astype(np.float32) / 255.0
    padded_alpha = np.pad(alpha, 2, mode="edge")
    total = np.zeros_like(rgb)
    weights = np.zeros((height, width), dtype=np.float32)
    for dy in range(-2, 3):
        for dx in range(-2, 3):
            neighbor = padded[2 + dy:2 + dy + height, 2 + dx:2 + dx + width]
            difference = np.mean((neighbor - rgb) ** 2, axis=2)
            weight = np.exp(-difference / (2 * 16.0 ** 2) - (dx * dx + dy * dy) / (2 * 1.3 ** 2))
            # 外缘透明像素不参与主体降噪，避免把旧底色混回金边。
            weight *= padded_alpha[2 + dy:2 + dy + height, 2 + dx:2 + dx + width]
            total += neighbor * weight[:, :, None]
            weights += weight
    return np.where(weights[:, :, None] > 0, total / np.maximum(weights[:, :, None], 1e-6), rgb)


def connected_body(alpha):
    """保留主体和紧邻主体的抗锯齿边，去掉与主体分离的底色碎屑。"""
    solid = alpha >= 96
    height, width = solid.shape
    visited = np.zeros_like(solid)
    largest = []
    for y, x in zip(*np.nonzero(solid)):
        if visited[y, x]:
            continue
        component = []
        queue = deque([(y, x)])
        visited[y, x] = True
        while queue:
            cy, cx = queue.popleft()
            component.append((cy, cx))
            for ny in range(max(0, cy - 1), min(height, cy + 2)):
                for nx in range(max(0, cx - 1), min(width, cx + 2)):
                    if solid[ny, nx] and not visited[ny, nx]:
                        visited[ny, nx] = True
                        queue.append((ny, nx))
        if len(component) > len(largest):
            largest = component
    mask = np.zeros_like(alpha)
    for y, x in largest:
        mask[y, x] = 255
    return np.asarray(Image.fromarray(mask).filter(ImageFilter.MaxFilter(3))) > 0


def diamond_mask(pixels):
    """从高亮蓝色菱形拟合凸轮廓，排除下方成片的暗蓝底色残留。"""
    height, width = pixels.shape[:2]
    rgb = pixels[:, :, :3].astype(np.int16)
    yy, xx = np.indices((height, width))
    candidates = ((yy >= 54) & (np.abs(xx - width / 2) < width * 0.14)
                  & (rgb[:, :, 1] > 125) & (rgb[:, :, 2] > 190)
                  & (rgb[:, :, 2] > rgb[:, :, 0] + 25) & (pixels[:, :, 3] > 160))
    ys, xs = np.nonzero(candidates)
    points = sorted(set(zip(xs.tolist(), ys.tolist())))
    if len(points) < 4:
        raise RuntimeError("未识别到分类菱形，未修改源文件。")

    def cross(origin, a, b):
        return (a[0] - origin[0]) * (b[1] - origin[1]) - (a[1] - origin[1]) * (b[0] - origin[0])

    lower, upper = [], []
    for point in points:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], point) <= 0:
            lower.pop()
        lower.append(point)
    for point in reversed(points):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], point) <= 0:
            upper.pop()
        upper.append(point)
    scale = 4
    mask = Image.new("L", (width * scale, height * scale))
    ImageDraw.Draw(mask).polygon([(x * scale + 2, y * scale + 2) for x, y in lower[:-1] + upper[:-1]], fill=255)
    # 亚像素扩展半个像素，保留菱形亮边的抗锯齿覆盖率。
    mask = mask.filter(ImageFilter.MaxFilter(5)).resize((width, height), Image.Resampling.LANCZOS)
    return np.asarray(mask)


def refine(image, name):
    pixels = np.asarray(image.convert("RGBA")).copy()
    if pixels[:, :, 3].min() == 255:
        raise RuntimeError("输入尚未抠图，请先生成带透明通道的源 PNG。")
    # 顺序固定：先降噪，再精修 Alpha；不在原不透明图上按颜色删除内部底板。
    rgb = denoise_rgb(pixels)
    old_alpha = pixels[:, :, 3]
    mask = Image.fromarray(old_alpha)
    median = np.asarray(mask.filter(ImageFilter.MedianFilter(3))).astype(np.float32)
    minimum = np.asarray(mask.filter(ImageFilter.MinFilter(3))).astype(np.float32)
    # 仅轻收边约四分之一个像素，消除低覆盖率灰边；全不透明内区不受影响。
    alpha = np.minimum(old_alpha, median * 0.78 + minimum * 0.22)
    alpha = np.clip((alpha - 18.0) * (255.0 / 237.0), 0, 255)
    alpha[~connected_body(old_alpha)] = 0
    if name.startswith("T_category_") and name.endswith("_selected"):
        # 主体高度已经标准化为 62；仅修独立指示区，不侵蚀横向金边。
        alpha[62:] = np.minimum(alpha[62:], diamond_mask(pixels)[62:])
    pixels[:, :, :3] = np.clip(np.round(rgb), 0, 255).astype(np.uint8)
    pixels[:, :, 3] = np.round(alpha).astype(np.uint8)
    # 以边缘前景色填充透明区，双线性缩放时不会采到黑色或旧的纸色底。
    known = pixels[:, :, 3] > 0
    for _ in range(4):
        expanded = np.asarray(Image.fromarray(known.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3))) > 0
        for y, x in zip(*np.nonzero(expanded & ~known)):
            y0, y1 = max(0, y - 1), min(pixels.shape[0], y + 2)
            x0, x1 = max(0, x - 1), min(pixels.shape[1], x + 2)
            neighbors = pixels[y0:y1, x0:x1, :3][known[y0:y1, x0:x1]]
            pixels[y, x, :3] = np.round(neighbors.mean(axis=0)).astype(np.uint8)
        known = expanded
    return Image.fromarray(pixels)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    arguments = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    sources = project / "SourceArt/UI/Inventory"
    output = project / "Saved/UE_MCP_Bridge/inventory_refined"
    output.mkdir(parents=True, exist_ok=True)
    files = sorted(sources.glob("T_*.png"))
    if len(files) != 50:
        raise RuntimeError(f"预期 50 张素材，实际 {len(files)} 张；尚未修改源文件。")
    previous_report = sources / "surface_refinement.json"
    if previous_report.exists():
        raise RuntimeError("源目录已有精修记录；请从备份恢复后再精修，避免反复收边。")
    records = []
    # 同一张图在浅/深底显示原稿和结果；用于人工检查细边与噪点。
    preview = Image.new("RGB", (1200, len(files) * 156), "#ece5d7")
    draw = ImageDraw.Draw(preview)
    for index, source in enumerate(files):
        original = Image.open(source).convert("RGBA")
        result = refine(original, source.stem)
        result.save(output / source.name)
        old = np.asarray(original)
        new = np.asarray(result)
        if new[new.shape[0] // 2, new.shape[1] // 2, 3] != 255:
            raise RuntimeError("主体中心失去不透明度：" + source.name)
        if np.any(new[:, :, 3] > old[:, :, 3]):
            raise RuntimeError("轮廓意外外扩：" + source.name)
        records.append(dict(name=source.name, size=list(result.size),
                            removed_alpha_pixels=int(np.count_nonzero((old[:, :, 3] > 0) & (new[:, :, 3] == 0))),
                            sha256=hashlib.sha256((output / source.name).read_bytes()).hexdigest()))
        for column, (sample, background) in enumerate([(original, "#ece5d7"), (result, "#ece5d7"),
                                                       (original, "#081526"), (result, "#081526")]):
            tile = Image.new("RGB", (300, 136), background)
            display = sample.copy()
            display.thumbnail((285, 125), Image.Resampling.LANCZOS)
            tile.paste(display, ((300 - display.width) // 2, (136 - display.height) // 2), display)
            preview.paste(tile, (column * 300, index * 156 + 20))
        draw.text((6, index * 156 + 4), source.stem + "   before / after, light / dark", fill="#574630")
    preview.save(output / "comparison.png")
    (output / "report.json").write_text(json.dumps(records, ensure_ascii=False, indent=2), encoding="utf-8")
    if arguments.apply:
        backup = project / "Saved/InventoryUIBackups" / (datetime.now().strftime("%Y%m%d-%H%M%S") + "-surface-source")
        backup.mkdir(parents=True)
        for source in files:
            shutil.copy2(source, backup / source.name)
            shutil.copy2(output / source.name, source)
        previous_report.write_text(json.dumps(dict(backup=str(backup), textures=records), ensure_ascii=False, indent=2), encoding="utf-8")
        print("已精修 50 张源 PNG，备份：" + str(backup))
    else:
        print("已生成 50 张候选纹理，未修改源文件。")
    print("对照图：" + str(output / "comparison.png"))


if __name__ == "__main__":
    main()
