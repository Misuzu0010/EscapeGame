"""编译并重启 Editor 后执行：只为尤诺闪避 Ability 配置八向接跑引用。

Python 控制台：
    exec(open(unreal.Paths.project_dir() + 'Tools/Editor/configure_dodge_to_run.py',
              encoding='utf-8').read())

configure_dodge_to_run(preflight_only=True) 仅核查资产和字段，不保存。
写入后需停止 PIE，手动编译并保存 BP_GA_Dodge_Yuno，再重新开始游戏。
仅修改 CDO 不保证刷新新实例的默认属性复制缓存；本脚本不代为编译。
不修改 Montage、Sequence 或通知。
"""
from datetime import datetime
import json
from pathlib import Path
import shutil

import unreal


ABILITY_PATH = '/Game/ThirdPerson/Blueprints/Abilities/BP_GA_Dodge_Yuno'
MONTAGE_DIR = '/Game/ThirdPerson/AnimationAsset/Montages/Dodge/Dodge_To_Run/'
TRANSITIONS = {
    'dodge_to_run_forward_montage': 'F_0',
    'dodge_to_run_forward_right_montage': 'F_R_45',
    'dodge_to_run_right_montage': 'R_90',
    'dodge_to_run_back_right_montage': 'B_R_45',
    'dodge_to_run_backward_montage': 'B_180',
    'dodge_to_run_back_left_montage': 'B_L_45',
    'dodge_to_run_left_montage': 'L_90',
    'dodge_to_run_forward_left_montage': 'F_L_45',
}
PRESERVED_FIELDS = [
    'dodge_montage', 'dodge_forward_montage', 'dodge_forward_right_montage',
    'dodge_right_montage', 'dodge_back_right_montage', 'dodge_backward_montage',
    'dodge_back_left_montage', 'dodge_left_montage', 'dodge_forward_left_montage',
    'stamina_cost',
]


def stable_value(value):
    if isinstance(value, unreal.Object):
        return value.get_path_name()
    return value if isinstance(value, (str, int, float, bool, type(None))) else str(value)


def inspect_existing_instances(defaults, fields):
    """只读比较现有同类实例与 CDO，不能以 CDO 有值代替运行时装配验证。"""
    rows = []
    for instance in unreal.ObjectIterator(defaults.get_class()):
        if instance == defaults or instance.get_class() != defaults.get_class():
            continue
        differences = {}
        for field in fields:
            actual = stable_value(instance.get_editor_property(field))
            expected = stable_value(defaults.get_editor_property(field))
            if actual != expected:
                differences[field] = {'instance': actual, 'default': expected}
        rows.append({'instance': instance.get_path_name(), 'differences': differences})
    return rows


