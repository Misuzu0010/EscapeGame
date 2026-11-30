// 尤诺头发首轮修正：保留分支节点，划分求解范围，降低拖尾并对齐腿部碰撞。
// 默认仅读取；--apply 应用并备份；--rollback <备份目录> 恢复本工具改动。
// 所有图写入均延后编译，不启动 PIE，不修改裙子、动画序列或角色风力组件。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, read, asset, project} = require('./configure_yuno_jump_start.cjs');

// 保存备份和回读结果的项目目录。
const backupRoot = path.join(project, 'Saved/UE_MCP_Bridge');
// 本次只允许修改的八条头发链根骨。
const hairRoots = ['右HairTie_1', '左HairTie_1', '右Tail_1', '左Tail_1',
  '左Tail_B_1', '左Tail_A_1', '右Tail_A_1', '右Tail_B_1'];

async function python(code, marker) {
  const result = await rpc('execute_python', {code});
  const line = result.log_output?.find(item => item.output.startsWith(marker));
  if (!line || result.logErrorCount) throw Error(JSON.stringify(result));
  return JSON.parse(line.output.slice(marker.length));
}

const setup = `import unreal as u, json
BP = '${asset}'
HAIR = ${JSON.stringify(hairRoots)}
bp = u.load_asset(BP)
graph = u.BlueprintEditorLibrary.find_graph(bp, 'AnimGraph')
physics = [n for n in u.ObjectIterator(u.AnimGraphNode_KawaiiPhysics) if n.get_outer() == graph]
def root(n):
    return str(n.get_editor_property('node').get_editor_property('root_bone').get_editor_property('bone_name'))
def emit(marker, value):
    print(marker + json.dumps(value, ensure_ascii=False, separators=(',', ':')))
`;

async function inspect() {
  return python(setup + `
pose = bp.get_editor_property('target_skeleton').get_reference_pose()
names = {str(n) for n in pose.get_bone_names()}
plans = []
for n in physics:
    name = root(n)
    if name not in HAIR:
        continue
    node = n.get_editor_property('node')
    # 胶囊是骨点碰撞限制；无驱动骨项会被插件禁用，移除以免误导调校。
    capsules = [c.copy() for c in node.get_editor_property('capsule_limits')
                if str(c.get_editor_property('driving_bone').get_editor_property('bone_name')) in names]
    alignment = []
    for capsule in capsules:
        driving = str(capsule.get_editor_property('driving_bone').get_editor_property('bone_name'))
        if driving not in ['左足', '右足']:
            continue
        side = driving[0]
        start = pose.get_bone_pose(side + '足D', u.AnimPoseSpaces.WORLD)
        end = pose.get_bone_pose(side + 'ひざD', u.AnimPoseSpaces.WORLD).translation
        local_end = u.MathLibrary.inverse_transform_location(start, end)
        radius = float(capsule.get_editor_property('radius'))
        length = local_end.length()
        if length <= radius * 2:
            raise RuntimeError('股骨长度不足以放置胶囊：' + side)
        bone = capsule.get_editor_property('driving_bone')
        bone.set_editor_property('bone_name', side + '足D')
        capsule.set_editor_property('driving_bone', bone)
        capsule.set_editor_property('offset_location', local_end * 0.5)
        capsule.set_editor_property('offset_rotation', u.MathLibrary.make_rot_from_z(local_end))
        # Length 是球心间距，减去两端半径，使总外长约等于髋到膝的距离。
        capsule.set_editor_property('length', length - radius * 2)
        alignment.append(dict(bone=side + '足D', thigh_length_cm=length,
                              capsule_segment_cm=length - radius * 2,
                              radius_cm=radius, total_length_cm=length))
    excludes = []
    if name in ['左Tail_1', '右Tail_1']:
        excludes = [name[0] + 'Tail_A_1', name[0] + 'Tail_B_1']
    plans.append(dict(name=n.get_name(), root=name,
                      capsules='(' + ','.join(c.export_text() for c in capsules) + ')',
                      excludes=('(' + ','.join('(BoneName="' + b + '")' for b in excludes) + ')') if excludes else None,
                      alignment=alignment))
emit('HAIR_STATE=', dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),
     dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],
     plan=plans, protected={n.get_name():n.get_editor_property('node').export_text()
                           for n in physics if root(n) not in HAIR}))
`, 'HAIR_STATE=');
}

