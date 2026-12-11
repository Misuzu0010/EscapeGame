"""冷编译 C++ 并重启 Unreal Editor 后，在 Editor Python 控制台运行：

exec(open(unreal.Paths.project_dir() + 'Tools/Editor/build_yuno_knockdown_montage.py', encoding='utf-8').read())

功能：
1. 由 AS_Knock_Down_Start_Seq / Loop_Seq / End_Seq 创建或更新三段整合蒙太奇：
   /Game/ThirdPerson/AnimationAsset/Montages/Knock_Down/AM_KnockDown
   （DefaultSlot，Start→Loop 自动衔接、Loop→Loop 自循环、End→None 自然混出，BlendIn=0.20s，BlendOut=0.25s）
2. 自动写入 /Game/ThirdPerson/Blueprints/BP_Yuno 的 StateMachineComp.KnockDownMontage，
   编译并落盘保存，最后打印回读结果。
"""
import unreal

if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
    raise RuntimeError('请先停止 PIE，再执行倒地蒙太奇构建与装配脚本。')

ok = unreal.KnockDownMontageBuilderLibrary.build_and_wire_yuno_knock_down_montage(True)
if not ok:
    raise RuntimeError('构建 AM_KnockDown 或装配 BP_Yuno 失败，请查看 Output Log 详细错误。')

montage = unreal.load_asset('/Game/ThirdPerson/AnimationAsset/Montages/Knock_Down/AM_KnockDown')
bp = unreal.load_asset('/Game/ThirdPerson/Blueprints/BP_Yuno')
cdo = unreal.get_default_object(bp.generated_class())
profile = cdo.get_editor_property('reaction_profile')
assigned = profile.get_editor_property('knock_down_montage') if profile else None

unreal.log(
    f'[AM_KnockDown] 构建并装配成功：'
    f'Montage={montage.get_path_name()}, Length={montage.get_play_length():.3f}s, '
    f'BP_Yuno.ReactionProfile.KnockDownMontage={assigned.get_path_name() if assigned else None}'
)
