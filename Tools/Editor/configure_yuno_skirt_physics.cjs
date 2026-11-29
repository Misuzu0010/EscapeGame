// 尤诺裙摆首轮修正：独立求解分支，重建腿部碰撞，分别调整短裙和长摆。
// 默认仅读取；--apply 应用；--rollback <备份目录> 恢复。不编译 UE、不启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, read, asset, project} = require('./configure_yuno_jump_start.cjs');

// 所有修改前快照和回读结果的存放位置。
const backupRoot = path.join(project, 'Saved/UE_MCP_Bridge');
// 每次属性操作所针对的蓝图和动画图。
const base = {assetPath: asset, graphName: 'AnimGraph'};

async function python(code, marker) {
  const result = await rpc('execute_python', {code});
  const line = result.log_output?.find(item => item.output.startsWith(marker));
  if (!line || result.logErrorCount) throw Error(JSON.stringify(result));
  return JSON.parse(line.output.slice(marker.length));
}

const source = `import unreal as u, json
BP = '${asset}'
bp = u.load_asset(BP)
graph = u.BlueprintEditorLibrary.find_graph(bp, 'AnimGraph')
physics = [n for n in u.ObjectIterator(u.AnimGraphNode_KawaiiPhysics) if n.get_outer() == graph]
pose = bp.get_editor_property('target_skeleton').get_reference_pose()
def root(n):
    return str(n.get_editor_property('node').get_editor_property('root_bone').get_editor_property('bone_name'))
def emit(marker, value):
    print(marker + json.dumps(value, ensure_ascii=False, separators=(',', ':')))
`;

async function inspect() {
  return python(source + `
plans = []
for n in physics:
    name = root(n)
    if 'Dress' not in name:
        continue
    node = n.get_editor_property('node')
    if node.get_editor_property('limits_data_asset') or node.get_editor_property('physics_asset_for_limits'):
        raise RuntimeError('裙子已经改用外部碰撞资源，需重新核对：' + name)
    capsules = []
    alignment = []
    # 同一套几何规则生成各节点的内联碰撞，避免复制旧的无效驱动骨。
    for side in ['左', '右']:
        for start_bone, end_bone, radius in [(side+'足D',side+'ひざD',8.5),(side+'ひざD',side+'足首D',6.0)]:
            start = pose.get_bone_pose(start_bone, u.AnimPoseSpaces.WORLD)
            end = pose.get_bone_pose(end_bone, u.AnimPoseSpaces.WORLD).translation
            local_end = u.MathLibrary.inverse_transform_location(start, end)
            length = local_end.length()
            if length <= radius * 2:
                raise RuntimeError('腿段长度不足以放置胶囊：' + start_bone)
            capsule = u.CapsuleLimit()
            bone = capsule.get_editor_property('driving_bone')
            bone.set_editor_property('bone_name', start_bone)
            capsule.set_editor_property('driving_bone', bone)
            capsule.set_editor_property('radius', radius)
            capsule.set_editor_property('length', length-radius*2)
            capsule.set_editor_property('offset_location', local_end*0.5)
            capsule.set_editor_property('offset_rotation', u.MathLibrary.make_rot_from_z(local_end))
            capsules.append(capsule)
            alignment.append(dict(bone=start_bone, segment_cm=length-radius*2,
                                  radius_cm=radius, total_length_cm=length))
    settings = node.get_editor_property('physics_settings').copy()
    long_panel = name in ['左DressC_1','右DressC_1','左DressD_1','右DressD_1','左DressE_1','右DressE_1']
    mixed_panel = name in ['左Dress','右Dress']
    # 长摆保留柔软性；侧面节点兼管腰带，使用中间值。
    settings.set_editor_property('damping', 0.3 if long_panel else (0.35 if mixed_panel else 0.4))
    settings.set_editor_property('stiffness', 0.1 if long_panel else (0.15 if mixed_panel else 0.2))
    settings.set_editor_property('world_damping_rotation', 0.8 if long_panel else 0.85)
    spheres = [c.copy() for c in node.get_editor_property('spherical_limits')]
    existing_drivers = {str(c.get_editor_property('driving_bone').get_editor_property('bone_name')) for c in spheres}
    for side in ['左','右']:
        if side+'ひざD' in existing_drivers:
            continue
        # 独立的关节球覆盖两段胶囊球帽收窄处，屈膝时跟随膝骨。
        sphere = u.SphericalLimit()
        bone = sphere.get_editor_property('driving_bone')
        bone.set_editor_property('bone_name',side+'ひざD')
        sphere.set_editor_property('driving_bone',bone)
        sphere.set_editor_property('radius',6.5)
        spheres.append(sphere)
    fields = [dict(property='Node.CapsuleLimits', value='('+','.join(c.export_text() for c in capsules)+')'),
              dict(property='Node.PhysicsSettings', value=settings.export_text()),
              dict(property='Node.SphericalLimits', value='('+','.join(c.export_text() for c in spheres)+')')]
    if name in ['左Dress','右Dress']:
        old = [str(b.get_editor_property('bone_name')) for b in node.get_editor_property('exclude_bones')]
        excluded = list(dict.fromkeys(old+[name[0]+'Dress_B_1']))
        fields.append(dict(property='Node.ExcludeBones',value='('+','.join('(BoneName="'+b+'")' for b in excluded)+')'))
    if name == 'M_Dress':
        # 第零列直接固定在自身根骨，避免单列解算旋转共同父骨而牵动其他四列。
        fields.append(dict(property='Node.RootBone', value='(BoneName="DressF_0_0")'))
    plans.append(dict(name=n.get_name(), root=name, fields=fields, alignment=alignment,
                      before=node.export_text(), spheres=[c.export_text() for c in node.get_editor_property('spherical_limits')]))
emit('SKIRT_STATE=', dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),
     dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],
     plans=plans, protected={n.get_name():n.get_editor_property('node').export_text() for n in physics if 'Dress' not in root(n)}))
`, 'SKIRT_STATE=');
}

