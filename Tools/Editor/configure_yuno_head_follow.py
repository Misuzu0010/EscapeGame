"""由同目录 CJS 调用：复制移动序列，逐帧烘焙头颈跟随胸口的水平旋转。"""

import json
import math
from pathlib import Path
import unreal as u

# 当前请求由 CJS 注入，不使用进程命令行读取编辑器参数。
request = HEAD_FOLLOW_REQUEST
# 只处理当前尤诺的基础移动混合空间。
blend_paths = ['/Game/ThirdPerson/AnimationAsset/Locomotion/' + name for name in
               ['BS_Yuno_Locomotion', 'BS_Move_Start', 'BS_Move_End']]
# 修正版单独存放，原始序列继续供其他动作和回退使用。
destination_root = '/Game/ThirdPerson/AnimationAsset/Sequences/HeadFollowBody'
# 本次仅修改这两根骨骼的旋转轨道。
neck_bone, head_bone, chest_bone = '首', '頭', '上半身2'
# 对应骨架的参考姿势，用于消除不同骨骼初始轴向的差异。
reference = u.load_asset('/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai').get_editor_property('target_skeleton').get_reference_pose()
# 使用原始动画轨道求解，避免把压缩误差再次烘焙进修正版。
options = u.AnimPoseEvaluationOptions(evaluation_type=u.AnimDataEvalType.RAW,
                                     extract_root_motion=False)
# 通用前向只用于比较同一参考坐标系内的水平朝向。
forward = (0.0, -1.0, 0.0)
# 当前工具版本，防止覆盖其他批次生成的副本。
version = 'head-follow-chest-yaw-v1'


def emit(value):
    print('HEAD_FOLLOW_RESULT=' + json.dumps(value, ensure_ascii=False, separators=(',', ':')))


def package(asset):
    return asset.get_path_name().split('.')[0]


def qlist(q):
    return [q.x, q.y, q.z, q.w]


def qmul(a, b):
    x, y, z, w = a
    xx, yy, zz, ww = b
    return [w*xx+x*ww+y*zz-z*yy, w*yy-x*zz+y*ww+z*xx,
            w*zz+x*yy-y*xx+z*ww, w*ww-x*xx-y*yy-z*zz]


def qinv(q):
    norm = sum(v*v for v in q)
    return [-q[0]/norm, -q[1]/norm, -q[2]/norm, q[3]/norm]


def qrotate(q, v):
    return qmul(qmul(q, [*v, 0.0]), qinv(q))[:3]


def qyaw(angle):
    return [0.0, 0.0, math.sin(angle/2), math.cos(angle/2)]


def wrapped(angle):
    return math.atan2(math.sin(angle), math.cos(angle))


def heading(q, bone):
    ref_q = qlist(reference.get_bone_pose(bone, u.AnimPoseSpaces.WORLD).rotation)
    direction = qrotate(qmul(q, qinv(ref_q)), forward)
    if math.hypot(direction[0], direction[1]) < 0.1:
        raise RuntimeError('骨骼朝向接近竖直，不能稳定求水平旋转：' + bone)
    return wrapped(math.atan2(direction[1], direction[0]) - math.atan2(forward[1], forward[0]))


def sample(sequence, time):
    return u.AnimPoseExtensions.get_anim_pose_at_time(sequence, time, options)


def bone_transform(pose, bone, space=u.AnimPoseSpaces.WORLD):
    return u.AnimPoseExtensions.get_bone_pose(pose, bone, space)


def snapshot_blends():
    rows = []
    for path in blend_paths:
        blend = u.load_asset(path)
        samples = []
        for index, item in enumerate(blend.get_editor_property('sample_data')):
            animation = item.get_editor_property('animation')
            point = item.get_editor_property('sample_value')
            samples.append(dict(index=index, animation=package(animation), position=[point.x, point.y, point.z]))
        rows.append(dict(path=path, samples=samples))
    return rows


