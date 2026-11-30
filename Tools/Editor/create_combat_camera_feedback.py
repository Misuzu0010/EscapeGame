"""在 UE 编辑器中创建战斗镜头资源并接入 BP_Yuno；重复执行保留已有调参。"""

import datetime
import json
import pathlib
import shutil
import unreal


# 仅在这个资源目录创建新资产。
ASSET_ROOT = "/Game/Camera/Combat"
# 当前玩家角色蓝图；只配置新增的原生镜头组件。
PLAYER_PATH = "/Game/ThirdPerson/Blueprints/BP_Yuno"
# 新建资产的初始值，已有资源不会被这些初始值覆盖。
PRESETS = {
    "BP_Shake_LightHit": dict(duration_seconds=0.12, blend_in_seconds=0.01,
                              blend_out_seconds=0.08, rotation_amplitude=(0.20, 0.10, 0.0),
                              rotation_frequency=(20.0, 24.0, 0.0)),
    "BP_Shake_HeavyHit": dict(duration_seconds=0.20, blend_in_seconds=0.01,
                              blend_out_seconds=0.15, rotation_amplitude=(0.55, 0.20, 0.0),
                              rotation_frequency=(16.0, 20.0, 0.0)),
    "BP_Shake_ParrySuccess": dict(duration_seconds=0.15, blend_in_seconds=0.005,
                                  blend_out_seconds=0.11, rotation_amplitude=(0.38, 0.16, 0.0),
                                  rotation_frequency=(25.0, 28.0, 0.0)),
    "BP_Shake_PlayerHurt": dict(duration_seconds=0.18, blend_in_seconds=0.01,
                                blend_out_seconds=0.13, rotation_amplitude=(0.45, 0.25, 0.0),
                                rotation_frequency=(18.0, 22.0, 0.0)),
}


def create_combat_camera_feedback():
    """创建、编译并保存实际资源，返回资源与角色组件的回读结果。"""
    target_paths = {f"{ASSET_ROOT}/{name}" for name in PRESETS}
    profile_path = f"{ASSET_ROOT}/DA_CombatCameraFeedback"
    target_paths.update((profile_path, PLAYER_PATH))
    dirty = {p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    if dirty.intersection(target_paths):
        raise RuntimeError("目标资源有未保存修改，请先保存：" + str(sorted(dirty.intersection(target_paths))))
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError("请先退出 PIE，再装配镜头资源。")

    project_dir = pathlib.Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    backup_dir = project_dir / "Saved" / "UE_MCP_Bridge" / ("camera-feedback-backup-" + stamp)
    for asset_path in target_paths:
        source = project_dir / "Content" / (asset_path.removeprefix("/Game/") + ".uasset")
        if source.is_file():
            destination = backup_dir / source.relative_to(project_dir / "Content")
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    shakes = {}
    for name, preset in PRESETS.items():
        path = f"{ASSET_ROOT}/{name}"
        blueprint = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        created = blueprint is None
        if created:
            factory = unreal.BlueprintFactory()
            factory.set_editor_property("parent_class", unreal.EscapeCombatCameraShake)
            blueprint = tools.create_asset(name, ASSET_ROOT, unreal.Blueprint, factory)
        if blueprint is None:
            raise RuntimeError("创建蓝图失败：" + path)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        cdo = unreal.get_default_object(blueprint.generated_class())
        if not isinstance(cdo, unreal.EscapeCombatCameraShake):
            raise RuntimeError("同名资源的父类不是战斗摄像机震动：" + path)
        if created:
            cdo.modify()
            for key, value in preset.items():
                cdo.set_editor_property(key, unreal.Vector(*value) if isinstance(value, tuple) else value)
            cdo.set_editor_property("location_amplitude", unreal.Vector(0.0, 0.0, 0.0))
            cdo.set_editor_property("fov_amplitude", 0.0)
            cdo.set_editor_property("single_instance", True)
        if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False):
            raise RuntimeError("保存蓝图失败：" + path)
        shakes[name] = blueprint.generated_class()

    profile = unreal.load_asset(profile_path) if unreal.EditorAssetLibrary.does_asset_exist(profile_path) else None
    if profile is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.CombatCameraFeedbackProfile)
        profile = tools.create_asset("DA_CombatCameraFeedback", ASSET_ROOT,
                                     unreal.CombatCameraFeedbackProfile, factory)
        if profile is None:
            raise RuntimeError("创建镜头反馈配置失败。")
        for field, name, interval, priority in (
            ("light_hit", "BP_Shake_LightHit", 0.08, 0),
            ("heavy_hit", "BP_Shake_HeavyHit", 0.12, 1),
            ("parry_success", "BP_Shake_ParrySuccess", 0.10, 3),
            ("player_hurt", "BP_Shake_PlayerHurt", 0.12, 2),
        ):
            settings = unreal.CombatCameraShakeSettings()
            settings.set_editor_property("shake_class", shakes[name])
            settings.set_editor_property("scale", 1.0)
            settings.set_editor_property("min_interval", interval)
            settings.set_editor_property("priority", priority)
            profile.set_editor_property(field, settings)
        if not unreal.EditorAssetLibrary.save_loaded_asset(profile, False):
            raise RuntimeError("保存镜头反馈配置失败。")
    if not isinstance(profile, unreal.CombatCameraFeedbackProfile):
        raise RuntimeError("同名配置资源类型不符。")

    player = unreal.load_asset(PLAYER_PATH)
    if player is None:
        raise RuntimeError("找不到玩家蓝图。")
    unreal.BlueprintEditorLibrary.compile_blueprint(player)
    player_cdo = unreal.get_default_object(player.generated_class())
    component = player_cdo.get_editor_property("camera_feedback_comp")
    if not isinstance(component, unreal.CombatCameraFeedbackComponent):
        raise RuntimeError("玩家蓝图未获得原生镜头组件，请先完成冷编译并重新打开编辑器。")
    current = component.get_editor_property("feedback_profile")
    if current is None:
        player.modify()
        player_cdo.modify()
        component.modify()
        component.set_editor_property("feedback_profile", profile)
        if not unreal.EditorAssetLibrary.save_loaded_asset(player, False):
            raise RuntimeError("保存玩家蓝图失败。")
    elif current != profile:
        raise RuntimeError("玩家已配置其他镜头资产，未覆盖：" + current.get_path_name())

    result = {
        "player": PLAYER_PATH,
        "component": component.get_path_name(),
        "profile": component.get_editor_property("feedback_profile").get_path_name(),
        "enabled": component.get_editor_property("feedback_enabled"),
        "shakes": {name: cls.get_path_name() for name, cls in shakes.items()},
        "backup_directory": str(backup_dir),
    }
    output_dir = project_dir / "Saved" / "UE_MCP_Bridge"
    output_dir.mkdir(parents=True, exist_ok=True)
    (output_dir / "camera-feedback-assembly.json").write_text(
        json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("战斗镜头装配完成：" + json.dumps(result, ensure_ascii=False))
    return result


if __name__ == "__main__":
    create_combat_camera_feedback()