const get = (nodeId, propertyName) => rpc('read_node_property', {...base, nodeId, propertyName});
const set = (nodeId, propertyName, value) => rpc('set_node_property', {
  ...base, nodeId, propertyName, value, deferCompile: true,
});
const same = (a, b, message) => {
  if (JSON.stringify(a) !== JSON.stringify(b)) throw Error(message);
};

async function snapshot(changes) {
  const result = [];
  for (const change of changes) {
    const current = await get(change.nodeId, change.propertyName);
    if (typeof current.value !== 'string') throw Error('缺少属性回读：' + change.propertyName);
    result.push({...change, current: current.value});
  }
  return result;
}

async function restore(before, applied) {
  const errors = [];
  for (const change of [...applied].reverse()) {
    try {await set(change.nodeId, change.propertyName, change.before);}
    catch (error) {errors.push(String(error));}
  }
  if (errors.length) throw Error(errors.join('\n'));
  const restored = await read('AnimGraph');
  same(restored.nodes, before.graph.nodes, '恢复后的动画图与快照不同。');
  const state = await inspect();
  same(state.protected, before.state.protected, '恢复后的头发配置与快照不同。');
  same(state.plans.map(p => [p.name, p.before]), before.state.plans.map(p => [p.name, p.before]),
    '恢复后的裙子配置与快照不同。');
}

