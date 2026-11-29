// 项目根运行：node Tools/Editor/configure_yuno_soft_sprint_stop.cjs [混合秒数=0.25] [停步前速度阈值=425]
// --preflight 只读；正式执行先备份，只装配 AnimBP，不编译、不启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, read, set, protectedHashes, project, asset} = require('./configure_yuno_jump_start.cjs');
const machineName = 'MainLocomotion';
const ruleName = 'Run_Loop->Idle';
const marker = '冲刺柔和停步：跳过完整急刹，使用惯性混合回 Idle。';

const connect = (graphName, from, fromPin, to, toPin, replace = false) => rpc('connect_pins', {
  assetPath: asset, graphName, sourceNodeId: from, sourcePin: fromPin,
  targetNodeId: to, targetPin: toPin, breakExistingTarget: replace, deferCompile: true
});
const remove = (graphName, nodeId) => rpc('delete_node', {
  assetPath: asset, graphName, nodeId, deferCompile: true
});

async function python(code) {
  const result = await rpc('execute_python', {code});
  if (result.logErrorCount) throw new Error(JSON.stringify(result.log_output));
  const line = result.log_output.map(x => x.output).join('\n').split(/\r?\n/)
    .find(x => x.startsWith('SOFT_STOP='));
  if (!line) throw new Error('缺少停步配置回读。');
  return JSON.parse(line.slice('SOFT_STOP='.length));
}

async function preflight() {
  return python(`import unreal,json
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
    raise RuntimeError('请先停止 PIE。')
if '${asset}' in [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]:
    raise RuntimeError('目标 AnimBP 有未保存修改，请先手动保存。')
bp=unreal.load_asset('${asset}')
unreal.get_default_object(bp.generated_class()).get_editor_property('StopGroundSpeed')
print('SOFT_STOP='+json.dumps(dict(ready=True)))`);
}

const property = (nodeId,propertyName) => rpc('read_node_property', {
  assetPath:asset,graphName:machineName,nodeId,propertyName
});

