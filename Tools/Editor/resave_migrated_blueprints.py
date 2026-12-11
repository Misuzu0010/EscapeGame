"""
在物理移除 UStateMachineComponent 与 UEscapeCombatComponent 后，
批量重新打开、编译并落盘保存 6 个角色/敌人/Boss 蓝图，清除旧序列化子对象残余，
同时验证每个蓝图的 ReactionProfile (DA_Reaction_*) 引用仍完整保留。
"""
import unreal

BLUEPRINTS = [
    ('/Game/ThirdPerson/Blueprints/BP_Yuno', '/Game/Combat/Reactions/DA_Reaction_Yuno.DA_Reaction_Yuno'),
    ('/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter', '/Game/Combat/Reactions/DA_Reaction_ThirdPersonCharacter.DA_Reaction_ThirdPersonCharacter'),
    ('/Game/AI/Normal/BP_Enemy_Base', '/Game/Combat/Reactions/DA_Reaction_Enemy_Base.DA_Reaction_Enemy_Base'),
    ('/Game/AI/Normal/Katana/BP_Enemy_Katana', '/Game/Combat/Reactions/DA_Reaction_Enemy_Katana.DA_Reaction_Enemy_Katana'),
    ('/Game/AI/BOSS/BOSS_Gate_Keeper', '/Game/Combat/Reactions/DA_Reaction_Boss_GateKeeper.DA_Reaction_Boss_GateKeeper'),
    ('/Game/AI/BOSS/Godefroy/BP_Boss_Godefroy', '/Game/Combat/Reactions/DA_Reaction_Boss_Godefroy.DA_Reaction_Boss_Godefroy'),
]


def resave_all():
    for bp_path, expected_profile in BLUEPRINTS:
        bp = unreal.load_asset(bp_path)
        if not bp:
            raise RuntimeError(f'[ResaveBP] 无法加载蓝图: {bp_path}')

        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        profile = cdo.get_editor_property('reaction_profile')
        if not profile or profile.get_path_name() != expected_profile:
            raise RuntimeError(
                f'[ResaveBP] ReactionProfile 校验失败: {bp_path} expected={expected_profile}, actual={profile.get_path_name() if profile else None}'
            )

        if not unreal.EditorAssetLibrary.save_loaded_asset(bp, False):
            raise RuntimeError(f'[ResaveBP] 保存蓝图失败: {bp_path}')

        unreal.log(f'[ResaveBP] 编译保存成功且 ReactionProfile 校验通过: {bp_path} -> {profile.get_path_name()}')

    unreal.log(f'[ResaveBP] 全部 {len(BLUEPRINTS)} 个蓝图已完成无残余清理并落盘。')


if __name__ == '__main__':
    resave_all()