def configure_dodge_to_run(preflight_only=False):
    blueprint = unreal.load_asset(ABILITY_PATH)
    if not blueprint or not blueprint.generated_class():
        raise RuntimeError('未找到尤诺闪避蓝图或生成类。')
    defaults = unreal.get_default_object(blueprint.generated_class())
    base_montage = defaults.get_editor_property('dodge_forward_montage')
    if not base_montage:
        raise RuntimeError('原前向闪避未配置，无法校验接跑动画骨架和 Slot。')
    skeleton = base_montage.get_editor_property('skeleton')
    slots = {str(name) for name in unreal.AnimationLibrary.get_montage_slot_names(base_montage)}
    expected = {}
    assets = []
    for field, suffix in TRANSITIONS.items():
        montage = unreal.load_asset(MONTAGE_DIR + 'AS_Dodge_to_Run_' + suffix + '_Seq_Montage')
        if not isinstance(montage, unreal.AnimMontage) or montage.get_play_length() <= 0:
            raise RuntimeError('接跑 Montage 缺失或长度无效：' + suffix)
        if montage.get_editor_property('skeleton') != skeleton:
            raise RuntimeError('接跑 Montage 与原闪避骨架不同：' + suffix)
        if {str(name) for name in unreal.AnimationLibrary.get_montage_slot_names(montage)} != slots:
            raise RuntimeError('接跑 Montage 与原闪避 Slot 不同：' + suffix)
        # Dodge_To_Run 现在是完整闪避，允许其持有用户配置的 DodgeIFrame；此脚本不改通知。
        notify_count = len(unreal.AnimationLibrary.get_animation_notify_events(montage))
        expected[field] = montage
        assets.append({'field': field, 'path': montage.get_path_name(),
                       'length': montage.get_play_length(), 'slots': sorted(slots), 'notifyCount': notify_count})
    expected['allow_sprint_after_dodge'] = True
    missing = []
    before = {}
    for field in expected:
        try:
            before[field] = defaults.get_editor_property(field)
        except Exception:
            missing.append(field)
    result = {'ability': ABILITY_PATH, 'assets': assets, 'missingFields': missing,
              'ready': not missing, 'written': False,
              'existingInstances': inspect_existing_instances(defaults, expected) if not missing else [],
              'manualBlueprintCompileRequiredAfterWrite': True}
    if preflight_only:
        return result
    if missing:
        raise RuntimeError('新字段尚未加载，请先编译 C++ 并重启 Editor：' + ', '.join(missing))
    dirty_packages = {str(package.get_path_name())
                      for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    if ABILITY_PATH in dirty_packages:
        raise RuntimeError('闪避蓝图含未保存修改，请先手动保存，再执行配置。')
    preserved = {field: stable_value(defaults.get_editor_property(field)) for field in PRESERVED_FIELDS}
    backup_dir = Path(unreal.Paths.project_saved_dir()) / 'UE_MCP_Bridge' / (
        'dodge-to-run-' + datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    backup_dir.mkdir(parents=True)
    asset_file = Path(unreal.Paths.project_content_dir()) / (ABILITY_PATH[len('/Game/'):] + '.uasset')
    if not asset_file.is_file():
        raise RuntimeError('未找到闪避蓝图磁盘文件，未执行配置。')
    for extension in ('.uasset', '.uexp', '.ubulk'):
        source = asset_file.with_suffix(extension)
        if source.is_file():
            shutil.copy2(source, backup_dir / source.name)
    manifest = {'before': {field: stable_value(value) for field, value in before.items()},
                'preserved': preserved, 'expected': {field: stable_value(value) for field, value in expected.items()}}
    (backup_dir / 'before.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    try:
        with unreal.ScopedEditorTransaction('配置尤诺八向闪避接跑'):
            blueprint.modify()
            defaults.modify()
            for field, value in expected.items():
                defaults.set_editor_property(field, value)
            for field, value in expected.items():
                if stable_value(defaults.get_editor_property(field)) != stable_value(value):
                    raise RuntimeError('字段回读不一致：' + field)
            if preserved != {field: stable_value(defaults.get_editor_property(field)) for field in PRESERVED_FIELDS}:
                raise RuntimeError('原闪避引用或耐力配置意外改变。')
            if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False):
                raise RuntimeError('保存闪避蓝图失败。')
    except Exception:
        # 恢复本次写入的 CDO 字段；保留磁盘备份，不覆盖用户其他文件。
        for field, value in before.items():
            defaults.set_editor_property(field, value)
        raise
    result.update({'written': True, 'backup': str(backup_dir), 'preservedSettings': preserved,
                   'existingInstances': inspect_existing_instances(defaults, expected)})
    (backup_dir / 'after.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    unreal.log(json.dumps(result, ensure_ascii=False))
    unreal.log_warning('接跑引用已保存到蓝图默认值。请停止 PIE，打开 BP_GA_Dodge_Yuno，'
                       '手动点击编译并保存，然后重新开始游戏；本脚本未编译蓝图，未更新已有游戏实例。')
    return result


if __name__ == '__main__':
    configure_dodge_to_run()
