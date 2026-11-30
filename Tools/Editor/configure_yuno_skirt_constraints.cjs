// 前裙防交错修正：五列统一求解，补横向/斜向距离约束；不编译 UE、不启动 PIE。
// 默认预检；--apply 应用；--rollback <备份目录> 撤回本工具的修改。
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {rpc, read, asset, project} = require('./configure_yuno_jump_start.cjs');
// 目标动画图的桥接参数。
const base = {assetPath: asset, graphName: 'AnimGraph'};
// 限定恢复点的存放目录。
const backupRoot = path.join(project, 'Saved/UE_MCP_Bridge');

async function inspect() {
  const result = await rpc('execute_python', {code: `import unreal as u,json
bp=u.load_asset('${asset}')
g=u.BlueprintEditorLibrary.find_graph(bp,'AnimGraph')
nodes=[n for n in u.ObjectIterator(u.AnimGraphNode_KawaiiPhysics) if n.get_outer()==g]
state=[]
plan=None
pose=bp.get_editor_property('target_skeleton').get_reference_pose()
names=set(str(b) for b in pose.get_bone_names())
for n in nodes:
    p=n.get_editor_property('node')
    root=str(p.get_editor_property('root_bone').get_editor_property('bone_name'))
    entry=dict(name=n.get_name(),root=root,text=p.export_text())
    if root in ['DressF_0_'+str(c) for c in range(1,5)]:
        disabled=p.copy()
        multiplier=disabled.get_editor_property('alpha_scale_bias')
        multiplier.set_editor_property('scale',0.0)
        multiplier.set_editor_property('bias',0.0)
        disabled.set_editor_property('alpha_scale_bias',multiplier)
        entry['disabledText']=disabled.export_text()
        entry['disableValue']=multiplier.export_text()
    state.append(entry)
    if root!='DressF_0_0': continue
    if p.get_editor_property('additional_root_bones') or p.get_editor_property('bone_constraints') or p.get_editor_property('bone_constraints_data_asset'):
        # 已应用时只返回状态，由 JS 的恢复路径处理。
        continue
    roots=[]
    for col in range(1,5):
        setting=u.KawaiiPhysicsRootBoneSetting()
        bone=setting.get_editor_property('root_bone')
        bone.set_editor_property('bone_name','DressF_0_'+str(col))
        setting.set_editor_property('root_bone',bone)
        roots.append(setting)
    constraints=[]
    pairs=[]
    # 第零行是固定根，不参与插件等质量的 XPBD 投影。
    for col in range(4):
        for row in range(1,9):
            pairs.append(('DressF_'+str(row)+'_'+str(col),'DressF_'+str(row)+'_'+str(col+1)))
        for row in range(1,8):
            pairs.append(('DressF_'+str(row)+'_'+str(col),'DressF_'+str(row+1)+'_'+str(col+1)))
            pairs.append(('DressF_'+str(row+1)+'_'+str(col),'DressF_'+str(row)+'_'+str(col+1)))
    for a,b in pairs:
        if a not in names or b not in names: raise RuntimeError('缺少骨骼：'+a+' / '+b)
        distance=(pose.get_bone_pose(a,u.AnimPoseSpaces.WORLD).translation-pose.get_bone_pose(b,u.AnimPoseSpaces.WORLD).translation).length()
        if distance<0.01: raise RuntimeError('约束端点距离异常')
        constraint=u.ModifyBoneConstraint()
        for field,name in [('bone1',a),('bone2',b)]:
            bone=constraint.get_editor_property(field)
            bone.set_editor_property('bone_name',name)
            constraint.set_editor_property(field,bone)
        constraints.append(constraint)
    expected=p.copy()
    expected.set_editor_property('additional_root_bones',roots)
    expected.set_editor_property('bone_constraints',constraints)
    expected.set_editor_property('bone_constraint_iteration_count_after_collision',4)
    plan=dict(expected=expected.export_text(),pairs=pairs,fields=[
        dict(propertyName='Node.AdditionalRootBones',value='('+','.join(v.export_text() for v in roots)+')'),
        dict(propertyName='Node.BoneConstraints',value='('+','.join(v.export_text() for v in constraints)+')'),
        dict(propertyName='Node.BoneConstraintIterationCountAfterCollision',value='4')])
print('CONSTRAINT_STATE='+json.dumps(dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],nodes=state,plan=plan),ensure_ascii=False))`});
  if (result.logErrorCount) throw Error(JSON.stringify(result));
  const output = result.log_output?.find(x => x.output.startsWith('CONSTRAINT_STATE='));
  if (!output) throw Error('缺少资源状态。');
  return JSON.parse(output.output.slice('CONSTRAINT_STATE='.length));
}

const get = (nodeId, propertyName) => rpc('read_node_property', {...base, nodeId, propertyName});
const set = change => rpc('set_node_property', {...base, nodeId: change.nodeId,
  propertyName: change.propertyName, value: change.value, deferCompile: true});
const byRoot = (graph, root) => {
  const matches = graph.nodes.filter(n => n.class === 'AnimGraphNode_KawaiiPhysics' && n.title.endsWith('Root: '+root));
  assert.equal(matches.length, 1, '根节点不唯一：'+root);
  return matches[0];
};

// 排序后比较，忽略桥接返回数组顺序，仍保护每个节点和引脚。
function normalized(nodes) {
  return nodes.map(n => ({...n, pins:n.pins.map(p=>({...p,
    linkedTo:[...p.linkedTo].sort((a,b)=>JSON.stringify(a).localeCompare(JSON.stringify(b)))
  }))})).sort((a,b)=>a.id.localeCompare(b.id));
}