async function main() {
  const state = await inspect();
  if (state.pie) throw Error('PIE 正在运行，未写入。');
  if (state.dirty.includes(asset)) throw Error('目标蓝图有未保存修改，未写入。');
  if (state.plans.length !== 15 || Object.keys(state.protected).length !== 8)
    throw Error('头发或裙子节点数量与预期不同。');
  const graph = await read('AnimGraph');
  if (graph.hasMore) throw Error('动画图读取不完整。');
  if (process.argv[2] === '--rollback') {
    const dir = path.resolve(process.argv[3] || '');
    if (!dir.startsWith(backupRoot + path.sep)) throw Error('恢复目录必须位于本项目备份目录内。');
    const before = JSON.parse(fs.readFileSync(path.join(dir, 'before.json'), 'utf8'));
    const changes = JSON.parse(fs.readFileSync(path.join(dir, 'changes.json'), 'utf8'));
    const after = JSON.parse(fs.readFileSync(path.join(dir, 'after.json'), 'utf8'));
    same(graph.nodes, after.graph.nodes, '修正后动画图已有其他改动，停止自动恢复。');
    same(await snapshot(changes), after.properties, '修正后目标属性已有其他改动，停止自动恢复。');
    await restore(before, changes);
    console.log('已恢复裙子配置；未编译蓝图。');
    return;
  }
  // 同一备份内补齐关节球，保留本轮最初的完整恢复点。
  const incremental = process.argv[2] === '--add-knees';
  if (process.argv[2] !== '--apply' && !incremental) {
    console.log(JSON.stringify({state, graph}, null, 2));
    return;
  }
  const changes = [];
  for (const plan of state.plans) {
    const node = graph.nodes.find(n => n.class === 'AnimGraphNode_KawaiiPhysics' && n.title.endsWith('Root: '+plan.root));
    if (!node) throw Error('缺少目标图节点：' + plan.root);
    for (const field of plan.fields) {
      if (incremental && field.property !== 'Node.SphericalLimits') continue;
      const old = await get(node.id, field.property);
      if (typeof old.value !== 'string') throw Error('缺少原始属性：' + field.property);
      changes.push({nodeId: node.id, propertyName: field.property,
        before: old.value === '' ? '()' : old.value, value: field.value});
    }
  }
  const dir = incremental ? path.resolve(process.argv[3] || '') : path.join(backupRoot, 'yuno-skirt-' + Date.now());
  if (!dir.startsWith(backupRoot+path.sep)) throw Error('备份必须位于本项目备份目录内。');
  let existingChanges = [];
  const localBefore = {graph,state};
  let before = localBefore;
  if (incremental) {
    before = JSON.parse(fs.readFileSync(path.join(dir,'before.json'),'utf8'));
    existingChanges = JSON.parse(fs.readFileSync(path.join(dir,'changes.json'),'utf8'));
    const previous = JSON.parse(fs.readFileSync(path.join(dir,'after.json'),'utf8'));
    same(graph.nodes,previous.graph.nodes,'补齐关节球前动画图已有其他修改。');
    same(await snapshot(existingChanges),previous.properties,'补齐关节球前目标属性已有其他修改。');
  } else {
    fs.mkdirSync(dir, {recursive: true});
    const disk = path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
    for (const ext of ['.uasset','.uexp','.ubulk']) {
      if (fs.existsSync(disk+ext)) fs.copyFileSync(disk+ext, path.join(dir,path.basename(disk)+ext));
    }
    fs.writeFileSync(path.join(dir,'before.json'), JSON.stringify(before,null,2));
  }
  const allChanges = [...existingChanges,...changes];
  fs.writeFileSync(path.join(dir,'changes.json'), JSON.stringify(allChanges,null,2));
  const applied = [];
  try {
    for (const change of changes) {
      applied.push(change);
      await set(change.nodeId, change.propertyName, change.value);
    }
    const finalState = await inspect();
    const after = await read('AnimGraph');
    same(finalState.protected,state.protected,'已确认的头发配置发生变化。');
    // 改根骨仅允许标题变化，所有节点的引脚与接线必须原样保留。
    const allowedTitles = new Set(changes.filter(c => c.propertyName === 'Node.RootBone').map(c => c.nodeId));
    const normalize = nodes => nodes.map(n => allowedTitles.has(n.id) ? {...n,title:''} : n);
    same(normalize(after.nodes),normalize(graph.nodes),'动画图引脚或接线发生意外变化。');
    const verified = await python(source + `
out = []
names = {str(b) for b in pose.get_bone_names()}
for n in physics:
    name = root(n)
    if 'Dress' not in name:
        continue
    node = n.get_editor_property('node')
    capsules = node.get_editor_property('capsule_limits')
    drivers = [str(c.get_editor_property('driving_bone').get_editor_property('bone_name')) for c in capsules]
    if drivers != ['左足D','左ひざD','右足D','右ひざD']:
        raise RuntimeError('碰撞驱动骨回读不符：' + name)
    if len({c.get_editor_property('guid').export_text() for c in capsules}) != 4:
        raise RuntimeError('碰撞标识重复：' + name)
    for c, end_bone in zip(capsules,['左ひざD','左足首D','右ひざD','右足首D']):
        driver = str(c.get_editor_property('driving_bone').get_editor_property('bone_name'))
        start = pose.get_bone_pose(driver,u.AnimPoseSpaces.WORLD)
        end = pose.get_bone_pose(end_bone,u.AnimPoseSpaces.WORLD).translation
        expected = u.MathLibrary.inverse_transform_location(start,end)
        if (c.get_editor_property('offset_location')-expected*0.5).length() > 0.001:
            raise RuntimeError('碰撞中点回读不符：' + name)
        if abs(c.get_editor_property('length')+2*c.get_editor_property('radius')-expected.length()) > 0.001:
            raise RuntimeError('碰撞长度回读不符：' + name)
    out.append(dict(name=n.get_name(),root=name,settings=node.get_editor_property('physics_settings').export_text(),
                    excludes=[str(b.get_editor_property('bone_name')) for b in node.get_editor_property('exclude_bones')],
                    drivers=drivers,spheres=[c.export_text() for c in node.get_editor_property('spherical_limits')],
                    sphere_drivers=[str(c.get_editor_property('driving_bone').get_editor_property('bone_name')) for c in node.get_editor_property('spherical_limits')]))
emit('SKIRT_VERIFIED=',out)
`, 'SKIRT_VERIFIED=');
    for (const row of verified) {
      const original = state.plans.find(p => p.name === row.name);
      same(row.spheres.slice(0,2),original.spheres.slice(0,2),'髋部球体发生意外变化。');
      same(row.sphere_drivers,['腰キャンセル右','腰キャンセル左','左ひざD','右ひざD'],'髋部或膝部球体驱动骨不符。');
      same(row.settings,original.fields.find(field => field.property === 'Node.PhysicsSettings').value,
        '裙摆物理参数回读不符。');
      if (original.root === 'M_Dress' && row.root !== 'DressF_0_0') throw Error('前裙第零列根骨回读不符。');
      if (['左Dress','右Dress'].includes(row.root) && !row.excludes.includes(row.root[0]+'Dress_B_1'))
        throw Error('侧裙排除范围回读不符。');
    }
    const properties = await snapshot(allChanges);
    fs.writeFileSync(path.join(dir,'after.json'),JSON.stringify({graph:after,state:finalState,verified,properties,compiled:false},null,2));
    console.log(JSON.stringify({saved:true,compiled:false,skirtNodes:verified.length,backup:dir,
      capsules:state.plans[0].alignment,rollback:'node Tools/Editor/configure_yuno_skirt_physics.cjs --rollback "'+dir+'"'},null,2));
  } catch (error) {
    let rollback;
    try {
      await restore(localBefore,applied); rollback='已恢复';
      if (incremental) fs.writeFileSync(path.join(dir,'changes.json'),JSON.stringify(existingChanges,null,2));
    }
    catch (restoreError) {rollback=String(restoreError);}
    fs.writeFileSync(path.join(dir,'failure.json'),JSON.stringify({error:String(error),rollback},null,2));
    throw Error(String(error)+'\n恢复结果：'+rollback+'\n备份：'+dir);
  }
}

main().catch(error => {console.error(error.message); process.exitCode=1;});
