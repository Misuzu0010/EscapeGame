"""原位导入已清理透明边缘的背包纹理，不改变资产路径或 UI 引用。

先用 Tools/Art/clean_inventory_alpha.py 生成 SourceArt/UI/Inventory/*.png，
再在 Unreal Editor 中执行本脚本。修改前备份所有目标 uasset 及原设置。
不编译 C++ 或蓝图，不启动 PIE。
"""

from datetime import datetime
import json
from pathlib import Path
import shutil
import struct

import unreal


def reimport_inventory_alpha():
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("请先停止 PIE。")
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    sources = project / "SourceArt/UI/Inventory"
    groups = {
        "action_buttons": "T_action_*.png",
        "category_tabs": "T_category_*.png",
        "slot_frames": "T_slot_frame_*.png",
        "sidebar": "T_dropdown_*.png",
        "search": "T_search_field.png",
    }
    targets = [(folder, source) for folder, pattern in groups.items() for source in sorted(sources.glob(pattern))]
    targets += [("search", sources / "T_filter_button.png"), ("sidebar", sources / "T_weight_bar.png")]
    if len(targets) != 50:
        raise RuntimeError(f"应包含 50 张清理后的纹理，实际为 {len(targets)}。")
    dirty = {package.get_path_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    before = []
    properties = ["compression_settings", "compression_no_alpha", "mip_gen_settings", "lod_group", "address_x", "address_y", "srgb"]
    for folder, source in targets:
        if not source.is_file():
            raise RuntimeError("缺少清理后的源文件：" + str(source))
        header = source.read_bytes()[:26]
        if header[:8] != b"\x89PNG\r\n\x1a\n" or header[25] != 6:
            raise RuntimeError("源文件必须是 RGBA PNG：" + str(source))
        asset_path = f"/Game/UI/Inventory/Components/{folder}/{source.stem}"
        texture = unreal.load_asset(asset_path)
        if not isinstance(texture, unreal.Texture2D):
            raise RuntimeError("现有纹理未找到：" + asset_path)
        if asset_path in dirty:
            raise RuntimeError("目标纹理存在未保存修改：" + asset_path)
        width, height = struct.unpack(">II", header[16:24])
        if texture.blueprint_get_size_x() != width or texture.blueprint_get_size_y() != height:
            raise RuntimeError("源文件尺寸与现有纹理不同：" + source.name)
        before.append(dict(path=asset_path, source=str(source), width=width, height=height,
                           previous_settings={name: str(texture.get_editor_property(name)) for name in properties}))

    backup = project / "Saved/InventoryUIBackups" / (datetime.now().strftime("%Y%m%d-%H%M%S") + "-alpha")
    backup.mkdir(parents=True)
    for record in before:
        relative = Path("Content") / (record["path"][len("/Game/"):] + ".uasset")
        destination = backup / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(project / relative, destination)
    (backup / "before.json").write_text(json.dumps(before, ensure_ascii=False, indent=2), encoding="utf-8")

    tasks = []
    for record in before:
        task = unreal.AssetImportTask()
        task.filename = record["source"]
        task.destination_path = record["path"].rsplit("/", 1)[0]
        task.destination_name = record["path"].rsplit("/", 1)[1]
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = False
        task.save = False
        task.async_ = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for record, task in zip(before, tasks):
        if not task.imported_object_paths:
            raise RuntimeError("导入失败；原资源备份位于：" + str(backup))
    save_and_export_textures(before, backup, project)


def save_and_export_textures(before, backup, project):
    exports = project / "Saved/UE_MCP_Bridge/inventory_edges/reimported"
    exports.mkdir(parents=True, exist_ok=True)
    for record in before:
        texture = unreal.load_asset(record["path"])
        texture.modify()
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property("compression_no_alpha", False)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property("srgb", True)
        # 修改组别会异步重建纹理资源，此刻 GetSizeX/Y 可能返回临时占位尺寸。
        # 先保存并导出源像素，再在外部核对实际尺寸与 Alpha，不读取临时渲染资源。
        if not unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False):
            raise RuntimeError("纹理保存失败：" + record["path"])
        # 再从 UE 导出以便在外部核对透明通道，避免只检查源 PNG。
        export = unreal.AssetExportTask()
        export.object = texture
        export.filename = str(exports / (texture.get_name() + ".tga"))
        export.automated = True
        export.prompt = False
        export.replace_identical = True
        if not unreal.Exporter.run_asset_export_task(export):
            raise RuntimeError("回读导出失败：" + record["path"])
    unreal.log(f"已原位导入并保存 {len(before)} 张 RGBA 纹理。备份：{backup}")


if __name__ == "__main__":
    reimport_inventory_alpha()
