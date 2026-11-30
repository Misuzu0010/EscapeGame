"""由同目录 CJS 调用，调整移动 Blend Space 的原生样本权重平滑。"""
import json
import unreal as u

# 编辑器桥接传入的操作与回退数据。
request = YUNO_DIRECTION_SMOOTHING_REQUEST
# 循环移动使用较明显的平滑，起步保留更快的方向响应。
targets = {'/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Yuno_Locomotion': 6.0,
           '/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Move_Start': 8.0}


def snapshot(path):
    asset = u.load_asset(path)
    axes = asset.get_editor_property('blend_parameters')
    samples = []
    for sample in asset.get_editor_property('sample_data'):
        animation = sample.get_editor_property('animation')
        position = sample.get_editor_property('sample_value')
        samples.append(dict(animation=animation.get_path_name(), position=[position.x,position.y,position.z]))
    return dict(path=path,
                speed=asset.get_editor_property('target_weight_interpolation_speed_per_sec'),
                ease=asset.get_editor_property('target_weight_interpolation_ease_in_out'),
                angle_wrap=axes[1].get_editor_property('wrap_input'),
                axes=[dict(name=str(axis.get_editor_property('display_name')),
                           min=axis.get_editor_property('min'),max=axis.get_editor_property('max'),
                           grid=axis.get_editor_property('grid_num')) for axis in axes],
                input_times=[v.get_editor_property('interpolation_time') for v in asset.get_editor_property('interpolation_param')],
                samples=samples)


def inspect():
    return dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),
                dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],
                assets=[snapshot(path) for path in targets])


def apply():
    state=inspect()
    if state['pie']:
        raise RuntimeError('写入前需要结束 PIE。')
    if set(state['dirty']) & set(targets):
        raise RuntimeError('目标混合空间有未保存修改，拒绝覆盖。')
    restore=request.get('restore')
    for path,speed in targets.items():
        asset=u.load_asset(path)
        before=next(row for row in state['assets'] if row['path']==path)
        old=next((row for row in (restore or []) if row['path']==path),None)
        # 回退只恢复本工具管理的三个字段，不覆盖其他编辑器设置。
        new_speed=old['speed'] if old else speed
        new_ease=old['ease'] if old else True
        new_wrap=old['angle_wrap'] if old else True
        axis=asset.get_editor_property('blend_parameters')[1]
        if str(axis.get_editor_property('display_name'))!='Angle' or axis.get_editor_property('min')!=-180.0 or axis.get_editor_property('max')!=180.0:
            raise RuntimeError('方向轴结构已变化，不能直接应用：'+path)
        # 环绕接缝两端必须使用相同序列，防止启用环绕后姿势不连续。
        edges={}
        for item in before['samples']:
            if abs(item['position'][1])==180.0:
                edges.setdefault(item['position'][0],{})[item['position'][1]]=item['animation']
        if any(pair.get(-180.0)!=pair.get(180.0) for pair in edges.values()):
            raise RuntimeError('方向轴两端样本不一致：'+path)
        asset.set_editor_property('target_weight_interpolation_speed_per_sec',new_speed)
        asset.set_editor_property('target_weight_interpolation_ease_in_out',new_ease)
        axes=asset.get_editor_property('blend_parameters')
        # 修改结构体副本后写回整个固定数组，触发编辑器更新。
        angle_axis=axes[1].copy()
        angle_axis.set_editor_property('wrap_input',new_wrap)
        axes[1]=angle_axis
        asset.set_editor_property('blend_parameters',axes)
        if not u.EditorAssetLibrary.save_loaded_asset(asset,False):
            raise RuntimeError('保存失败：'+path)
        after=snapshot(path)
        for key in ['samples','axes','input_times']:
            if before[key]!=after[key]:
                raise RuntimeError('非目标字段发生变化：'+path+' '+key)
        if (after['speed'],after['ease'],after['angle_wrap'])!=(new_speed,new_ease,new_wrap):
            raise RuntimeError('平滑参数回读不符：'+path+' '+str([after['speed'],after['ease'],after['angle_wrap']]))
    return inspect()


if request['action']=='inspect':
    result=inspect()
elif request['action']=='apply':
    result=apply()
else:
    raise RuntimeError('未知操作。')
print('DIRECTION_SMOOTHING='+json.dumps(result,ensure_ascii=False,separators=(',',':')))