async function main() {
  const args = process.argv.slice(2).filter(x => x !== '--preflight');
  const blend = Number(args[0] ?? 0.25);
  // 当前行走层为 300、冲刺层为 550；阈值只选择动画路径，不改变实际移动速度。
  const speed = Number(args[1] ?? 425);
  if (!Number.isFinite(blend) || blend <= 0 || blend > 1 || !Number.isFinite(speed) || speed <= 0) {
    throw new Error('混合秒数应在 (0,1]，速度阈值应大于零。');
  }
  const before = await preflight();
  const machine = await read(machineName);
  const anim = await read('AnimGraph');
  const endBefore = await read('Run_Loop->Run_End');
  const idleBefore = await read('Run_End->Idle');
  if ([machine, anim, endBefore, idleBefore].some(g => g.hasMore)) throw new Error('图读取不完整。');
  const states = Object.fromEntries(machine.nodes.filter(n => n.class === 'AnimStateNode').map(n => [n.title,n.id]));
  if (!states.Run_Loop || !states.Idle) throw new Error('缺少 Run_Loop 或 Idle。');
  const previous = machine.nodes.filter(n => n.class === 'AnimStateTransitionNode' &&
    n.pins.find(p => p.name === 'In')?.linkedTo?.some(p => p.nodeId === states.Run_Loop) &&
    n.pins.find(p => p.name === 'Out')?.linkedTo?.some(p => p.nodeId === states.Idle));
  const machines = anim.nodes.filter(n => n.class === 'AnimGraphNode_StateMachine' && n.title.startsWith(machineName));
  if (machines.length !== 1) throw new Error('移动状态机节点数量不符。');
  const source = machines[0];
  const sourceLinks = source.pins.find(p => p.name === 'Pose')?.linkedTo;
  if (sourceLinks?.length !== 1) throw new Error('移动状态机输出接线不符合预期。');
  const original = sourceLinks[0];
  const destination = anim.nodes.find(n => n.id === original.nodeId);
  const inertial = anim.nodes.filter(n => n.class === 'AnimGraphNode_Inertialization');
  console.log(JSON.stringify({blend, speed, existing: previous.length, inertialNodes: inertial.length},null,2));
  if (process.argv.includes('--preflight')) return;
  if (previous.length || inertial.length) throw new Error('已有直接停步转换或惯性节点，请检查并保留手动配置，不重复装配。');
  if (destination?.class !== 'AnimGraphNode_Slot' || original.pin !== 'Source') {
    throw new Error('状态机未直接连接到 Slot，请重新核查图结构。');
  }
  const oldPriority = Number((await property(endBefore.transition.transitionGuid,'PriorityOrder')).value);
  if (!Number.isInteger(oldPriority)) throw new Error('没有读到原停步转换优先级。');
  const backup = path.join(project,'Saved/UE_MCP_Bridge','yuno-soft-sprint-stop-'+Date.now());
  fs.mkdirSync(backup,{recursive:true});
  const disk = path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
  for (const ext of ['.uasset','.uexp','.ubulk']) {
    if (fs.existsSync(disk+ext)) fs.copyFileSync(disk+ext,path.join(backup,path.basename(disk)+ext));
  }
  const hashes = protectedHashes();
  fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify({before,machine,anim,endBefore,idleBefore,hashes,blend,speed},null,2));
  const added = [];
  let transition;
  const add = async (graphName,nodeClass,nodeParams={},posX=0,posY=0) => {
    const result = await rpc('add_node',{assetPath:asset,graphName,nodeClass,nodeParams,posX,posY,deferCompile:true});
    if (!result.nodeId) throw new Error('新增节点没有返回 ID。');
    added.push([graphName,result.nodeId]);
    return result.nodeId;
  };
  try {
    const smoothing = await add('AnimGraph','AnimGraphNode_Inertialization',{},source.posX,source.posY-200);
    await set('AnimGraph',smoothing,'NodeComment',marker);
    await connect('AnimGraph',source.id,'Pose',smoothing,'Source');
    await connect('AnimGraph',smoothing,'Pose',original.nodeId,original.pin,true);
    // 状态机 Schema 创建转换，所有写入均延迟编译。
    // 不使用会主动编译的 animation/add_transition。
    await connect(machineName,states.Run_Loop,'Out',states.Idle,'In');
    const fresh = await read(ruleName);
    transition = fresh.transition?.transitionGuid;
    const result = fresh.nodes.find(n => n.class === 'AnimGraphNode_TransitionResult');
    if (!transition || !result) throw new Error('直接停步转换创建不完整。');
    await set(machineName,transition,'CrossfadeDuration',blend);
    await set(machineName,transition,'LogicType','TLT_Inertialization');
    await set(machineName,transition,'BlendMode','Linear');
    // 高于原 Run_End 路径，只有本条满足的冲刺停步走直达；原普通停步规则完全保留。
    await set(machineName,transition,'PriorityOrder',oldPriority-1);
    await set(machineName,transition,'NodeComment',marker);
    const variable = (name,y) => add(ruleName,'GetVar',{variableName:name},-1000,y);
    const call = (name,x,y) => add(ruleName,'CallFunction',{functionName:name,targetClass:'/Script/Engine.KismetMathLibrary'},x,y);
    const stopSpeed = await variable('StopGroundSpeed',0);
    const moving = await variable('bShouldMove',140);
    const falling = await variable('bIsFalling',280);
    const stunned = await variable('bIsStunned',420);
    const fast = await call('Greater_DoubleDouble',-750,0);
    const stopped = await call('Not_PreBool',-750,140);
    const grounded = await call('Not_PreBool',-750,280);
    const clear = await call('Not_PreBool',-750,420);
    const fastStop = await call('BooleanAND',-500,80);
    const ready = await call('BooleanAND',-500,340);
    const allowed = await call('BooleanAND',-250,200);
    await set(ruleName,fast,'B',speed);
    await set(ruleName,fast,'NodeComment','冲刺停步速度分界，可在 B 中微调；当前走路300、跑步550。');
    for (const args of [
      [stopSpeed,'StopGroundSpeed',fast,'A'],[moving,'bShouldMove',stopped,'A'],
      [falling,'bIsFalling',grounded,'A'],[stunned,'bIsStunned',clear,'A'],
      [fast,'ReturnValue',fastStop,'A'],[stopped,'ReturnValue',fastStop,'B'],
      [grounded,'ReturnValue',ready,'A'],[clear,'ReturnValue',ready,'B'],
      [fastStop,'ReturnValue',allowed,'A'],[ready,'ReturnValue',allowed,'B'],
      [allowed,'ReturnValue',result.id,'bCanEnterTransition']
    ]) await connect(ruleName,...args);

    const afterRule = await read(ruleName);
    const afterAnim = await read('AnimGraph');
    const endAfter = await read('Run_Loop->Run_End');
    const idleAfter = await read('Run_End->Idle');
    const verify = (graph,nodeId,pin,from,fromPin) => {
      const links=graph.nodes.find(n=>n.id===nodeId)?.pins.find(p=>p.name===pin)?.linkedTo;
      if (links?.length!==1 || links[0].nodeId!==from || links[0].pin!==fromPin) throw new Error('接线回读失败：'+pin);
    };
    verify(afterAnim,smoothing,'Source',source.id,'Pose');
    verify(afterAnim,original.nodeId,original.pin,smoothing,'Pose');
    verify(afterRule,result.id,'bCanEnterTransition',allowed,'ReturnValue');
    for (const [to,pin,from,fromPin] of [
      [fast,'A',stopSpeed,'StopGroundSpeed'],[stopped,'A',moving,'bShouldMove'],
      [grounded,'A',falling,'bIsFalling'],[clear,'A',stunned,'bIsStunned'],
      [fastStop,'A',fast,'ReturnValue'],[fastStop,'B',stopped,'ReturnValue'],
      [ready,'A',grounded,'ReturnValue'],[ready,'B',clear,'ReturnValue'],
      [allowed,'A',fastStop,'ReturnValue'],[allowed,'B',ready,'ReturnValue']
    ]) verify(afterRule,to,pin,from,fromPin);
    const properties = {
      logic:(await property(transition,'LogicType')).value,
      blend:Number((await property(transition,'CrossfadeDuration')).value),
      priority:Number((await property(transition,'PriorityOrder')).value)
    };
    if (!properties.logic.toUpperCase().includes('INERTIALIZATION') || Math.abs(properties.blend-blend)>1e-6 ||
        properties.priority!==oldPriority-1 ||
        Math.abs(Number(afterRule.nodes.find(n=>n.id===fast).pins.find(p=>p.name==='B').defaultValue)-speed)>1e-5 ||
        JSON.stringify(endAfter)!==JSON.stringify(endBefore) || JSON.stringify(idleAfter)!==JSON.stringify(idleBefore) ||
        JSON.stringify(protectedHashes())!==JSON.stringify(hashes)) throw new Error('配置或保护内容回读不符。');
    fs.writeFileSync(path.join(backup,'after.json'),JSON.stringify({afterRule,afterAnim,properties,endAfter,idleAfter,compiled:false},null,2));
    console.log('已保存：冲刺停步直接惯性混合回 Idle，时长 '+blend+' 秒，速度分界 '+speed+'。\n备份：'+backup+'\n请手动编译保存 ABP_Final_Samurai 后实测；工具未编译、未启动 PIE。');
  } catch(error) {
    const rollback=[];
    // 只恢复原输出接线并删除本工具创建的节点，不覆盖整个用户资产。
    try {
      await connect('AnimGraph',source.id,'Pose',original.nodeId,original.pin,true);
      if (!transition) {
        const current=await read(machineName);
        transition=current.nodes.find(n=>n.class==='AnimStateTransitionNode' &&
          n.pins.find(p=>p.name==='In')?.linkedTo?.some(p=>p.nodeId===states.Run_Loop) &&
          n.pins.find(p=>p.name==='Out')?.linkedTo?.some(p=>p.nodeId===states.Idle))?.id;
      }
      if (transition) await remove(machineName,transition);
      // 删除转换时其条件图也被移除，只需另行移除 AnimGraph 的惯性节点。
      for (const [graph,node] of added.filter(([g])=>g==='AnimGraph').reverse()) await remove(graph,node);
      rollback.push('已恢复原输出接线并移除本次新增转换及惯性节点。');
    } catch(e) {rollback.push('恢复未完成：'+e);}
    fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),rollback},null,2));
    throw error;
  }
}

if (require.main === module) main().catch(error=>{console.error(error.message);process.exitCode=1;});
