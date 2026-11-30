"""只读任务 UI 类默认值与输入配置，不运行游戏或测试。"""
import json
from pathlib import Path
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
result = {'defaults': {}, 'characters': [], 'dirty': [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]}
for path, properties in [
    ('/Game/UI/Quest/QuestJournal/WBP_QuestJournal', ['QuestRowClass', 'is_focusable']),
    ('/Game/UI/Quest/QuestTrack/WBP_QuestTracker', ['QuestObjectiveRowClass']),
    ('/Game/ThirdPerson/Blueprints/BP_ThirdPersonPlayerController', ['QuestJournalClass']),
]:
    bp = unreal.load_asset(path)
    cdo = unreal.get_default_object(bp.generated_class())
    result['defaults'][path] = {name: str(cdo.get_editor_property(name)) for name in properties}
for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint'), True):
    path = str(data.package_name)
    if path.startswith('/Game/ThirdPerson/') and 'character' in path.lower():
        bp = unreal.load_asset(path)
        cdo = unreal.get_default_object(bp.generated_class())
        try:
            action = cdo.get_editor_property('QuestAction')
            result['characters'].append({'path': path, 'quest_action': action.get_path_name() if action else None})
        except Exception:
            pass
(root / 'Saved/QuestUI/Assembly/defaults.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(result, ensure_ascii=False))
