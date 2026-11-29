"""清理任务 UI 外轮廓底色，保留闭合金边内的深蓝底板。

输入是 inspect_quest_ui.py 导出的 TGA；输出同尺寸 RGBA PNG 和回导清单。
仅在素材制作阶段执行轮廓洪泛与边缘去底色，游戏运行时没有图片处理开销。
"""
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from clean_inventory_alpha import clean_outer_background


def main():
    root = Path(__file__).resolve().parents[2]
    exported = root / 'Saved/QuestUI/Before'
    sources = root / 'SourceArt/UI/Quest'
    records = []
    for record in json.loads((exported / 'assets.json').read_text(encoding='utf-8'))['assets']:
        if record['class'] != 'Texture2D':
            continue
        asset = record['path'].split('.')[0]
        # 整套图集与组装参考图不作为单体控件使用，不把它们误当成可抠图的面板。
        if '/reference/' in asset or asset.endswith(('T_QuestJournal_KIt', 'T_assembled_right_tracker_Fixed')):
            continue
        relative = Path(asset.removeprefix('/Game/UI/Quest/'))
        original = Image.open(exported / 'UI/Quest' / relative.with_suffix('.tga')).convert('RGBA')
        rgba = np.array(original)
        old_alpha = rgba[:, :, 3].copy()
        # 已有 alpha 的旧素材仍可能残留不透明底色；重新计算外缘并保留原本的透明区。
        rgba[:, :, 3] = 255
        if relative.stem == 'T_corner_top_left':
            # 此裁片左侧两个角落落在金边上，不能用四角中位数猜底色。
            # 用已确认属于外侧的右下角颜色补边，保持主体左上角的深蓝内底。
            padded = np.pad(rgba, ((3, 3), (3, 3), (0, 0)), mode='constant')
            padded[:] = rgba[-1, -1]
            padded[3:-3, 3:-3] = rgba
            clean = np.array(clean_outer_background(Image.fromarray(padded)))[3:-3, 3:-3].copy()
        else:
            clean = np.array(clean_outer_background(Image.fromarray(rgba)))
        if relative.stem in {'T_Menu', 'T_tracker_root_frame', 'T_QuestJournal_ListContainer', 'T_Panel'}:
            # 细金边有装饰断口，洪泛可能从断口进入面板。用左右边框插值封住内部，
            # 保留底板；只对这四种已确认的面板使用，不套到镂空图标上。
            rgb = rgba[:, :, :3].astype(float)
            gold = (rgb[:, :, 0] > 65) & (rgb[:, :, 1] > 40) & (rgb[:, :, 0] > rgb[:, :, 2] * 1.2)
            rows, left, right = [], [], []
            for y, line in enumerate(gold):
                xs = np.flatnonzero(line)
                if len(xs) > 1 and xs[-1] - xs[0] > original.width * 0.65:
                    rows.append(y)
                    left.append(xs[0])
                    right.append(xs[-1])
            if not rows:
                raise RuntimeError('没有找到闭合底板的左右边框：' + str(relative))
            for y in range(rows[0], rows[-1] + 1):
                x0 = int(np.ceil(np.interp(y, rows, left)))
                x1 = int(np.floor(np.interp(y, rows, right)))
                clean[y, x0:x1+1, :3] = rgba[y, x0:x1+1, :3]
                clean[y, x0:x1+1, 3] = 255
        clean[:, :, 3] = np.minimum(clean[:, :, 3], old_alpha)
        result = Image.fromarray(clean)
        destination = sources / relative.with_suffix('.png')
        destination.parent.mkdir(parents=True, exist_ok=True)
        result.save(destination)
        records.append(dict(asset=asset, source=str(destination), size=list(result.size),
                            transparent=int(np.count_nonzero(clean[:, :, 3] == 0)),
                            soft_edge=int(np.count_nonzero((clean[:, :, 3] > 0) & (clean[:, :, 3] < 255)))))

    (sources / 'manifest.json').write_text(json.dumps(records, ensure_ascii=False, indent=2), encoding='utf-8')
    # 双底色对照能看到深色残边和浅色晕圈，避免只在黑底上判断抠图效果。
    unique = [r for r in records if '/QuestTrack/' in r['asset'] or '/Journal_kit/' in r['asset'] or '/QuestJournal/' in r['asset']]
    preview = Image.new('RGB', (1440, ((len(unique) + 3) // 4) * 190), '#aaa69f')
    draw = ImageDraw.Draw(preview)
    for index, record in enumerate(unique):
        x, y = index % 4 * 360, index // 4 * 190
        draw.rectangle((x, y + 22, x + 179, y + 170), fill='#b8b5af')
        draw.rectangle((x + 180, y + 22, x + 359, y + 170), fill='#293646')
        image = Image.open(record['source'])
        image.thumbnail((340, 145))
        preview.paste(image, (x + (360-image.width)//2, y+24), image)
        draw.text((x+5, y+4), Path(record['source']).stem, fill='black')
    preview.save(root / 'Saved/QuestUI/cleaned-materials.png')
    print(f'已清理 {len(records)} 张任务 UI 纹理：{sources}')


if __name__ == '__main__':
    main()
