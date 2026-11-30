"""一次性迁移旧伤害配置；迁移数据写入 AttributeSet，不增加运行时回退通道。"""
import json
import shutil
from datetime import datetime
from pathlib import Path

import unreal


def migrate():
    # 迁移记录与备份使用绝对项目路径；重复执行只回读，不再次改写倍率。
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    report_dir = project / 'Saved/UE_MCP_Bridge/attribute-damage-migration'
    report_dir.mkdir(parents=True, exist_ok=True)
    marker = report_dir / 'result.json'
    if marker.exists():
        unreal.log('属性来源迁移已完成：' + str(marker))
        return json.loads(marker.read_text(encoding='utf-8'))
    # 20 为旧普通动作基础伤害的换算基准；它只参与这次资产迁移。
    action_reference = 20.0
    character_defaults = {
        '/Game/AI/Normal/BP_Enemy_Base': 20.0,
        '/Game/AI/Normal/Katana/BP_Enemy_Katana': 20.0,
        '/Game/AI/BOSS/BOSS_Gate_Keeper': 25.0,
        '/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter': 20.0,
        '/Game/ThirdPerson/Blueprints/BP_Yuno': 40.0,
    }
    changes = []

    # 写入前验证全部对象和旧字段；新模块已删除 BaseDamage 时明确停止，避免部分迁移。
    characters = {}
    for path in character_defaults:
        bp = unreal.load_asset(path)
        if not bp or not bp.generated_class():
            raise RuntimeError('角色蓝图不存在：' + path)
        attrs = unreal.get_default_object(bp.generated_class()).get_editor_property('AbilityAttributeSet')
        if not attrs:
            raise RuntimeError('角色缺少属性集：' + path)
        for name in ['AttackPower', 'Defense', 'CriticalChance', 'CriticalDamage']:
            attrs.get_editor_property(name)
        characters[path] = (bp, attrs)
    data_path = '/Game/ThirdPerson/Data/DA_Anim_LightCombo_Yuno'
    data = unreal.load_asset(data_path)
    if not data:
        raise RuntimeError('动作资产不存在：' + data_path)
    actions = data.get_editor_property('CombatActionMap')
    action_changes = []
    for tag, action in actions.items():
        try:
            old_base = action.get_editor_property('BaseDamage')
        except Exception as error:
            raise RuntimeError('此一次性工具需在仍加载旧 BaseDamage 字段的编辑器中迁移；当前没有修改任何资产。') from error
        old_multiplier = action.get_editor_property('DamageMultiplier')
        multiplier = old_base / action_reference * old_multiplier
        action.set_editor_property('DamageMultiplier', multiplier)
        actions[tag] = action
        action_changes.append({'tag': tag.export_text(), 'oldBaseDamage': old_base, 'oldMultiplier': old_multiplier, 'newMultiplier': multiplier})

    backup_dir = report_dir / ('backup-' + datetime.now().strftime('%Y%m%d-%H%M%S'))
    backup_dir.mkdir()

    def backup(asset):
        package = asset.get_path_name().split('.')[0]
        relative = Path('Content') / (package.removeprefix('/Game/') + '.uasset')
        source = project / relative
        if not source.exists():
            raise RuntimeError('找不到待备份资产：' + str(source))
        dest = backup_dir / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, dest)

    def set_attribute(attrs, name, value):
        current = attrs.get_editor_property(name)
        current.import_text(f'(BaseValue={value:.9g},CurrentValue={value:.9g})')
        attrs.set_editor_property(name, current)

    # 全部磁盘备份完成后才开始修改资产。
    for bp, _ in characters.values():
        backup(bp)
    backup(data)

    with unreal.ScopedEditorTransaction('迁移战斗属性来源到 AttributeSet'):
        for path, fallback in character_defaults.items():
            bp, attrs = characters[path]
            before = {k: attrs.get_editor_property(k).export_text() for k in ['AttackPower', 'Defense', 'CriticalChance', 'CriticalDamage']}
            bp.modify()
            attrs.modify()
            # 已配置的正攻击力保留；只有此前的占位零值采用已审计的迁移值。
            attack = attrs.get_editor_property('AttackPower')
            if '(BaseValue=0.000000,CurrentValue=0.000000)' == attack.export_text():
                set_attribute(attrs, 'AttackPower', fallback)
            critical = attrs.get_editor_property('CriticalDamage').export_text()
            if critical == '(BaseValue=0.000000,CurrentValue=0.000000)':
                set_attribute(attrs, 'CriticalDamage', 150.0)
            if not unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False):
                raise RuntimeError('保存角色失败：' + path)
            after = {k: attrs.get_editor_property(k).export_text() for k in before}
            changes.append({'asset': path, 'before': before, 'after': after})

        data.modify()
        data.set_editor_property('CombatActionMap', actions)
        if not unreal.EditorAssetLibrary.save_loaded_asset(data, only_if_is_dirty=False):
            raise RuntimeError('保存动作倍率失败：' + data_path)
        # 保存后再次读回倍率，确认工具实际写入。
        actual = data.get_editor_property('CombatActionMap')
        for tag, action in actual.items():
            if action.get_editor_property('DamageMultiplier') != actions[tag].get_editor_property('DamageMultiplier'):
                raise RuntimeError('动作倍率回读不一致')
        changes.append({'asset': data_path, 'actions': action_changes, 'readbackVerified': True})
    result = {'backup': str(backup_dir), 'changes': changes, 'note': '旧伤害字段由新 C++ 删除；这次只保存属性及动作倍率，不触发蓝图编译或 PIE。'}
    marker.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    unreal.log(json.dumps(result, ensure_ascii=False))
    return result


if __name__ == '__main__':
    migrate()
