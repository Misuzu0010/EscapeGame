"""由同目录 CJS 调用，只调整跳跃混合空间的样本权重平滑。"""
import json
import unreal as u

# 桥接传入的操作及局部回退快照。
request=JUMP_SMOOTHING_REQUEST
# 起跳保持响应，落地允许约十分之一秒的姿势缓冲。
targets={'/Game/ThirdPerson/AnimationAsset/BlendSpaces/BS_Yuno_JumpStart':12.0,
         '/Game/ThirdPerson/AnimationAsset/BlendSpaces/BS_Yuno_JumpLand':10.0}

def snapshot(path):
    asset=u.load_asset(path)
    return dict(path=path,speed=asset.get_editor_property('target_weight_interpolation_speed_per_sec'),
                ease=asset.get_editor_property('target_weight_interpolation_ease_in_out'),
                wrap=asset.get_editor_property('blend_parameters')[1].get_editor_property('wrap_input'),
                samples=[dict(animation=s.get_editor_property('animation').get_path_name(),
                              point=[getattr(s.get_editor_property('sample_value'),axis) for axis in ['x','y','z']])
                         for s in asset.get_editor_property('sample_data')])

state=dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),
           dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],
           assets=[snapshot(p) for p in targets])
if request['action']=='apply':
    if state['pie'] or set(state['dirty']) & (set(targets)|{'/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai'}):
        raise RuntimeError('目标资源未保存或正在 PIE，请先保留编辑器中的工作。')
    for path,speed in targets.items():
        asset=u.load_asset(path)
        before=next(x for x in state['assets'] if x['path']==path)
        old=next((x for x in request.get('restore',[]) if x['path']==path),None)
        # 固定数组的结构体须复制后整体写回，才能持久化方向环绕。
        axes=asset.get_editor_property('blend_parameters')
        axis=axes[1].copy()
        axis.set_editor_property('wrap_input',old['wrap'] if old else True)
        axes[1]=axis
        asset.set_editor_property('blend_parameters',axes)
        asset.set_editor_property('target_weight_interpolation_speed_per_sec',old['speed'] if old else speed)
        asset.set_editor_property('target_weight_interpolation_ease_in_out',old['ease'] if old else True)
        if not u.EditorAssetLibrary.save_loaded_asset(asset,False):
            raise RuntimeError('保存失败：'+path)
        after=snapshot(path)
        if before['samples']!=after['samples']:
            raise RuntimeError('样本意外变化：'+path)
        expected=(old['speed'],old['ease'],old['wrap']) if old else (speed,True,True)
        if (after['speed'],after['ease'],after['wrap'])!=expected:
            raise RuntimeError('平滑参数回读不符：'+path)
    state['assets']=[snapshot(p) for p in targets]
elif request['action']!='inspect':
    raise RuntimeError('未知操作。')
print('JUMP_SMOOTHING='+json.dumps(state,ensure_ascii=False,separators=(',',':')))
