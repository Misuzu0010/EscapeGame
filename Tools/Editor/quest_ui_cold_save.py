"""在独立命令行编辑器中只读载入 UI，区分资产问题与旧编辑器热重载影响。

只加载既有模块和任务 UI 包；不调用 C++ 构建、不启动 PIE 或自动化测试。
"""
import json
from pathlib import Path
import unreal

root = Path(__file__).resolve().parents[2]
targets = [
    '/Game/UI/Inventory/WBP_HotBar',
    '/Game/UI/Quest/QuestTrack/WBP_QuestObjectiveRow',
    '/Game/UI/Quest/QuestTrack/WBP_QuestTracker',
    '/Game/UI/Quest/QuestJournal/WBP_QuestRow',
    '/Game/UI/Quest/QuestJournal/WBP_QuestJournal',
    '/Game/UI/Inventory/WBP_HUD',
]
report = []
for path in targets:
    bp = unreal.load_asset(path)
    if not bp or not bp.generated_class():
        raise RuntimeError('控件类无法生成：' + path)
    cdo = unreal.get_default_object(bp.generated_class())
    if path.endswith('WBP_HUD'):
        if not isinstance(cdo, unreal.GameHUDWidget):
            raise RuntimeError('HUD 父类不正确。')
    report.append({'path': path, 'class': bp.generated_class().get_path_name(), 'type': str(type(cdo))})
report.append({'hot_reload_classes': [c.get_path_name() for c in unreal.ObjectIterator(unreal.Class) if c.get_name().startswith('HOTRELOAD_')]})
(root / 'Saved/QuestUI/Assembly/cold-save.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
unreal.log('QUEST_UI_COLD_LOAD_COMPLETE')
