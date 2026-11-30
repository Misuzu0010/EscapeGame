// 项目根运行：node Tools/Editor/configure_yuno_jump_walk_handoff.cjs
// 沿用地面 BlendSpace 的步态速度区间，补齐落地接走；不编译、不启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {rpc, read, project, asset, set} = require('./configure_yuno_jump_start.cjs');
// 本轮接走配置的标记，用于防止重复装配。
const marker = '落地接走与接跑速度混合 2026-11-12';
// 与现有 BS_Yuno_Locomotion 的行走、跑步样本速度一致。
const gait = {walk: 300, run: 550, walkExit: 0.24, runExit: 0.16};
const pin = (node, name) => node.pins.find(p => p.name === name);
const property = (graphName, nodeId, propertyName) => rpc('read_node_property', {assetPath: asset, graphName, nodeId, propertyName});
const connect = (graphName, sourceNodeId, sourcePin, targetNodeId, targetPin) => rpc('connect_pins', {
  assetPath: asset, graphName, sourceNodeId, sourcePin, targetNodeId, targetPin,
  breakExistingTarget: true, deferCompile: true
});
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
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
b=u.load_asset('/Game/ThirdPerson/AnimationAsset/Locomotion/BS_Yuno_Locomotion')
rows=[dict(animation=s.get_editor_property('animation').get_name(),speed=s.get_editor_property('sample_value').x) for s in b.get_editor_property('sample_data')]
print('WALK_HANDOFF='+json.dumps(dict(pie=bool(world),dirty=[p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],samples=rows)))`});
  if (result.logErrorCount) throw Error(JSON.stringify(result));
  const line = result.log_output.map(x => x.output).find(x => x.startsWith('WALK_HANDOFF='));
  if (!line) throw Error('缺少编辑器回读。');
  return JSON.parse(line.slice('WALK_HANDOFF='.length));
}
async function main() {
  const before = await inspect();
  if (before.pie || before.dirty.includes(asset)) throw Error('请先停止 PIE 并保存目标 AnimBP。');
  const walk = before.samples.filter(s => s.animation.startsWith('AS_Walk_Loop'));
  const run = before.samples.filter(s => s.animation.startsWith('AS_Run_Loop'));
  if (!walk.length || !run.length || walk.some(s => s.speed !== gait.walk) || run.some(s => s.speed !== gait.run)) throw Error('地面步态速度已变化，请重新核对配置。');
  const graphs = {};
  for (const name of ['Jump_Start', 'Jump_Loop->Jump_End', 'Jump_End', 'Jump_End->Run_Loop', 'Jump_End->Run_End', 'Jump_End->Idle', 'Jump_End->Jump_Start', 'Run_Loop']) {
    graphs[name] = await read(name);
    if (graphs[name].hasMore) throw Error('图读取不完整：' + name);
  }
  const land = graphs.Jump_End;
  if (land.nodes.some(n => n.comment === marker)) {console.log('落地接走已装配，保留后续调整。'); return;}
  const speed = land.nodes.find(n => pin(n, 'GroundSpeed'));
  const selector = land.nodes.find(n => pin(n, 'bPickA'));
  const player = land.nodes.find(n => n.class === 'AnimGraphNode_BlendSpacePlayer');
  const output = land.nodes.find(n => n.class === 'AnimGraphNode_StateResult');
  const movingGraph = 'Jump_End->Run_Loop', moving = graphs[movingGraph];
  const time = moving.nodes.find(n => n.class === 'K2Node_AnimGetter' && pin(n, 'ReturnValue')?.linkedTo.some(p => {
    const target = moving.nodes.find(x => x.id === p.nodeId);
    return pin(target, 'B')?.defaultValue === '0.16';
  }));
  const less = moving.nodes.find(n => pin(n, 'A')?.linkedTo.some(p => p.nodeId === time?.id));
  if (!speed || !selector || !player || !output || !time || !less ||
      pin(selector, 'A').connected || Number(pin(selector, 'A').defaultValue) !== 500 ||
      !pin(output, 'Result').linkedTo.some(p => p.nodeId === player.id)) throw Error('落地源图结构变化。');
  // 确认既有初始化保护仍存在，避免用当前修改掩盖之前的问题。
  for (const name of ['Jump_End->Run_Loop', 'Jump_End->Run_End', 'Jump_End->Idle']) {
    if (!graphs[name].nodes.some(n => n.comment === '落地播放器初始化保护 2026-11-12')) throw Error('缺少落地初始化保护：' + name);
  }
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-jump-walk-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  fs.copyFileSync(path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai.uasset'), path.join(backup, 'ABP_Final_Samurai.uasset'));
  const protectedHashes = hashes(), added = [], links = [], expected = [], values = [];
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, graphs, gait, protectedHashes}, null, 2));
  async function add(graph, nodeClass, nodeParams) {
    const result = await rpc('add_node', {assetPath: asset, graphName: graph, nodeClass, nodeParams, deferCompile: true});
    added.push([graph, result.nodeId]);
    return result.nodeId;
  }
  async function configure(graph, id, prop, value) {
    await set(graph, id, prop, value);
    values.push([graph, id, prop, value]);
  }
  async function wire(graph, from, fromPin, to, toPin, original) {
    // 新节点连线随节点删除一起回退；既有节点输入另记快照。
    if (original) links.push({graph, to, toPin, old: pin(original, toPin)});
    expected.push([graph, from, fromPin, to, toPin]);
    await connect(graph, from, fromPin, to, toPin);
  }
  async function range(graph, outLow, outHigh) {
    const id = await add(graph, 'CallFunction', {functionName: 'MapRangeClamped', targetClass: '/Script/Engine.KismetMathLibrary'});
    for (const [prop, value] of Object.entries({InRangeA: gait.walk, InRangeB: gait.run, OutRangeA: outLow, OutRangeB: outHigh})) await configure(graph, id, prop, value);
    return id;
  }
  try {
    // 有移动意图时按真实水平速度混合；松键仍取 0，不把减速惯性误判成接跑。
    const weight = await range('Jump_End', 0, 500);
    await configure('Jump_End', weight, 'NodeComment', marker);
    await wire('Jump_End', speed.id, 'GroundSpeed', weight, 'Value');
    await wire('Jump_End', weight, 'ReturnValue', selector.id, 'A', selector);
    // 接走略早进入已有八向移动循环，保留着地缓冲并减少落地收势期间的滑步。
    const movingSpeed = await add(movingGraph, 'GetVar', {variableName: 'GroundSpeed'});
    const threshold = await range(movingGraph, gait.walkExit, gait.runExit);
    await wire(movingGraph, movingSpeed, 'GroundSpeed', threshold, 'Value');
    await wire(movingGraph, threshold, 'ReturnValue', less.id, 'B', less);
    const after = {};
    for (const name of Object.keys(graphs)) after[name] = await read(name);
    for (const [graph, from, fromPin, to, toPin] of expected) {
      if (!pin(after[graph].nodes.find(n => n.id === to), toPin).linkedTo.some(p => p.nodeId === from && p.pin === fromPin)) throw Error('落地接走接线回读失败。');
    }
    for (const [graph, id, prop, value] of values) {
      const result = await property(graph, id, prop), actual = result.value ?? result.defaultValue;
      if (typeof value === 'number' ? !Number.isFinite(Number(actual)) || Math.abs(Number(actual) - value) > 1e-6 : actual !== value) throw Error('落地接走配置回读失败：' + prop);
    }
    for (const name of Object.keys(graphs).filter(n => n !== 'Jump_End' && n !== movingGraph)) {
      if (JSON.stringify(after[name]) !== JSON.stringify(graphs[name])) throw Error('相邻图意外变化：' + name);
    }
    if (JSON.stringify(after[movingGraph].transition) !== JSON.stringify(moving.transition)) throw Error('转换混合时长意外变化。');
    if (JSON.stringify(hashes()) !== JSON.stringify(protectedHashes)) throw Error('其他动画资源意外变化。');
    fs.writeFileSync(path.join(backup, 'report.json'), JSON.stringify({complete: true, compiled: false, runtimeVerified: false, after, gait, added, expected, protectedAssetCount: Object.keys(protectedHashes).length}, null, 2));
    console.log('已保存落地接走：速度 300→550 对应落地接跑权重 0→1，移动出口窗口 0.24→0.16 秒。\n备份及报告：' + backup + '\n未调用 UE 编译；请手动编译保存 ABP_Final_Samurai 后观察衔接。');
  } catch (error) {
    const rollback = [];
    // 先删除新增节点以断开其连线；disconnect_pins 桥接会自动编译，不能用于此工具。
    for (const [graphName, nodeId] of added.reverse()) try {await rpc('delete_node', {assetPath: asset, graphName, nodeId, deferCompile: true});} catch (e) {rollback.push(String(e));}
    for (const row of links.reverse()) try {
      if (row.old.linkedTo.length) {
        const p = row.old.linkedTo[0]; await connect(row.graph, p.nodeId, p.pin, row.to, row.toPin);
      } else {
        await set(row.graph, row.to, row.toPin, row.old.defaultValue);
      }
    } catch (e) {rollback.push(String(e));}
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), rollback}, null, 2));
    throw Error(String(error) + '\n回退报告：' + backup);
  }
}
if (require.main === module) main().catch(error => {console.error(error); process.exitCode = 1;});
