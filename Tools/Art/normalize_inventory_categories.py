"""统一分类按钮三态的主体高度，为选中菱形单独预留底部透明空间。

原 normal/hover 高 58～59，selected 高 74～77，直接铺满同一个按钮会挤扁
激活态主体并露出底图上的旧按钮。本工具统一到 62 像素主体 + 18 像素指示区。
"""

from datetime import datetime
from pathlib import Path
import shutil

from PIL import Image


def main():
    project = Path(__file__).resolve().parents[2]
    sources = project / "SourceArt/UI/Inventory"
    backup = project / "Saved/InventoryUIBackups" / (datetime.now().strftime("%Y%m%d-%H%M%S") + "-category-source")
    backup.mkdir(parents=True)
    categories = ["weapons", "consumables", "upgrade_materials", "quest_items", "misc"]
    for category in categories:
        files = [sources / f"T_category_{category}_{state}.png" for state in ["normal", "hover", "selected"]]
        images = [Image.open(source).convert("RGBA") for source in files]
        if all(image.height == 80 for image in images):
            continue
        if any(image.height == 80 for image in images):
            raise RuntimeError("分类资源只被部分标准化：" + category)
        width = images[0].width
        for source, image in zip(files, images):
            shutil.copy2(source, backup / source.name)
            canvas = Image.new("RGBA", (width, 80))
            # 激活态主体原本就高 62，菱形在其下方；不能按整张图片缩放。
            if source.stem.endswith("_selected"):
                image = image.resize((width, image.height), Image.Resampling.LANCZOS)
            else:
                image = image.resize((width, 62), Image.Resampling.LANCZOS)
            canvas.paste(image, (0, 0))
            canvas.save(source)
    print("分类三态已统一到 80 像素画布。原 PNG 备份：" + str(backup))


if __name__ == "__main__":
    main()
