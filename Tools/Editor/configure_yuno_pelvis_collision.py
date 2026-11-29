"""臀部覆盖修正的只读状态与属性计划，不编译蓝图。"""
import json
import unreal as u

# 目标动画蓝图资源。
asset_path='/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai'
# 参考空间臀部包络配置。
project_dir=u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
with open(project_dir+'Tools/Art/yuno_pelvis_collision_proxies.json',encoding='utf8') as stream:
    envelope=json.load(stream)
bp=u.load_asset(asset_path)
graph=u.BlueprintEditorLibrary.find_graph(bp,'AnimGraph')
pose=bp.get_editor_property('target_skeleton').get_reference_pose()
physics=[n for n in u.ObjectIterator(u.AnimGraphNode_KawaiiPhysics) if n.get_outer()==graph]
state=[]
plans=[]

def exported_array(values):
    return '('+','.join(v.export_text() for v in values)+')'

for n in physics:
    p=n.get_editor_property('node')
    root=str(p.get_editor_property('root_bone').get_editor_property('bone_name'))
    state.append(dict(name=n.get_name(),root=root,text=p.export_text()))
    if not globals().get('pelvis_build_plan',False):continue
    if 'Dress' not in root and root!='BBow_1':continue
    if p.get_editor_property('limits_data_asset') or p.get_editor_property('physics_asset_for_limits'):
        raise RuntimeError('节点已改用外部碰撞资源，不覆盖：'+root)
    if 'Keys=(' in p.get_editor_property('radius_curve_data').export_text():
        raise RuntimeError('骨点半径曲线已启用，需按曲线重新核对包络：'+root)
    caps=[v.copy() for v in p.get_editor_property('capsule_limits')]
    spheres=[v.copy() for v in p.get_editor_property('spherical_limits')]
    driver=envelope['driver']
    # 新臀部全部绑定骨盆，与左右大腿的摆动解耦。
    if any(str(v.get_editor_property('driving_bone').get_editor_property('bone_name'))==driver for v in caps):
        raise RuntimeError('已有骨盆胶囊，可能已应用本轮修正：'+root)
    bone_radius=p.get_editor_property('physics_settings').get_editor_property('radius')
    transform=pose.get_bone_pose(driver,u.AnimPoseSpaces.WORLD)
    for shape in envelope['shapes']:
        # 求解器会额外加上骨点半径；在代理半径中扣除，保持目标接触包络。
        radius=shape['radius']+envelope['margin_cm']-bone_radius
        if radius<=0:raise RuntimeError('当前骨点半径过大，无法生成臀部代理：'+root)
        if shape['kind']=='capsule':
            limit=u.CapsuleLimit()
            start=u.MathLibrary.inverse_transform_location(transform,u.Vector(*shape['start']))
            end=u.MathLibrary.inverse_transform_location(transform,u.Vector(*shape['end']))
            limit.set_editor_property('length',(end-start).length())
            limit.set_editor_property('offset_location',(start+end)*.5)
            limit.set_editor_property('offset_rotation',u.MathLibrary.make_rot_from_z(end-start))
            caps.append(limit)
        else:
            limit=u.SphericalLimit()
            limit.set_editor_property('offset_location',u.MathLibrary.inverse_transform_location(transform,u.Vector(*shape['center'])))
            spheres.append(limit)
        reference=limit.get_editor_property('driving_bone')
        reference.set_editor_property('bone_name',driver)
        limit.set_editor_property('driving_bone',reference)
        limit.set_editor_property('radius',radius)
    expected=p.copy()
    expected.set_editor_property('capsule_limits',caps)
    expected.set_editor_property('spherical_limits',spheres)
    plans.append(dict(name=n.get_name(),root=root,expected=expected.export_text(),fields=[
        dict(propertyName='Node.CapsuleLimits',value=exported_array(caps)),
        dict(propertyName='Node.SphericalLimits',value=exported_array(spheres))]))

print('PELVIS_STATE='+json.dumps(dict(nodes=state,plans=plans,coverage=envelope['coverage'],pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()]),ensure_ascii=False))