const base = {assetPath: asset, graphName: 'AnimGraph'};
const pin = (node, name) => node.pins.find(item => item.name === name);
const get = (nodeId, propertyName) => rpc('read_node_property', {...base, nodeId, propertyName});
const set = (nodeId, propertyName, value) => rpc('set_node_property', {
  ...base, nodeId, propertyName, value: String(value), deferCompile: true,
});
const connect = (sourceNodeId, sourcePin, targetNodeId, targetPin) => rpc('connect_pins', {
  ...base, sourceNodeId, sourcePin, targetNodeId, targetPin,
  breakExistingTarget: true, deferCompile: true,
});

function safeState(state) {
  if (state.pie) throw Error('PIE 正在运行，未写入。');
  if (state.dirty.some(name => name === asset)) throw Error('目标蓝图有未保存修改，未写入。');
  if (state.plan.length !== 8 || new Set(state.plan.map(row => row.root)).size !== 8)
    throw Error('头发节点数量或根骨不符合预期。');
}

function same(actual, expected, message) {
  if (JSON.stringify(actual) !== JSON.stringify(expected)) throw Error(message);
}

async function restore(before, applied) {
  // 仅逆向恢复已涉及的属性与一根连线，不覆盖其他资产或整个内存蓝图。
  const errors = [];
  for (const change of [...applied].reverse()) {
    try {await set(change.nodeId, change.propertyName, change.before);}
    catch (error) {errors.push(String(error));}
  }
  try {
    const wire = before.gravityWire;
    await connect(wire.nodeId, wire.pin, before.gravityTarget, 'B');
  } catch (error) {errors.push(String(error));}
  if (errors.length) throw Error('部分恢复失败：' + errors.join('\n'));
  const restored = await read('AnimGraph');
  same(restored.nodes, before.graph.nodes, '恢复后图结构与原始备份不同。');
}

