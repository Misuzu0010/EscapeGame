// 项目根运行：node Tools/Editor/fix_yuno_jump_land_handoff.cjs
// 恢复方向落地输出并使三个出口互斥；备份、回读和局部回退，不编译、不操作 PIE。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {rpc, read, set, project, asset} = require('./configure_yuno_jump_start.cjs');
const marker = '方向落地接跑修复 2026-11-12';
const exits = ['Jump_End->Run_Loop', 'Jump_End->Run_End', 'Jump_End->Idle'];
const property = (graphName, nodeId, propertyName) => rpc('read_node_property', {assetPath: asset, graphName, nodeId, propertyName});
const connect = (graphName, sourceNodeId, sourcePin, targetNodeId, targetPin) => rpc('connect_pins', {
  assetPath: asset, graphName, sourceNodeId, sourcePin, targetNodeId, targetPin,
  breakExistingTarget: true, deferCompile: true
});
const pin = (node, name) => node.pins.find(p => p.name === name);
function hashes() {
  const root = path.join(project, 'Content/ThirdPerson/AnimationAsset'), result = {};
  for (const row of fs.readdirSync(root, {recursive: true, withFileTypes: true})) {
    if (!row.isFile()) continue;
    const file = path.join(row.parentPath, row.name), relative = path.relative(root, file);
    if (relative === 'ABP_Final_Samurai.uasset') continue;
    result[relative] = crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
  }
  return result;
}
async function inspect() {
  const result = await rpc('execute_python', {code: `import unreal as u,json
bp=u.load_asset('${asset}')
g=u.BlueprintEditorLibrary.find_graph(bp,'Jump_End')
print('JUMP_LAND='+json.dumps(dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],players=[dict(kind=n.get_class().get_name(),path=n.get_path_name()) for cls in [u.AnimGraphNode_SequencePlayer,u.AnimGraphNode_BlendSpacePlayer] for n in u.ObjectIterator(cls) if n.get_outer()==g])))`});
  if (result.logErrorCount) throw Error(JSON.stringify(result));
  const line = result.log_output.map(x => x.output).find(x => x.startsWith('JUMP_LAND='));
  if (!line) throw Error('缺少编辑器回读。');
  return JSON.parse(line.slice('JUMP_LAND='.length));
}
async function main() {
  const before = await inspect();
  if (before.pie || before.dirty.includes(asset)) throw Error('请先停止 PIE 并保存目标 AnimBP。');
  const graphs = {};
  for (const name of ['Jump_Start', 'Jump_End', 'Jump_Loop->Jump_End', 'Jump_End->Jump_Start', ...exits]) {
    graphs[name] = await read(name);
    if (graphs[name].hasMore) throw Error('图读取不完整：' + name);
  }
  if (graphs.Jump_End.nodes.some(n => n.comment === marker)) {
    console.log('落地输出修复已执行，继续检查初始化保护。');
    return;
  }
  const land = graphs.Jump_End;
  const player = land.nodes.find(n => n.class === 'AnimGraphNode_BlendSpacePlayer');
  const output = land.nodes.find(n => n.class === 'AnimGraphNode_StateResult');
  const blendPath = before.players.filter(n => n.kind === 'AnimGraphNode_BlendSpacePlayer');
  const sequencePath = before.players.filter(n => n.kind === 'AnimGraphNode_SequencePlayer');
  if (!player || !output || blendPath.length !== 1 || sequencePath.length !== 1 ||
      pin(output, 'Result').linkedTo.length !== 1 ||
      !(await property('Jump_End', player.id, 'Node.BlendSpace')).value.includes('BS_Yuno_JumpLand.')) throw Error('落地播放器结构变化。');
  const source = "/Script/AnimGraph.AnimGraphNode_BlendSpacePlayer'" + blendPath[0].path + "'";
  const byId = (graph, id) => {
    const node = graphs[graph].nodes.find(n => n.id === id);
    if (!node) throw Error('原出口结构变化：' + graph);
    return node;
  };
  const runMoving = byId(exits[0], 'B91032A046D5D859597FDA9FF5CDAE5C');
  const runGround = byId(exits[0], 'CD0C03CD4755C5FE44F365A211FD0F7E');
  const stopMoving = byId(exits[1], '2FD74B4149271AA2FC8072891F8374A2');
  const stopGate = byId(exits[1], '3A6561BB443947EECD3222A225AD3B18');
  const idleOutput = graphs[exits[2]].nodes.find(n => n.class === 'AnimGraphNode_TransitionResult');
  const getters = [];
  for (const graph of exits) {
    for (const node of graphs[graph].nodes.filter(n => n.class === 'K2Node_AnimGetter')) {
      const old = (await property(graph, node.id, 'SourceNode')).value;
      const func = (await property(graph, node.id, 'FunctionReference')).value;
      if (!old.includes("'" + sequencePath[0].path + "'") || !func.includes('GetInstanceAssetPlayerTimeFromEnd')) throw Error('落地计时来源变化：' + graph);
      getters.push({graph, id: node.id, old});
    }
    if (!getters.some(n => n.graph === graph)) throw Error('缺少落地时间 getter：' + graph);
  }
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-jump-land-fix-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  fs.copyFileSync(path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai.uasset'), path.join(backup, 'ABP_Final_Samurai.uasset'));
  const protectedHashes = hashes(), changes = [], links = [], added = [];
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, graphs, getters, protectedHashes}, null, 2));
  async function change(graph, id, prop, value) {
    const old = (await property(graph, id, prop)).value;
    if (old === undefined) throw Error('缺少属性回退值：' + prop);
    changes.push([graph, id, prop, old]);
    await set(graph, id, prop, value);
    if ((await property(graph, id, prop)).value !== String(value)) throw Error('属性回读不符：' + prop);
  }
  async function wire(graph, from, fromPin, to, toPin) {
    const current = await read(graph), target = current.nodes.find(n => n.id === to);
    const old = pin(target, toPin).linkedTo;
    if (old.length > 1) throw Error('目标有多个输入，无法局部恢复。');
    if (old.length) links.push([graph, old[0].nodeId, old[0].pin, to, toPin]);
    await connect(graph, from, fromPin, to, toPin);
    const after = await read(graph);
    if (!pin(after.nodes.find(n => n.id === to), toPin).linkedTo.some(p => p.nodeId === from && p.pin === fromPin)) throw Error('接线回读失败。');
  }
  async function add(graph, nodeClass, nodeParams) {
    const node = await rpc('add_node', {assetPath: asset, graphName: graph, nodeClass, nodeParams, deferCompile: true});
    added.push([graph, node.nodeId]);
    return node.nodeId;
  }
  const call = (graph, functionName) => add(graph, 'CallFunction', {functionName, targetClass: '/Script/Engine.KismetMathLibrary'});
  try {
    await wire('Jump_End', player.id, 'Pose', output.id, 'Result');
    for (const getter of getters) await change(getter.graph, getter.id, 'SourceNode', source);
    // 正在移动时直接接跑；允许原地起跳后在空中开始移动，不受起跳来源阻挡。
    await wire(exits[0], runMoving.id, 'bShouldMove', runGround.id, 'B');
    // 跑动起跳且落地时不再移动，进入停步；原条件错误地要求仍在移动。
    const stopped = await call(exits[1], 'Not_PreBool');
    await wire(exits[1], stopMoving.id, 'bShouldMove', stopped, 'A');
    await wire(exits[1], stopped, 'ReturnValue', stopGate.id, 'A');
    // 原地起跳且落地时不移动，进入待机；排除停步分支，避免同优先级竞争。
    const fromRun = await add(exits[2], 'GetVar', {variableName: 'bJumpedFromRunLoop'});
    const stationary = await call(exits[2], 'Not_PreBool');
    const idle = await call(exits[2], 'BooleanAND');
    const idleGate = pin(idleOutput, 'bCanEnterTransition').linkedTo[0];
    await wire(exits[2], fromRun, 'bJumpedFromRunLoop', stationary, 'A');
    await wire(exits[2], idleGate.nodeId, idleGate.pin, idle, 'A');
    await wire(exits[2], stationary, 'ReturnValue', idle, 'B');
    await wire(exits[2], idle, 'ReturnValue', idleOutput.id, 'bCanEnterTransition');
    await change('Jump_End', player.id, 'NodeComment', marker);
    const after = {};
    for (const name of Object.keys(graphs)) after[name] = await read(name);
    for (const name of ['Jump_Start', 'Jump_Loop->Jump_End', 'Jump_End->Jump_Start']) {
      if (JSON.stringify(after[name]) !== JSON.stringify(graphs[name])) throw Error('相邻图意外变化：' + name);
    }
    for (const name of exits) {
      if (JSON.stringify(after[name].transition) !== JSON.stringify(graphs[name].transition)) throw Error('转换混合参数意外变化。');
    }
    if (JSON.stringify(hashes()) !== JSON.stringify(protectedHashes)) throw Error('其他动画资源意外变化。');
    fs.writeFileSync(path.join(backup, 'report.json'), JSON.stringify({complete: true, compiled: false, runtimeVerified: false, after, changes, links, added, protectedAssetCount: Object.keys(protectedHashes).length}, null, 2));
    console.log('已保存方向落地输出、三个计时引用和互斥出口；保留原起跳与现有混合时长。\n备份及报告：' + backup + '\n未调用 UE 编译；请手动编译保存 ABP_Final_Samurai 后验收。');
  } catch (error) {
    const rollback = [];
    for (const args of links.reverse()) try { await connect(...args); } catch (e) { rollback.push(String(e)); }
    for (const args of changes.reverse()) try { await set(...args); } catch (e) { rollback.push(String(e)); }
    for (const [graphName, nodeId] of added.reverse()) try { await rpc('delete_node', {assetPath: asset, graphName, nodeId, deferCompile: true}); } catch (e) { rollback.push(String(e)); }
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), rollback}, null, 2));
    throw Error(String(error) + '\n回退记录：' + backup);
  }
}
// BlendSpace 初始化会清空样本缓存，此时长度和剩余秒数均为 0。
// 状态机允许同帧连续转换，因此必须先确认长度有效，再接受“剩余时间 < 混合窗口”。
async function guardInitialization() {
  const guardMarker = '落地播放器初始化保护 2026-11-12';
  const before = await inspect();
  if (before.pie || before.dirty.includes(asset)) throw Error('请先停止 PIE 并保存目标 AnimBP。');
  const graphs = {};
  for (const name of ['Jump_End', 'Jump_Loop->Jump_End', 'Jump_End->Jump_Start', ...exits]) {
    graphs[name] = await read(name);
    if (graphs[name].hasMore) throw Error('图读取不完整：' + name);
  }
  if (exits.some(name => graphs[name].nodes.some(n => n.comment === guardMarker))) {
    throw Error('初始化保护已存在；请先检查当前图，避免重复添加。');
  }
  const blendPath = before.players.filter(n => n.kind === 'AnimGraphNode_BlendSpacePlayer');
  if (blendPath.length !== 1) throw Error('落地 BlendSpace 播放器数量不符。');
  const source = "/Script/AnimGraph.AnimGraphNode_BlendSpacePlayer'" + blendPath[0].path + "'";
  const rows = [];
  for (const graph of exits) {
    const getters = graphs[graph].nodes.filter(n => n.class === 'K2Node_AnimGetter');
    const output = graphs[graph].nodes.find(n => n.class === 'AnimGraphNode_TransitionResult');
    if (getters.length !== 1 || !output || pin(output, 'bCanEnterTransition').linkedTo.length !== 1) throw Error('落地出口结构变化：' + graph);
    const getter = getters[0], props = {};
    for (const prop of ['SourceNode', 'SourceAnimBlueprint', 'GetterClass', 'FunctionReference']) props[prop] = (await property(graph, getter.id, prop)).value;
    if (props.SourceNode !== source || !props.FunctionReference.includes('GetInstanceAssetPlayerTimeFromEnd')) throw Error('剩余时间没有指向实际落地播放器。');
    rows.push({graph, output, old: pin(output, 'bCanEnterTransition').linkedTo[0], props});
  }
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-jump-land-init-guard-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  fs.copyFileSync(path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai.uasset'), path.join(backup, 'ABP_Final_Samurai.uasset'));
  const protectedHashes = hashes(), added = [], rewired = [], expected = [];
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, graphs, rows, protectedHashes}, null, 2));
  async function add(graph, nodeClass, nodeParams) {
    const node = await rpc('add_node', {assetPath: asset, graphName: graph, nodeClass, nodeParams, deferCompile: true});
    added.push([graph, node.nodeId]);
    return node.nodeId;
  }
  async function wire(graph, from, fromPin, to, toPin) {
    expected.push([graph, from, fromPin, to, toPin]);
    await connect(graph, from, fromPin, to, toPin);
  }
  try {
    for (const row of rows) {
      const graph = row.graph;
      const length = await add(graph, 'K2Node_AnimGetter', {functionName: 'GetInstanceAssetPlayerLength', targetClass: '/Script/Engine.AnimInstance'});
      for (const prop of ['SourceNode', 'SourceAnimBlueprint', 'GetterClass']) await set(graph, length, prop, row.props[prop]);
      await set(graph, length, 'NodeComment', guardMarker);
      const valid = await add(graph, 'CallFunction', {functionName: 'Greater_DoubleDouble', targetClass: '/Script/Engine.KismetMathLibrary'});
      await set(graph, valid, 'B', 0);
      const both = await add(graph, 'CallFunction', {functionName: 'BooleanAND', targetClass: '/Script/Engine.KismetMathLibrary'});
      await wire(graph, length, 'ReturnValue', valid, 'A');
      await wire(graph, valid, 'ReturnValue', both, 'A');
      await wire(graph, row.old.nodeId, row.old.pin, both, 'B');
      rewired.push(row);
      await wire(graph, both, 'ReturnValue', row.output.id, 'bCanEnterTransition');
      row.guard = {length, valid, both};
    }
    const after = {};
    for (const name of Object.keys(graphs)) after[name] = await read(name);
    for (const [graph, from, fromPin, to, toPin] of expected) {
      const target = after[graph].nodes.find(n => n.id === to);
      if (!pin(target, toPin).linkedTo.some(p => p.nodeId === from && p.pin === fromPin)) throw Error('初始化保护接线回读失败。');
    }
    for (const row of rows) {
      for (const prop of ['SourceNode', 'SourceAnimBlueprint', 'GetterClass']) {
        if ((await property(row.graph, row.guard.length, prop)).value !== row.props[prop]) throw Error('长度 getter 引用回读失败。');
      }
      if (!(await property(row.graph, row.guard.length, 'FunctionReference')).value.includes('GetInstanceAssetPlayerLength')) throw Error('长度 getter 函数回读失败。');
      if (JSON.stringify(after[row.graph].transition) !== JSON.stringify(graphs[row.graph].transition)) throw Error('转换混合参数意外变化。');
      // 既有节点仅允许最终输出的输入连线变化；剩余秒数、分流规则及阈值原样保留。
      for (const original of graphs[row.graph].nodes) {
        const current = after[row.graph].nodes.find(n => n.id === original.id);
        if (!current) throw Error('既有节点意外丢失。');
        for (const p of original.pins.filter(p => p.direction === 'Input')) {
          if (original.id === row.output.id && p.name === 'bCanEnterTransition') continue;
          if (JSON.stringify(pin(current, p.name)) !== JSON.stringify(p)) throw Error('既有规则输入意外变化。');
        }
      }
    }
    for (const name of ['Jump_End', 'Jump_Loop->Jump_End', 'Jump_End->Jump_Start']) {
      if (JSON.stringify(after[name]) !== JSON.stringify(graphs[name])) throw Error('相邻图意外变化：' + name);
    }
    if (JSON.stringify(hashes()) !== JSON.stringify(protectedHashes)) throw Error('其他动画资源意外变化。');
    fs.writeFileSync(path.join(backup, 'report.json'), JSON.stringify({complete: true, compiled: false, runtimeVerified: false, after, rows, added, protectedAssetCount: Object.keys(protectedHashes).length}, null, 2));
    console.log('已为三个落地出口增加实际播放器长度 > 0 的初始化保护，保留原剩余时间条件及混合时长。\n备份及报告：' + backup + '\n未调用 UE 编译；请手动编译保存 ABP_Final_Samurai。');
  } catch (error) {
    const rollback = [];
    for (const row of rewired.reverse()) try { await connect(row.graph, row.old.nodeId, row.old.pin, row.output.id, 'bCanEnterTransition'); } catch (e) { rollback.push(String(e)); }
    for (const [graphName, nodeId] of added.reverse()) try { await rpc('delete_node', {assetPath: asset, graphName, nodeId, deferCompile: true}); } catch (e) { rollback.push(String(e)); }
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), rollback}, null, 2));
    throw Error(String(error) + '\n回退记录：' + backup);
  }
}
if (require.main === module) main().then(guardInitialization).catch(error => {console.error(error); process.exitCode = 1;});
