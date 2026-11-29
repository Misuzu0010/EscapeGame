"""创建或升级可直接运行的批量 Root Motion Editor Utility Widget。"""

import unreal


ASSET_NAME = "EUW_BatchAnimRootMotion"
PACKAGE_PATH = "/Game/EditorTools"


def create_batch_anim_root_motion_euw():
    """创建 EUW，或将旧空壳升级为原生批处理 Widget 子类。"""
    object_path = f"{PACKAGE_PATH}/{ASSET_NAME}.{ASSET_NAME}"
    existing_asset = unreal.EditorAssetLibrary.load_asset(object_path)
    parent_class = unreal.BatchAnimRootMotionEditorWidget

    if existing_asset:
        if not isinstance(existing_asset, unreal.WidgetBlueprint):
            unreal.log_error(f"同名资产不是 Widget Blueprint，已停止以免覆盖：{object_path}")
            return None

        built = unreal.BatchAnimRootMotionWidgetBuilderLibrary.build_batch_anim_root_motion_widget(existing_asset)
        if not built:
            unreal.log_error(f"重建 Designer WidgetTree 失败：{object_path}")
            return None
        if not unreal.EditorAssetLibrary.save_loaded_asset(existing_asset):
            unreal.log_error(f"升级后的 Widget 保存失败：{object_path}")
            return None

        unreal.log(f"已将现有 EUW 升级为可运行工具：{object_path}")
        return existing_asset

    if not unreal.EditorAssetLibrary.does_directory_exist(PACKAGE_PATH):
        unreal.EditorAssetLibrary.make_directory(PACKAGE_PATH)

    factory = unreal.EditorUtilityWidgetBlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    widget_blueprint = asset_tools.create_asset(
        ASSET_NAME,
        PACKAGE_PATH,
        unreal.EditorUtilityWidgetBlueprint,
        factory,
    )
    if not widget_blueprint:
        unreal.log_error(f"创建 Editor Utility Widget 失败：{object_path}")
        return None

    built = unreal.BatchAnimRootMotionWidgetBuilderLibrary.build_batch_anim_root_motion_widget(widget_blueprint)
    if not built:
        unreal.log_error(f"WidgetTree 构建失败：{object_path}")
        return None
    if not unreal.EditorAssetLibrary.save_loaded_asset(widget_blueprint):
        unreal.log_error(f"Widget 已创建但保存失败：{object_path}")
        return None
    unreal.log(f"已创建可运行的批处理 EUW：{object_path}")
    return widget_blueprint


if __name__ == "__main__":
    create_batch_anim_root_motion_euw()
