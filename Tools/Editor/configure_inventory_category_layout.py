"""导入标准化分类三态，并对齐既有五个分类按钮的主体和指示区。

先运行 Tools/Art/normalize_inventory_categories.py，再在编辑器执行本脚本。
保留控件树和事件，不编译蓝图/C++，不启动 PIE。
"""

from datetime import datetime
import json
from pathlib import Path
import shutil
import struct

import unreal


def configure_inventory_category_layout():
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("请先停止 PIE。")
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    dirty = {package.get_path_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    menu_path = "/Game/UI/Inventory/WBP_InventoryMenu"
    blueprint = unreal.load_asset(menu_path)
    buttons = {widget.get_name(): widget for widget in unreal.ObjectIterator(unreal.Button)
               if widget.get_path_name().startswith(blueprint.get_path_name() + ":")
               and widget.get_outer().get_class().get_name() == "WidgetTree"}
    names = ["FooterEquipmentButton", "PotionButton", "ImproveStuffButton", "MissionItemButton", "RareItemButton"]
    categories = ["weapons", "consumables", "upgrade_materials", "quest_items", "misc"]
    paths = [f"/Game/UI/Inventory/Components/category_tabs/T_category_{category}_{state}"
             for category in categories for state in ["normal", "hover", "selected"]]
    if any(path in dirty for path in [menu_path] + paths):
        raise RuntimeError("目标蓝图或分类纹理有未保存修改，尚未写入。")
    for name in names:
        if name not in buttons or not isinstance(buttons[name].get_editor_property("slot"), unreal.CanvasPanelSlot):
            raise RuntimeError("缺少 Canvas 分类按钮：" + name)
    for path in paths:
        if not unreal.load_asset(path):
            raise RuntimeError("缺少分类纹理：" + path)
        source = project / "SourceArt/UI/Inventory" / (path.rsplit("/", 1)[1] + ".png")
        if not source.is_file():
            raise RuntimeError("缺少标准化源图：" + str(source))
        header = source.read_bytes()[:26]
        if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">I", header[20:24])[0] != 80:
            raise RuntimeError("请先运行分类三态标准化工具：" + str(source))

    backup = project / "Saved/InventoryUIBackups" / (datetime.now().strftime("%Y%m%d-%H%M%S") + "-category-layout")
    backup.mkdir(parents=True)
    for path in [menu_path] + paths:
        relative = Path("Content") / (path[len("/Game/"):] + ".uasset")
        destination = backup / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(project / relative, destination)
    before = {name: dict(position=str(buttons[name].get_editor_property("slot").get_position()),
                         size=str(buttons[name].get_editor_property("slot").get_size())) for name in names}
    (backup / "layout_before.json").write_text(json.dumps(before, indent=2), encoding="utf-8")

    tasks = []
    for path in paths:
        task = unreal.AssetImportTask()
        task.filename = str(project / "SourceArt/UI/Inventory" / (path.rsplit("/", 1)[1] + ".png"))
        task.destination_path = path.rsplit("/", 1)[0]
        task.destination_name = path.rsplit("/", 1)[1]
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = False
        task.save = False
        task.async_ = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for path, task in zip(paths, tasks):
        if not task.imported_object_paths:
            raise RuntimeError("分类纹理导入失败：" + path)
        texture = unreal.load_asset(path)
        if not unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False):
            raise RuntimeError("分类纹理保存失败：" + path)

    with unreal.ScopedEditorTransaction("修正背包分类激活态主体高度"):
        blueprint.modify()
        for index, name in enumerate(names):
            slot = buttons[name].get_editor_property("slot")
            slot.modify()
            slot.set_position(unreal.Vector2D(318.0 + index * 129.0, 174.0))
            slot.set_size(unreal.Vector2D(123.0, 80.0 * 60.0 / 62.0))
    for index, name in enumerate(names):
        slot = buttons[name].get_editor_property("slot")
        if abs(slot.get_size().y - 80.0 * 60.0 / 62.0) > 0.001 or abs(slot.get_position().y - 174.0) > 0.001:
            raise RuntimeError("按钮布局回读失败：" + name)
    if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False):
        raise RuntimeError("分类按钮布局保存失败。")
    unreal.log("已保存五个分类的 15 张标准化三态纹理及布局。备份：" + str(backup))


if __name__ == "__main__":
    configure_inventory_category_layout()
