// 在项目根运行：node Tools/Editor/configure_yuno_repeat_jump.cjs
// 补齐落地后立即再次起跳的动画路径；不修改物理跳跃，不编译或启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, inspect, read, set, protectedHashes, project, asset} = require('./configure_yuno_jump_start.cjs');
const rule = 'Jump_End->Jump_Start';
const idleRule = 'Jump_End->Idle';
const marker = '连续起跳：落地后再次向上离地，立即重入起跳；眩晕时不放行。';
const add = (graphName, nodeClass, nodeParams = {}) => rpc('add_node', {
  assetPath: asset, graphName, nodeClass, nodeParams, deferCompile: true
});
const connect = (graphName, from, fromPin, to, toPin, replace = false) => rpc('connect_pins', {
  assetPath: asset, graphName, sourceNodeId: from, sourcePin: fromPin,
  targetNodeId: to, targetPin: toPin, breakExistingTarget: replace, deferCompile: true
});
const remove = (graphName, nodeId) => rpc('delete_node', {assetPath: asset, graphName, nodeId, deferCompile: true});

async function main() {
  const before = await inspect();
  const machine = await read('MainLocomotion');
  const idleBefore = await read(idleRule);
  if (machine.hasMore || idleBefore.hasMore) throw new Error('源图读取不完整。');
  const states = Object.fromEntries(machine.nodes.filter(n => n.class === 'AnimStateNode').map(n => [n.title, n.id]));
  if (!states.Jump_End || !states.Jump_Start) throw new Error('找不到起跳或落地状态。');
  const previous = machine.nodes.filter(n => n.class === 'AnimStateTransitionNode' &&
    n.pins.find(p => p.name === 'In')?.linkedTo?.some(p => p.nodeId === states.Jump_End) &&
    n.pins.find(p => p.name === 'Out')?.linkedTo?.some(p => p.nodeId === states.Jump_Start));
  if (previous.length) throw new Error('已经存在落地→起跳转换；为保留手动调整，本工具不覆盖，请检查现有规则。');
  const idleResult = idleBefore.nodes.find(n => n.class === 'AnimGraphNode_TransitionResult');
  const idleLink = idleResult?.pins.find(p => p.name === 'bCanEnterTransition')?.linkedTo;
  if (idleLink?.length !== 1) throw new Error('原落地→Idle 规则结构不符合预期。');
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-repeat-jump-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  const disk = path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
  for (const ext of ['.uasset', '.uexp', '.ubulk']) {
    if (fs.existsSync(disk + ext)) fs.copyFileSync(disk + ext, path.join(backup, path.basename(disk) + ext));
  }
  const hashes = protectedHashes();
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, machine, idleBefore, hashes}, null, 2));
  const idleNodes = [];
  let transition;
  try {
    // 使用状态机自身 Schema 自动生成转换，所有写入均延迟编译。
    // animation/add_transition 会直接编译，因此这里不用该入口。
    await connect('MainLocomotion', states.Jump_End, 'Out', states.Jump_Start, 'In');
    const fresh = await read(rule);
    transition = fresh.transition.transitionGuid;
    const result = fresh.nodes.find(n => n.class === 'AnimGraphNode_TransitionResult');
    if (!result) throw new Error('新转换没有条件输出节点。');
    await set('MainLocomotion', transition, 'CrossfadeDuration', 0.05);
    await set('MainLocomotion', transition, 'NodeComment', marker);
    const variable = name => add(rule, 'GetVar', {variableName: name});
    const call = fn => add(rule, 'CallFunction', {functionName: fn, targetClass: '/Script/Engine.KismetMathLibrary'});
    const falling = await variable('bIsFalling');
    const vertical = await variable('VerticalVelocity');
    const stunned = await variable('bIsStunned');
    const positive = await call('Greater_DoubleDouble');
    const notStunned = await call('Not_PreBool');
    const airborneUp = await call('BooleanAND');
    const allowed = await call('BooleanAND');
    await set(rule, positive.nodeId, 'B', 0);
    await connect(rule, vertical.nodeId, 'VerticalVelocity', positive.nodeId, 'A');
    await connect(rule, stunned.nodeId, 'bIsStunned', notStunned.nodeId, 'A');
    await connect(rule, falling.nodeId, 'bIsFalling', airborneUp.nodeId, 'A');
    await connect(rule, positive.nodeId, 'ReturnValue', airborneUp.nodeId, 'B');
    await connect(rule, airborneUp.nodeId, 'ReturnValue', allowed.nodeId, 'A');
    await connect(rule, notStunned.nodeId, 'ReturnValue', allowed.nodeId, 'B');
    await connect(rule, allowed.nodeId, 'ReturnValue', result.id, 'bCanEnterTransition');

    // 原 Idle 规则未检查是否离地；加门禁，避免它与再次起跳同时满足。
    const idleAdd = async (cls, params) => {
      const n = await add(idleRule, cls, params); idleNodes.push(n.nodeId); return n.nodeId;
    };
    const idleFalling = await idleAdd('GetVar', {variableName: 'bIsFalling'});
    const grounded = await idleAdd('CallFunction', {functionName: 'Not_PreBool', targetClass: '/Script/Engine.KismetMathLibrary'});
    const idleAllowed = await idleAdd('CallFunction', {functionName: 'BooleanAND', targetClass: '/Script/Engine.KismetMathLibrary'});
    await connect(idleRule, idleFalling, 'bIsFalling', grounded, 'A');
    await connect(idleRule, idleLink[0].nodeId, idleLink[0].pin, idleAllowed, 'A');
    await connect(idleRule, grounded, 'ReturnValue', idleAllowed, 'B');
    await connect(idleRule, idleAllowed, 'ReturnValue', idleResult.id, 'bCanEnterTransition', true);

    const after = await inspect();
    const afterRule = await read(rule);
    const idleAfter = await read(idleRule);
    const linked = (graph, nodeId, pin, source) => graph.nodes.find(n => n.id === nodeId)?.pins
      .find(p => p.name === pin)?.linkedTo?.some(p => p.nodeId === source);
    if (Math.abs(afterRule.transition.blendDuration - 0.05) > 1e-6 ||
        !linked(afterRule, result.id, 'bCanEnterTransition', allowed.nodeId) ||
        !linked(idleAfter, idleResult.id, 'bCanEnterTransition', idleAllowed) ||
        JSON.stringify(after) !== JSON.stringify(before) || JSON.stringify(protectedHashes()) !== JSON.stringify(hashes)) {
      throw new Error('新转换、地面门禁或保护配置回读失败。');
    }
    fs.writeFileSync(path.join(backup, 'after.json'), JSON.stringify({after, afterRule, idleAfter, compiled: false}, null, 2));
    console.log('已保存：Jump_End→Jump_Start，条件为离地且向上、非眩晕，混合 0.05 秒；Jump_End→Idle 增加地面门禁。\n备份：' + backup + '\n未编译；请手动编译保存 ABP_Final_Samurai，再验收连续原地起跳。');
  } catch (error) {
    const rollback = [];
    try {
      await connect(idleRule, idleLink[0].nodeId, idleLink[0].pin, idleResult.id, 'bCanEnterTransition', true);
      for (const node of idleNodes.reverse()) await remove(idleRule, node);
      if (transition) await remove('MainLocomotion', transition);
      rollback.push('已恢复本次接线并移除本次新增节点。');
    } catch (e) {rollback.push('恢复未完成：' + e);}
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), rollback}, null, 2));
    throw error;
  }
}

main().catch(error => {console.error(error.message); process.exitCode = 1;});