def metadata(sequence):
    model = sequence.get_editor_property('data_model_interface')
    rate = model.get_frame_rate()
    curves = {}
    for name in u.AnimationLibrary.get_animation_curve_names(sequence, u.RawCurveTrackTypes.RCT_FLOAT):
        times, values = u.AnimationLibrary.get_float_keys(sequence, name)
        # UE 的 FName 不区分大小写，复制资源后显示大小写可能规范化。
        curves[str(name).casefold()] = dict(times=list(times), values=list(values))
    return dict(length=sequence.get_play_length(), frames=model.get_number_of_frames(),
                keys=model.get_number_of_keys(), rate=[rate.numerator, rate.denominator],
                curves=curves, notify_count=len(u.AnimationLibrary.get_animation_notify_events(sequence)),
                sync_marker_count=len(u.AnimationLibrary.get_animation_sync_markers(sequence)),
                root_motion=[str(sequence.get_editor_property(p)) for p in
                             ['enable_root_motion', 'force_root_lock', 'root_motion_root_lock']],
                bone_tracks=sorted(str(n) for n in model.get_bone_track_names()))


def require_stopped():
    if u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world():
        raise RuntimeError('当前 PIE 正在运行，未写入资源。')


def inspect():
    require_stopped()
    blends = snapshot_blends()
    paths = sorted({s['animation'] for b in blends for s in b['samples']
                    if u.load_asset(s['animation']).get_name().startswith(('AS_Run_', 'AS_Walk_'))})
    dirty = {p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    targets = set(paths + blend_paths)
    if dirty & targets:
        raise RuntimeError('目标资源包含未保存修改：' + str(sorted(dirty & targets)))
    clips = []
    for path in paths:
        if '/HeadFollowBody/' in path:
            raise RuntimeError('已装配修正版，请使用已有报告验证或回退。')
        source = u.load_asset(path)
        destination = destination_root + '/' + source.get_name() + '_HeadFollow'
        if u.EditorAssetLibrary.does_asset_exist(destination):
            raise RuntimeError('修正版路径已存在，拒绝覆盖：' + destination)
        clips.append(dict(source=path, destination=destination, metadata=metadata(source)))
    return dict(blends=blends, clips=clips, version=version)


def bake():
    require_stopped()
    source = u.load_asset(request['source'])
    destination = request['destination']
    if not source or u.EditorAssetLibrary.does_asset_exist(destination):
        raise RuntimeError('源动画不存在或目标路径已存在。')
    info = metadata(source)
    tracks = {neck_bone: [[], [], []], head_bone: [[], [], []]}
    changes = []
    for index in range(info['keys']):
        time = index * info['rate'][1] / info['rate'][0]
        pose = sample(source, min(time, info['length']))
        chest = qlist(bone_transform(pose, chest_bone).rotation)
        neck = qlist(bone_transform(pose, neck_bone).rotation)
        head = qlist(bone_transform(pose, head_bone).rotation)
        target_heading = heading(chest, chest_bone)
        neck_delta = wrapped(target_heading - heading(neck, neck_bone))
        head_delta = wrapped(target_heading - heading(head, head_bone))
        corrected_neck = qmul(qyaw(neck_delta), neck)
        corrected_head = qmul(qyaw(head_delta), head)
        # 只叠加组件空间的水平旋转，原俯仰、侧倾保持；再转回父骨局部空间。
        rotations = {neck_bone: qmul(qinv(chest), corrected_neck),
                     head_bone: qmul(qinv(corrected_neck), corrected_head)}
        for bone in tracks:
            local = bone_transform(pose, bone, u.AnimPoseSpaces.LOCAL)
            rotation = rotations[bone]
            # 统一相邻四元数的符号，避免插值走不连续的表示。
            previous = tracks[bone][1]
            if previous and sum(a*b for a,b in zip(qlist(previous[-1]), rotation)) < 0:
                rotation = [-v for v in rotation]
            tracks[bone][0].append(local.translation)
            tracks[bone][1].append(u.Quat(*rotation))
            tracks[bone][2].append(local.scale3d)
        changes.append(abs(math.degrees(head_delta)))
    duplicate = u.EditorAssetLibrary.duplicate_asset(request['source'], destination)
    if not duplicate:
        raise RuntimeError('复制失败：' + destination)
    controller = duplicate.get_editor_property('controller')
    controller.open_bracket('尤诺头颈跟随身体：烘焙水平旋转', False)
    try:
        for bone, (positions, rotations, scales) in tracks.items():
            if not controller.set_bone_track_keys(bone, positions, rotations, scales, False):
                raise RuntimeError('写入旋转轨道失败：' + bone)
    finally:
        controller.close_bracket(False)
    u.EditorAssetLibrary.set_metadata_tag(duplicate, 'YunoHeadFollow.Source', request['source'])
    u.EditorAssetLibrary.set_metadata_tag(duplicate, 'YunoHeadFollow.Version', version)
    if not u.EditorAssetLibrary.save_loaded_asset(duplicate, False):
        raise RuntimeError('修正版保存失败：' + destination)
    return dict(source=request['source'], destination=destination, keys=info['keys'],
                max_yaw_correction=max(changes), mean_yaw_correction=sum(changes)/len(changes))


def verify():
    source = u.load_asset(request['source'])
    fixed = u.load_asset(request['destination'])
    info, fixed_info = metadata(source), metadata(fixed)
    if info != fixed_info:
        differences = {key:dict(source=value,fixed=fixed_info[key]) for key,value in info.items() if value!=fixed_info[key]}
        raise RuntimeError('动画元数据发生非预期变化：' + json.dumps(differences,ensure_ascii=False))
    errors, before = [], []
    max_tilt_error = 0.0
    max_unrelated_error = 0.0
    # 检查姿势数据，不启动 PIE；包含关键帧与帧间位置。
    for index in range(info['frames']*2+1):
        time = min(index*info['rate'][1]/(2*info['rate'][0]), info['length'])
        original_pose, fixed_pose = sample(source, time), sample(fixed, time)
        original_chest = qlist(bone_transform(original_pose, chest_bone).rotation)
        original_head = qlist(bone_transform(original_pose, head_bone).rotation)
        fixed_head = qlist(bone_transform(fixed_pose, head_bone).rotation)
        target = heading(original_chest, chest_bone)
        errors.append(abs(math.degrees(wrapped(heading(fixed_head, head_bone)-target))))
        before.append(abs(math.degrees(wrapped(heading(original_head, head_bone)-target))))
        # 仅绕组件竖直轴旋转，应保持骨骼所有轴向的竖直分量。
        for bone in [neck_bone, head_bone]:
            oq=qlist(bone_transform(original_pose,bone).rotation)
            fq=qlist(bone_transform(fixed_pose,bone).rotation)
            for axis in [(1,0,0),(0,1,0),(0,0,1)]:
                max_tilt_error=max(max_tilt_error,abs(qrotate(oq,axis)[2]-qrotate(fq,axis)[2]))
            ol=bone_transform(original_pose,bone,u.AnimPoseSpaces.LOCAL)
            fl=bone_transform(fixed_pose,bone,u.AnimPoseSpaces.LOCAL)
            max_unrelated_error=max(max_unrelated_error,(ol.translation-fl.translation).length(),(ol.scale3d-fl.scale3d).length())
        # 脚步、胸口及头发自身的局部姿势不应被重写。
        if index % 8 == 0 or index == info['frames']*2:
            for bone in ['尤诺','腰','上半身2','左足首D','右足首D','左Tail_1','右Tail_1','左Tail_18','右Tail_18']:
                ol=bone_transform(original_pose,bone,u.AnimPoseSpaces.LOCAL)
                fl=bone_transform(fixed_pose,bone,u.AnimPoseSpaces.LOCAL)
                max_unrelated_error=max(max_unrelated_error,(ol.translation-fl.translation).length(),(ol.scale3d-fl.scale3d).length(),
                                        1-abs(sum(a*b for a,b in zip(qlist(ol.rotation),qlist(fl.rotation)))))
    if max(errors) > 0.3 or max_tilt_error > 0.003 or max_unrelated_error > 0.001:
        raise RuntimeError('回读超出容差：' + str([max(errors),max_tilt_error,max_unrelated_error]))
    return dict(source=request['source'],destination=request['destination'],samples=len(errors),
                before_mean_error=sum(before)/len(before),after_mean_error=sum(errors)/len(errors),
                after_max_error=max(errors),max_tilt_error=max_tilt_error,max_unrelated_error=max_unrelated_error)


action = request['action']
if action == 'inspect':
    emit(inspect())
elif action == 'bake':
    emit(bake())
elif action == 'verify':
    emit(verify())
elif action == 'snapshot':
    emit(dict(blends=snapshot_blends(),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()]))
else:
    raise RuntimeError('未知操作：' + action)
