"""备份并原位回导清理后的任务贴图，仅保存清单内资产。"""
from datetime import datetime
import json
from pathlib import Path
import shutil
import unreal


def main(asset_paths=None):
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError('请先停止 PIE，避免覆盖运行中的 UI 资产。')
    root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    records = json.loads((root / 'SourceArt/UI/Quest/manifest.json').read_text(encoding='utf-8'))
    if asset_paths is not None:
        requested = set(asset_paths)
        records = [record for record in records if record['asset'] in requested]
        if {record['asset'] for record in records} != requested:
            raise RuntimeError('指定的回导贴图不在清单中。')
    dirty = {p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    for r in records:
        if r['asset'] in dirty:
            raise RuntimeError('目标贴图有未保存修改：' + r['asset'])
        texture = unreal.load_asset(r['asset'])
        if not isinstance(texture, unreal.Texture2D) or [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()] != r['size']:
            raise RuntimeError('目标贴图缺失或尺寸不匹配：' + r['asset'])
    backup = root / 'Saved/QuestUI/Backups' / datetime.now().strftime('%Y%m%d-%H%M%S')
    for r in records:
        source = root / 'Content' / (r['asset'].removeprefix('/Game/') + '.uasset')
        target = backup / source.relative_to(root)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    (backup / 'manifest.json').write_text(json.dumps(records, ensure_ascii=False, indent=2), encoding='utf-8')
    tasks = []
    for r in records:
        task = unreal.AssetImportTask()
        task.filename = r['source']
        task.destination_path = r['asset'].rsplit('/', 1)[0]
        task.destination_name = r['asset'].rsplit('/', 1)[1]
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for r in records:
        texture = unreal.load_asset(r['asset'])
        texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property('compression_no_alpha', False)
        texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property('srgb', True)
        if not unreal.EditorAssetLibrary.save_loaded_asset(texture):
            raise RuntimeError('保存失败：' + r['asset'])
    print(f'已回导 {len(records)} 张 RGBA 纹理；备份：{backup}')


if __name__ == '__main__':
    main()
