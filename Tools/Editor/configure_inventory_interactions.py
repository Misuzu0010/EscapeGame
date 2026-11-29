"""为既有背包蓝图写入按钮状态素材；不重建控件树，不编译，不启动 PIE。

新交互逻辑由 InventoryMenuWidget / InventorySlotWidget 原生类负责。
在 Unreal Editor 的“执行 Python 脚本”中运行。修改前自动备份目标 uasset。
"""

from pathlib import Path
from datetime import datetime
import shutil
import unreal


def configure_inventory_interactions():
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("请先停止 PIE。")

    # 目标资源及所有状态素材在写入前统一验证。
    asset_path = "/Game/UI/Inventory/WBP_InventoryMenu"
    blueprint = unreal.load_asset(asset_path)
    if not blueprint:
        raise RuntimeError("找不到 WBP_InventoryMenu。")
    dirty_paths = {
        package.get_path_name()
        for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
    }
    if asset_path in dirty_paths:
        raise RuntimeError("背包蓝图存在未保存编辑，未执行样式写入。请先保存当前编辑。")

    # ObjectIterator 只选 Designer 下的对象，不修改 CDO、预览实例或运行时控件。
    prefix = blueprint.get_path_name() + ":"
    buttons = {
        widget.get_name(): widget
        for widget in unreal.ObjectIterator(unreal.Button)
        if widget.get_path_name().startswith(prefix)
        and widget.get_outer().get_class().get_name() == "WidgetTree"
    }
    specs = {
        "FooterSortButton": ("action_buttons", "action_sort", ["normal", "hover", "pressed", "disabled"]),
        "FooterSplitButton": ("action_buttons", "action_split", ["normal", "hover", "pressed", "disabled"]),
        "FooterDiscardButton": ("action_buttons", "action_discard", ["normal", "hover", "pressed", "disabled"]),
        "FooterMarkButton": ("action_buttons", "action_mark", ["normal", "hover", "pressed", "disabled"]),
        "FooterCloseButton": ("action_buttons", "action_close", ["normal", "hover", "pressed", "disabled"]),
        "FooterEquipmentButton": ("category_tabs", "category_weapons", ["normal", "hover", "selected", "normal"]),
        "PotionButton": ("category_tabs", "category_consumables", ["normal", "hover", "selected", "normal"]),
        "ImproveStuffButton": ("category_tabs", "category_upgrade_materials", ["normal", "hover", "selected", "normal"]),
        "MissionItemButton": ("category_tabs", "category_quest_items", ["normal", "hover", "selected", "normal"]),
        "RareItemButton": ("category_tabs", "category_misc", ["normal", "hover", "selected", "normal"]),
    }
    missing = sorted(set(specs) - set(buttons))
    if missing:
        raise RuntimeError("缺少既有按钮，未修改控件树：" + ", ".join(missing))
    styles = {}
    for name, (folder, stem, states) in specs.items():
        style = buttons[name].get_editor_property("widget_style")
        for field, state in zip(["normal", "hovered", "pressed", "disabled"], states):
            texture_path = f"/Game/UI/Inventory/Components/{folder}/T_{stem}_{state}"
            texture = unreal.load_asset(texture_path)
            if not texture:
                raise RuntimeError("缺少按钮状态素材：" + texture_path)
            brush = unreal.SlateBrush()
            brush.set_editor_property("resource_object", texture)
            brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.IMAGE)
            style.set_editor_property(field, brush)
        style.set_editor_property("normal_padding", unreal.Margin())
        style.set_editor_property("pressed_padding", unreal.Margin())
        styles[name] = style

    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    backup = project / "Saved" / "InventoryUIBackups" / datetime.now().strftime("%Y%m%d-%H%M%S")
    backup.mkdir(parents=True, exist_ok=True)
    shutil.copy2(project / "Content/UI/Inventory/WBP_InventoryMenu.uasset", backup)

    with unreal.ScopedEditorTransaction("背包按钮四态接线"):
        blueprint.modify()
        for name, style in styles.items():
            button = buttons[name]
            button.modify()
            button.set_style(style)
            # 拆分、丢弃和标记的运行时禁用条件由原生菜单更新。
            button.set_is_enabled(name not in {"FooterSplitButton", "FooterDiscardButton", "FooterMarkButton"})

    # 回读每一种状态，确保保存的是独立的状态纹理。
    for name, (_, _, states) in specs.items():
        style = buttons[name].get_editor_property("widget_style")
        for field, expected in zip(["normal", "hovered", "pressed", "disabled"], states):
            resource = style.get_editor_property(field).get_editor_property("resource_object")
            if not resource or not resource.get_name().endswith("_" + expected):
                raise RuntimeError("按钮状态回读不匹配：" + name + "/" + field)
    if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False):
        raise RuntimeError("背包蓝图保存失败；备份位于：" + str(backup))
    unreal.log("已保存 10 个按钮的状态素材；未编译。备份：" + str(backup))


if __name__ == "__main__":
    configure_inventory_interactions()