async function main() {
  const state = await inspect();
  safeState(state);
  if (process.argv[2] === '--rollback') {
    const dir = path.resolve(process.argv[3] || '');
    if (!dir.startsWith(backupRoot + path.sep)) throw Error('恢复目录必须位于本项目备份目录中。');
    const before = JSON.parse(fs.readFileSync(path.join(dir, 'before.json'), 'utf8'));
    const changes = JSON.parse(fs.readFileSync(path.join(dir, 'changes.json'), 'utf8'));
    const afterFile = path.join(dir, 'after.json');
    if (fs.existsSync(afterFile)) {
      const after = JSON.parse(fs.readFileSync(afterFile, 'utf8'));
      const current = await read('AnimGraph');
      same(current.nodes, after.graph.nodes, '蓝图接线或引脚在修正后又有修改，停止自动恢复以保留后续工作。');
      same(state.protected, after.state.protected, '裙子配置在修正后又有修改，停止自动恢复。');
      same(state.plan.map(item => item.capsules), after.state.plan.map(item => item.capsules),
        '头发碰撞在修正后又有修改，停止自动恢复。');
    }
    await restore(before, changes);
    console.log('已恢复头发配置；未编译蓝图。');
    return;
  }
  if (process.argv[2] !== '--apply') {
    console.log(JSON.stringify(state, null, 2));
    return;
  }
  const graph = await read('AnimGraph');
  if (graph.hasMore) throw Error('图读取不完整。');
  const nodes = new Map(hairRoots.map(root => [root, graph.nodes.find(n =>
    n.class === 'AnimGraphNode_KawaiiPhysics' && n.title.endsWith('Root: ' + root))]));
  if ([...nodes.values()].some(n => !n)) throw Error('缺少头发图节点。');
  const wind = graph.nodes.find(n => n.title === 'Get KawaiiWind');
  const hair = [...nodes.values()];
  const gravityTarget = pin(hair[0], 'Gravity')?.linkedTo?.[0]?.nodeId;
  const gravity = graph.nodes.find(n => n.id === gravityTarget);
  if (!wind || !gravity || hair.some(n => pin(n, 'Gravity')?.linkedTo?.[0]?.nodeId !== gravityTarget))
    throw Error('头发重力接线不符合预期。');
  const gravityWire = pin(gravity, 'B')?.linkedTo?.[0];
  if (!gravityWire || pin(gravity, 'B').linkedTo.length !== 1) throw Error('缺少原受力接线。');
  const changes = [];
  for (const plan of state.plan) {
    const node = nodes.get(plan.root);
    const fields = [
      ['Node.CapsuleLimits', plan.capsules], // 修正该头发节点独立保存的身体碰撞。
      ['PhysicsSettings_WorldDampingLocation', '0.800000'], // 提高移动跟随。
      ['PhysicsSettings_WorldDampingRotation', '0.850000'], // 提高转向跟随。
    ];
    if (plan.excludes) fields.unshift(['Node.ExcludeBones', plan.excludes]);
    for (const [propertyName, value] of fields) {
      const previous = await get(node.id, propertyName);
      const previousText = previous.value ?? previous.defaultValue;
      if (typeof previousText !== 'string') throw Error('属性快照缺少文本值：' + propertyName);
      changes.push({nodeId: node.id, propertyName,
        before: previousText === '' && propertyName.startsWith('Node.') ? '()' : previousText, value});
    }
  }
  const dir = path.join(backupRoot, 'yuno-hair-' + Date.now());
  fs.mkdirSync(dir, {recursive: true});
  const disk = path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
  for (const ext of ['.uasset', '.uexp', '.ubulk']) {
    if (fs.existsSync(disk + ext)) fs.copyFileSync(disk + ext, path.join(dir, path.basename(disk) + ext));
  }
  const before = {graph, state, gravityTarget, gravityWire};
  fs.writeFileSync(path.join(dir, 'before.json'), JSON.stringify(before, null, 2));
  fs.writeFileSync(path.join(dir, 'changes.json'), JSON.stringify(changes, null, 2));
  const applied = [];
  try {
    // 依次写入，遇到失败时按记录恢复；不触发手动编译。
    for (const change of changes) {
      applied.push(change);
      await set(change.nodeId, change.propertyName, change.value);
    }
    // 保留组件的环境风，绕过未与步态同步的正弦附加力。
    await connect(wind.id, 'KawaiiWind', gravityTarget, 'B');
    const after = await read('AnimGraph');
    const finalState = await inspect();
    same(finalState.protected, state.protected, '非头发物理配置发生变化。');
    const allowed = new Set([...hair.map(n => n.id), wind.id, gravityTarget, gravityWire.nodeId]);
    for (const old of graph.nodes) {
      const current = after.nodes.find(n => n.id === old.id);
      if (!current) throw Error('节点意外丢失。');
      if (!allowed.has(old.id)) same(current, old, '非目标图节点发生变化：' + old.title);
    }
    same(after.nodes.map(n => n.id), graph.nodes.map(n => n.id), '图节点集合发生变化。');
    for (const change of changes) {
      const actual = await get(change.nodeId, change.propertyName);
      // 结构体数组会规范化文本，验证交给下方 Python 的逐字段读取。
      if (!change.propertyName.startsWith('Node.'))
        if (Math.abs(Number(actual.value ?? actual.defaultValue) - Number(change.value)) > 1e-6) throw Error('引脚回读不符。');
    }
    same(pin(after.nodes.find(n => n.id === gravityTarget), 'B').linkedTo,
      [{nodeId: wind.id, pin: 'KawaiiWind'}], '环境风接线回读不符。');
    const properties = await python(setup + `
out = []
for n in physics:
    name = root(n)
    if name not in HAIR:
        continue
    node = n.get_editor_property('node')
    excludes = [str(b.get_editor_property('bone_name')) for b in node.get_editor_property('exclude_bones')]
    expected = [name[0] + 'Tail_A_1', name[0] + 'Tail_B_1'] if name in ['左Tail_1','右Tail_1'] else []
    if excludes != expected:
        raise RuntimeError('排除范围回读不符：' + name)
    capsules = node.get_editor_property('capsule_limits')
    drivers = [str(c.get_editor_property('driving_bone').get_editor_property('bone_name')) for c in capsules]
    if len(capsules) != 9 or 'None' in drivers or '左足' in drivers or '右足' in drivers:
        raise RuntimeError('头发碰撞回读不符：' + name)
    if drivers[:2] != ['左足D','右足D']:
        raise RuntimeError('头发大腿碰撞驱动骨不符：' + name)
    out.append(dict(root=name, excludes=excludes, drivers=drivers,
                    thighs=[c.export_text() for c in capsules[:2]]))
emit('HAIR_VERIFIED=', out)
`, 'HAIR_VERIFIED=');
    fs.writeFileSync(path.join(dir, 'after.json'), JSON.stringify({graph: after, state: finalState, properties, compiled: false}, null, 2));
    console.log(JSON.stringify({saved: true, compiled: false, hairNodes: properties.length, backup: dir,
      alignment: state.plan[0].alignment, rollback: 'node Tools/Editor/configure_yuno_hair_physics.cjs --rollback "' + dir + '"'}, null, 2));
  } catch (error) {
    let rollback = '未尝试';
    try {await restore(before, applied); rollback = '已恢复';}
    catch (restoreError) {rollback = String(restoreError);}
    fs.writeFileSync(path.join(dir, 'failure.json'), JSON.stringify({error: String(error), rollback}, null, 2));
    throw Error(String(error) + '\n恢复结果：' + rollback + '\n备份：' + dir);
  }
}

main().catch(error => {console.error(error.message); process.exitCode = 1;});
