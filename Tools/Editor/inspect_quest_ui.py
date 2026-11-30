"""只读任务界面资产与配置，导出原贴图供清理。"""
import json
from pathlib import Path
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
out = root / 'Saved/QuestUI/Before'
out.mkdir(parents=True, exist_ok=True)
report = {'assets': [], 'blueprints': [], 'dirty': [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]}
for p in unreal.EditorAssetLibrary.list_assets('/Game/UI/Quest', True, False):
    a = unreal.load_asset(p)
    record = {'path': p, 'class': a.get_class().get_name()}
    if isinstance(a, unreal.Texture2D):
        record['size'] = [a.blueprint_get_size_x(), a.blueprint_get_size_y()]
        record['source'] = a.get_editor_property('asset_import_data').get_first_filename()
        folder = out / p.rsplit('/', 1)[0].removeprefix('/Game/')
        folder.mkdir(parents=True, exist_ok=True)
        task = unreal.AssetExportTask()
        task.object = a
        task.filename = str(folder / (a.get_name() + '.tga'))
        task.automated = True
        task.prompt = False
        task.exporter = unreal.TextureExporterTGA()
        record['exported'] = unreal.Exporter.run_asset_export_task(task)
    if isinstance(a, unreal.WidgetBlueprint):
        c = unreal.get_default_object(a.generated_class())
        record['parent'] = str(type(c))
        for prop in ['QuestRowClass', 'QuestObjectiveRowClass']:
            try:
                value = c.get_editor_property(prop)
                record[prop] = value.get_path_name() if value else None
            except Exception:
                pass
    report['assets'].append(record)
for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint'), True):
    p = str(data.package_name)
    if any(k in p.lower() for k in ['controller', 'hud', 'gamemode']):
        report['blueprints'].append(p)
report['builder_available'] = hasattr(unreal, 'QuestJournalWidgetBuilderLibrary')
report['world'] = str(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world())
(out / 'assets.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(report, ensure_ascii=False))
