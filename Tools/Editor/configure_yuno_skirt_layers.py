"""只生成分层物理的属性计划；由配套 CJS 负责备份、写入和回读。"""
import json
import unreal as u

# 目标动画蓝图及几何拟合输入。
asset_path = '/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai'
project_dir = u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
with open(project_dir+'Tools/Art/yuno_skirt_collision_proxies.json',encoding='utf8') as stream:
    proxies=json.load(stream)
bp=u.load_asset(asset_path)
graph=u.BlueprintEditorLibrary.find_graph(bp,'AnimGraph')
pose=bp.get_editor_property('target_skeleton').get_reference_pose()
physics=[n for n in u.ObjectIterator(u.AnimGraphNode_KawaiiPhysics) if n.get_outer()==graph]
state=[]
for n in physics:
    p=n.get_editor_property('node')
    state.append(dict(name=n.get_name(),root=str(p.get_editor_property('root_bone').get_editor_property('bone_name')),text=p.export_text()))
by_root={entry['root']:entry for entry in state}
plans=[]

def bone_ref(value,name):
    value.set_editor_property('bone_name',name)
    return value

def extra_root(name):
    result=u.KawaiiPhysicsRootBoneSetting()
    result.set_editor_property('root_bone',bone_ref(result.get_editor_property('root_bone'),name))
    return result

def world_vector(value):
    return u.Vector(*value)

def capsule(item):
    result=u.CapsuleLimit()
    driver=item['driver']
    transform=pose.get_bone_pose(driver,u.AnimPoseSpaces.WORLD)
    start=u.MathLibrary.inverse_transform_location(transform,world_vector(item['start']))
    end=u.MathLibrary.inverse_transform_location(transform,world_vector(item['end']))
    result.set_editor_property('driving_bone',bone_ref(result.get_editor_property('driving_bone'),driver))
    result.set_editor_property('offset_location',(start+end)*.5)
    result.set_editor_property('offset_rotation',u.MathLibrary.make_rot_from_z(end-start))
    result.set_editor_property('radius',item['radius'])
    # 插件 Length 是球心间距，拟合结果已按该定义计算，不能再次减去直径。
    result.set_editor_property('length',(end-start).length())
    return result

def sphere(item):
    result=u.SphericalLimit()
    transform=pose.get_bone_pose(item['driver'],u.AnimPoseSpaces.WORLD)
    result.set_editor_property('driving_bone',bone_ref(result.get_editor_property('driving_bone'),item['driver']))
    result.set_editor_property('offset_location',u.MathLibrary.inverse_transform_location(transform,world_vector(item['center'])))
    result.set_editor_property('radius',item['radius'])
    return result

def export(value):
    if isinstance(value,list):return '('+','.join(v.export_text() for v in value)+')'
    if isinstance(value,bool):return 'True' if value else 'False'
    if isinstance(value,(int,float)):return str(value)
    return value.export_text()

def comparable(value):
    if hasattr(value,'export_text'):return value.export_text()
    if isinstance(value,(u.Array,list)):return [comparable(v) for v in value]
    return str(value)

def add_plan(n,changes):
    original=n.get_editor_property('node')
    expected=original.copy()
    fields=[]
    for python_name,cpp_name,value in changes:
        expected.set_editor_property(python_name,value)
        fields.append(dict(propertyName='Node.'+cpp_name,value=export(value)))
    plans.append(dict(name=n.get_name(),root=str(original.get_editor_property('root_bone').get_editor_property('bone_name')),expected=expected.export_text(),fields=fields))

for n in (physics if globals().get('yuno_build_plan',True) else []):
    p=n.get_editor_property('node')
    root=str(p.get_editor_property('root_bone').get_editor_property('bone_name'))
    if 'Dress' not in root:continue
    if p.get_editor_property('limits_data_asset') or p.get_editor_property('physics_asset_for_limits'):
        raise RuntimeError('目标已使用外部碰撞资源，不能覆盖：'+root)
    # 所有前后裙节点共用拟合腿部；既有髋球/膝球保留。
    caps=[capsule(item) for item in proxies['legs']]
    spheres=[s.copy() for s in p.get_editor_property('spherical_limits')]
    spheres.extend(sphere(item) for item in proxies['black'])
    changes=[('capsule_limits','CapsuleLimits',caps),('spherical_limits','SphericalLimits',spheres)]
    if root=='左DressC_1':
        # 接管同参数的左 E 链，为最后一个旧裙节点腾出白色装饰求解阶段。
        if p.get_editor_property('additional_root_bones'):raise RuntimeError('左 C 已有额外根')
        other=next(v.get_editor_property('node') for v in physics if v.get_name()==by_root['左DressE_1']['name'])
        for field in ['physics_settings','simulation_space','dummy_bone_length','bone_forward_axis',
                      'damping_curve_data','stiffness_curve_data','world_damping_location_curve_data',
                      'world_damping_rotation_curve_data','radius_curve_data','limit_angle_curve_data',
                      'gravity','enable_wind','wind_scale','wind_direction_noise_angle','simple_external_force',
                      'external_forces','custom_external_forces','exclude_bones','sync_bones']:
            if comparable(p.get_editor_property(field))!=comparable(other.get_editor_property(field)):
                raise RuntimeError('左 C/E 参数不同，不能合并：'+field)
        changes.append(('additional_root_bones','AdditionalRootBones',[extra_root('左DressE_1')]))
    if root=='左DressE_1':
        # 该图节点位于所有蓝色裙链之后，保证白色装饰读取本帧蓝裙姿势。
        if p.get_editor_property('additional_root_bones') or p.get_editor_property('bone_constraints'):
            raise RuntimeError('左 E 已有额外结构，不覆盖')
        new_root=bone_ref(p.get_editor_property('root_bone').copy(),'BBow_1')
        changes.append(('root_bone','RootBone',new_root))
        changes.append(('additional_root_bones','AdditionalRootBones',[extra_root('B_Liusu_1')]))
        settings=p.get_editor_property('physics_settings').copy()
        settings.set_editor_property('radius',1.0)
        changes.append(('physics_settings','PhysicsSettings',settings))
        caps.extend(capsule(item) for item in proxies['blue'])
        # 上面列表按引用交给 changes，补入蓝裙代理后统一导出。
        constraints=[]
        pairs=[('左BBow_'+str(row),'右BBow_'+str(row)) for row in range(1,7)]
        for row in range(1,6):
            pairs.extend([('左BBow_'+str(row),'右BBow_'+str(row+1)),('右BBow_'+str(row),'左BBow_'+str(row+1))])
        for a,b in pairs:
            constraint=u.ModifyBoneConstraint()
            constraint.set_editor_property('bone1',bone_ref(constraint.get_editor_property('bone1'),a))
            constraint.set_editor_property('bone2',bone_ref(constraint.get_editor_property('bone2'),b))
            constraints.append(constraint)
        changes.append(('bone_constraints','BoneConstraints',constraints))
        changes.append(('bone_constraint_iteration_count_after_collision','BoneConstraintIterationCountAfterCollision',4))
    add_plan(n,changes)

print('LAYER_STATE='+json.dumps(dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],nodes=state,plans=plans,coverage=proxies['coverage'],counts={key:len(proxies[key]) for key in ['legs','black','blue']}),ensure_ascii=False))
