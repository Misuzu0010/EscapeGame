"""
将 6 个角色/敌人/Boss 蓝图上旧 StateMachineComp 序列化的 29 项受击/破势/倒地/死亡配置
无损迁出为独立 UCombatReactionProfileDataAsset 资产，并回写到各蓝图 CDO 的 ReactionProfile 属性。

支持两种模式：
  1. 编辑器 Python 控制台直接执行：
     exec(open(unreal.Paths.project_dir() + 'Tools/Editor/migrate_statemachine_to_reaction_profile.py', encoding='utf-8').read())
  2. 命令行无头执行（推荐在独立 worktree 中执行）：
     UnrealEditor-Cmd.exe "<Project>.uproject" -run=pythonscript -script="Tools/Editor/migrate_statemachine_to_reaction_profile.py" -unattended -nop4
"""
import unreal

TARGET_BLUEPRINTS = [
    ('/Game/ThirdPerson/Blueprints/BP_Yuno', '/Game/Combat/Reactions', 'DA_Reaction_Yuno'),
    ('/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter', '/Game/Combat/Reactions', 'DA_Reaction_ThirdPersonCharacter'),
    ('/Game/AI/Normal/BP_Enemy_Base', '/Game/Combat/Reactions', 'DA_Reaction_Enemy_Base'),
    ('/Game/AI/Normal/Katana/BP_Enemy_Katana', '/Game/Combat/Reactions', 'DA_Reaction_Enemy_Katana'),
    ('/Game/AI/BOSS/BOSS_Gate_Keeper', '/Game/Combat/Reactions', 'DA_Reaction_Boss_GateKeeper'),
    ('/Game/AI/BOSS/Godefroy/BP_Boss_Godefroy', '/Game/Combat/Reactions', 'DA_Reaction_Boss_Godefroy'),
]

SCALAR_AND_OBJECT_PROPS = [
    'posture_reaction_enabled',
    'hit_break_threshold',
    'knock_down_rearm_threshold',
    'hit_break_montage',
    'block_hit_break_montage',
    'block_recovery_duration',
    'hit_reaction_duration',
    'hit_break_duration',
    'air_large_hit_to_air_montage',
    'air_large_hit_floor_loop_montage',
    'air_large_hit_floor_end_montage',
    'knock_down_montage',
    'knock_down_start_section_name',
    'knock_down_loop_section_name',
    'knock_down_end_section_name',
    'wait_loop_cycle_before_knock_down_end',
    'knock_down_start_montage',
    'knock_down_loop_montage',
    'knock_down_end_montage',
    'knock_down_loop_minimum_duration',
    'restore_posture_on_knock_down_recover',
    'knock_down_recover_posture_ratio',
    'normal_hit_death_montage',
    'large_hit_death_montage',
    'knock_down_death_b_montage',
    'knock_down_death_f_montage',
]

STRUCT_PROPS = [
    'normal_hit_montages',
    'large_hit_montages',
    'knock_down_death_direction_mapping',
]


def _prop_repr(val):
    if val is None:
        return 'None'
    if isinstance(val, unreal.Object):
        return val.get_path_name()
    if isinstance(val, unreal.StructBase):
        return val.export_text()
    return repr(val)


def _get_or_create_profile(package_path: str, asset_name: str):
    full_path = f'{package_path}/{asset_name}'
    if unreal.EditorAssetLibrary.does_asset_exist(full_path):
        existing = unreal.load_asset(full_path)
        if existing:
            return existing

    if not unreal.EditorAssetLibrary.does_directory_exist(package_path):
        unreal.EditorAssetLibrary.make_directory(package_path)

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.CombatReactionProfileDataAsset)
    created = asset_tools.create_asset(asset_name, package_path, unreal.CombatReactionProfileDataAsset, factory)
    if not created:
        raise RuntimeError(f'创建 DataAsset 失败: {full_path}')
    return created


def migrate_all():
    migrated = []
    for bp_path, da_dir, da_name in TARGET_BLUEPRINTS:
        bp = unreal.load_asset(bp_path)
        if not bp:
            unreal.log_warning(f'[ReactionMigration] 未找到蓝图，跳过: {bp_path}')
            continue

        gen_class = bp.generated_class()
        if not gen_class:
            raise RuntimeError(f'蓝图缺少 generated_class: {bp_path}')

        cdo = unreal.get_default_object(gen_class)
        sm = cdo.get_editor_property('state_machine_comp')
        if not sm:
            unreal.log_warning(f'[ReactionMigration] 蓝图 CDO 无 state_machine_comp，跳过: {bp_path}')
            continue

        profile = _get_or_create_profile(da_dir, da_name)

        # 1. 复制标量、FName、UObject 引用字段
        for prop in SCALAR_AND_OBJECT_PROPS:
            val = sm.get_editor_property(prop)
            profile.set_editor_property(prop, val)

        # 2. 复制结构体字段
        for prop in STRUCT_PROPS:
            val = sm.get_editor_property(prop)
            profile.set_editor_property(prop, val)

        # 3. 逐字段回读一致性断言
        for prop in SCALAR_AND_OBJECT_PROPS + STRUCT_PROPS:
            expected = _prop_repr(sm.get_editor_property(prop))
            actual = _prop_repr(profile.get_editor_property(prop))
            if expected != actual:
                raise RuntimeError(
                    f'[ReactionMigration] 字段校验不一致: {bp_path}.{prop} expected={expected}, actual={actual}'
                )

        # 4. 绑定至蓝图 CDO 并编译保存
        cdo.set_editor_property('reaction_profile', profile)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)

        if not unreal.EditorAssetLibrary.save_loaded_asset(profile, False):
            raise RuntimeError(f'保存 DataAsset 失败: {da_dir}/{da_name}')
        if not unreal.EditorAssetLibrary.save_loaded_asset(bp, False):
            raise RuntimeError(f'保存蓝图失败: {bp_path}')

        # 5. 二次校验蓝图 CDO 的 reaction_profile 引用
        reloaded_cdo = unreal.get_default_object(bp.generated_class())
        wired = reloaded_cdo.get_editor_property('reaction_profile')
        if not wired or wired.get_path_name() != profile.get_path_name():
            raise RuntimeError(f'[ReactionMigration] 蓝图回读绑定失败: {bp_path} -> {wired}')

        migrated.append((bp_path, profile.get_path_name()))
        unreal.log(f'[ReactionMigration] 迁移成功: {bp_path} -> {profile.get_path_name()}')

    unreal.log(f'[ReactionMigration] 全部完成，共迁移 {len(migrated)} 个蓝图资产。')
    return migrated


if __name__ == '__main__':
    migrate_all()
