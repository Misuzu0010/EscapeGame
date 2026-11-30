"""编译 C++、重启 Editor 后运行，配置尤诺的提前接跑与脚步相位。

exec(open(unreal.Paths.project_dir() + 'Tools/Editor/configure_dodge_run_handoff.py', encoding='utf-8').read())

不编译蓝图，不启动 PIE，不修改 Montage、Sequence、已有通知或跑速。
完成后需手动编译并保存 BP_GA_Dodge_Yuno 和 ABP_Final_Samurai。
"""
from datetime import datetime
from pathlib import Path
import hashlib
import json
import shutil
import unreal

ABILITY = '/Game/ThirdPerson/Blueprints/Abilities/BP_GA_Dodge_Yuno'
ANIM_BP = '/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai'


def configure_dodge_run_handoff(preflight_only=False, slot_only=False):
    """slot_only 只预装现有 Slot；不宣称尚未加载的 C++ 功能已经可用。"""
    project = Path(unreal.Paths.project_dir()).resolve()
    data = json.loads((project/'Tools/Editor/dodge_run_handoff_yuno.json').read_text(encoding='utf-8'))
    for relative, expected in data['sequence_sha256'].items():
        if hashlib.sha256((project/relative).read_bytes()).hexdigest() != expected:
            raise RuntimeError('采样动画已发生变化，需要重新核对脚步相位：' + relative)
    if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError('请先停止游戏；本工具只配置 Editor 资产。')
    ability = unreal.load_asset(ABILITY)
    anim_bp = unreal.load_asset(ANIM_BP)
    defaults = unreal.get_default_object(ability.generated_class())
    source_graph = unreal.BlueprintEditorLibrary.find_graph(anim_bp, 'AnimGraph')
    if not source_graph:
        raise RuntimeError('未找到尤诺 AnimBP 的源 AnimGraph。')
    slot_class = unreal.load_class(None, '/Script/AnimGraph.AnimGraphNode_Slot')
    # 蓝图编译会在 ExecuteUbergraph 中生成同名副本；只编辑源 AnimGraph 的节点。
    nodes = [o for o in unreal.ObjectIterator(slot_class)
             if o.get_outer() == source_graph and
             str(o.get_editor_property('node').get_editor_property('slot_name')) == 'DefaultSlot']
    if len(nodes) != 1:
        raise RuntimeError('源 AnimGraph 预期一个 DefaultSlot，实际为 ' + str(len(nodes)) +
                           '：' + ', '.join(o.get_path_name() for o in nodes))
    slot = nodes[0]
    node_before = slot.get_editor_property('node')
    update_before = node_before.get_editor_property('always_update_source_pose')
    missing = []
    before = {}
    for field in ['run_handoff_settings', 'allow_early_run_handoff', 'run_handoff_blend_time']:
        try:
            before[field] = defaults.get_editor_property(field)
        except Exception:
            missing.append(field)
    result = dict(ready=not missing, missing_fields=missing, written=False,
                  source_graph=source_graph.get_path_name(), slot_node=slot.get_path_name(),
                  slot_always_updates=update_before,
                  manual_compile_required=[ABILITY, ANIM_BP])
    if preflight_only:
        return result
    if missing and not slot_only:
        raise RuntimeError('新 C++ 字段尚未加载，请先编译并重启 Editor：' + ', '.join(missing))
    dirty = {p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    targets = [anim_bp] if slot_only else [anim_bp, ability]
    if any(a.get_path_name().split('.')[0] in dirty for a in targets):
        raise RuntimeError('目标蓝图有未保存修改，请先手动保存，再执行工具。')
    backup = project/'Saved/UE_MCP_Bridge'/('dodge-run-handoff-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    backup.mkdir(parents=True)
    for asset in targets:
        source = project/'Content'/(asset.get_path_name().split('.')[0][len('/Game/'):] + '.uasset')
        for extension in ['.uasset', '.uexp', '.ubulk']:
            sidecar = source.with_suffix(extension)
            if sidecar.is_file():
                shutil.copy2(sidecar, backup/sidecar.name)
    rows = []
    if not slot_only:
        for row in data['rows']:
            settings = unreal.DodgeRunHandoffSettings()
            settings.set_editor_property('handoff_time', row['handoff_time'])
            settings.set_editor_property('run_start_phases', row['run_start_phases'])
            rows.append(settings)
    # 已配置的时间、相位与混合参数留给用户微调，重复执行工具不覆盖。
    initialize_settings = not slot_only and not before['run_handoff_settings']
    result['previous_settings'] = [x.export_text() for x in before.get('run_handoff_settings', [])]
    result['slot_always_updated_before'] = update_before
    (backup/'before.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    try:
        with unreal.ScopedEditorTransaction('配置尤诺闪避提前接跑与脚步相位'):
            anim_bp.modify()
            slot.modify()
            node = slot.get_editor_property('node')
            node.set_editor_property('always_update_source_pose', True)
            slot.set_editor_property('node', node)
            if initialize_settings:
                ability.modify()
                defaults.modify()
                defaults.set_editor_property('run_handoff_settings', rows)
                defaults.set_editor_property('allow_early_run_handoff', True)
                defaults.set_editor_property('run_handoff_blend_time', 0.08)
            assert slot.get_editor_property('node').get_editor_property('always_update_source_pose')
            if not slot_only:
                actual = defaults.get_editor_property('run_handoff_settings')
                assert len(actual) == 8 and all(len(x.get_editor_property('run_start_phases')) == 8 for x in actual)
            for asset in targets:
                if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
                    raise RuntimeError('保存失败：' + asset.get_path_name())
    except Exception:
        node = slot.get_editor_property('node')
        node.set_editor_property('always_update_source_pose', update_before)
        slot.set_editor_property('node', node)
        if initialize_settings:
            for field, value in before.items():
                defaults.set_editor_property(field, value)
        for asset in targets:
            unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
        raise
    # CDO 回读不足以证明新对象能继承；蓝图的默认属性复制缓存可能仍是旧版本。
    new_instance_matches_defaults = None
    if not slot_only:
        probe = unreal.new_object(ability.generated_class())
        expected = [x.export_text() for x in defaults.get_editor_property('run_handoff_settings')]
        copied = [x.export_text() for x in probe.get_editor_property('run_handoff_settings')]
        new_instance_matches_defaults = expected == copied
    result.update(written=True, slot_always_updates=True, settings_initialized=initialize_settings,
                  backup=str(backup), early_handoff_configured=not slot_only and new_instance_matches_defaults,
                  new_instance_matches_defaults=new_instance_matches_defaults,
                  settings_after=[] if slot_only else [x.export_text() for x in defaults.get_editor_property('run_handoff_settings')])
    (backup/'after.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    unreal.log(json.dumps(result,ensure_ascii=False))
    if new_instance_matches_defaults is False:
        unreal.log_warning('默认数据已保存，但新 Ability 对象未继承。请在项目根命令行运行 '
                           'node Tools/Editor/configure_yuno_run_start.cjs 刷新复制缓存，'
                           '或手动编译并保存 BP_GA_Dodge_Yuno；不要把 CDO 回读当作运行生效。')
    unreal.log_warning('配置已保存；请手动编译并保存两个目标蓝图。未编译、未启动游戏，运行观感待验收。')
    return result


if __name__ == '__main__':
    configure_dodge_run_handoff()