async function verify(before, expected, graphNodes) {
  const state = await inspect();
  const graph = await read('AnimGraph');
  assert.deepEqual(normalized(graph.nodes), graphNodes, '动画图出现计划外差异。');
  for (const old of before.nodes) {
    const current=state.nodes.find(n=>n.name===old.name);
    assert.equal(current?.text, expected[old.name] || old.text,
      '节点出现计划外差异：'+old.root);
  }
  assert.equal(state.nodes.length,before.nodes.length);
  return {state,graph};
}

async function main() {
  const state = await inspect();
  if (state.pie || state.dirty.includes(asset)) throw Error('PIE 正在运行或目标资源未保存，未写入。');
  const graph = await read('AnimGraph');
  assert.equal(graph.hasMore,false,'动画图读取不完整。');
  if (process.argv[2]==='--rollback') {
    const dir=path.resolve(process.argv[3] || '');
    if (!dir.startsWith(backupRoot+path.sep)) throw Error('恢复目录超出项目备份范围。');
    const before=JSON.parse(fs.readFileSync(path.join(dir,'before.json'),'utf8'));
    const after=JSON.parse(fs.readFileSync(path.join(dir,'after.json'),'utf8'));
    assert.deepEqual(state.nodes,after.state.nodes,'物理节点已有后续修改，停止自动恢复。');
    assert.deepEqual(normalized(graph.nodes),normalized(after.graph.nodes),'动画图已有后续修改，停止自动恢复。');
    for (const field of [...before.changes].reverse()) await set({...field,value:field.before});
    await verify(before.state,{},normalized(before.graph.nodes));
    console.log('已恢复；未编译 UE。');
    return;
  }
  if (!state.plan) throw Error('前裙已有约束或额外根，需重新核对，未覆盖。');
  const front=byRoot(graph,'DressF_0_0');
  const next=byRoot(graph,'右Dress_B_1');
  const oldInput=next.pins.find(p=>p.name==='ComponentPose').linkedTo;
  assert.equal(oldInput.length,1);
  assert.equal(oldInput[0].nodeId,byRoot(graph,'DressF_0_4').id,'前裙连接顺序已改变。');
  // 五列合并前必须具有相同的手感、力、曲线和空间设置；仅允许半径已有差异。
  const mergeSettings = text => text.replace(/^\(RootBone=\(BoneName="[^"]*"\),/, '(')
    .replace(/PhysicsSettings=\(([^)]+)\)/, (_,settings)=>'PhysicsSettings=('+settings.replace(/Radius=[\d.]+,/, 'Radius=IGNORED,')+')')
    .replace(/Guid=[A-F0-9]+/g,'Guid=IGNORED');
  const baseline=state.nodes.find(n=>n.root==='DressF_0_0');
  for (let col=1;col<5;col++) {
    assert.equal(mergeSettings(state.nodes.find(n=>n.root==='DressF_0_'+col).text),mergeSettings(baseline.text),
      '前裙各列手感参数已不同，不能直接合并。');
  }
  const fields=state.plan.fields.map(f=>({...f,nodeId:front.id}));
  const expectedNodes={[baseline.name]:state.plan.expected};
  // 用各旧节点自己的 Alpha 乘数停用求解，不改共享 PhysicsAlpha，也不依赖连线接口。
  for (let col=1;col<5;col++) {
    const root='DressF_0_'+col;
    const entry=state.nodes.find(n=>n.root===root);
    fields.push({nodeId:byRoot(graph,root).id,propertyName:'Node.AlphaScaleBias',value:entry.disableValue});
    expectedNodes[entry.name]=entry.disabledText;
  }
  const changes=[];
  for (const field of fields) {
    const old=await get(field.nodeId,field.propertyName);
    assert.equal(typeof old.value,'string','缺少属性回读');
    changes.push({...field,before:old.value || '()'});
  }
  const expected=normalized(graph.nodes);
  if (process.argv[2]!=='--apply') {
    console.log(JSON.stringify({constraints:state.plan.pairs.length,additionalRoots:4,iterations:4,
      radiusChange:'DressF 第1列：1cm → 共用3cm',modifiedProperties:changes.map(c=>c.propertyName),pie:state.pie,dirty:state.dirty}));
    return;
  }
  const dir=path.join(backupRoot,'yuno-skirt-constraints-'+Date.now());
  fs.mkdirSync(dir,{recursive:true});
  for (const ext of ['.uasset','.uexp','.ubulk']) {
    const disk=path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai'+ext);
    if (fs.existsSync(disk)) fs.copyFileSync(disk,path.join(dir,path.basename(disk)));
  }
  const before={state,graph,changes};
  fs.writeFileSync(path.join(dir,'before.json'),JSON.stringify(before,null,2));
  const attempted=[];
  try {
    for (const field of changes) {attempted.push(field); await set(field);}
    const after=await verify(state,expectedNodes,expected);
    fs.writeFileSync(path.join(dir,'after.json'),JSON.stringify(after,null,2));
    console.log(JSON.stringify({saved:true,backup:dir,constraints:88,activeFrontSolvers:1,compiled:false}));
  } catch (error) {
    fs.writeFileSync(path.join(dir,'failure.txt'),String(error));
    for (const field of attempted.reverse()) await set({...field,value:field.before});
    await verify(state,{},normalized(graph.nodes));
    throw error;
  }
}
main().catch(error=>{console.error(error);process.exitCode=1;});
