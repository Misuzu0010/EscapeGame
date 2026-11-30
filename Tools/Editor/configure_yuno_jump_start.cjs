// 在项目根运行：node Tools/Editor/configure_yuno_jump_start.cjs [起播秒数] [进入混合秒数]
// 仅修改起跳播放器及四条进入转换；备份并回读，不编译、不启动游戏。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const project = path.resolve(__dirname, '../..');
const asset = '/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai';
const sources = ['Idle', 'Run_Start', 'Run_Loop', 'Run_End'];
const start = Number(process.argv[2] ?? 11 / 60);
const blend = Number(process.argv[3] ?? 0.05);
const calls = [];

async function rpc(method, params) {
  const {port} = JSON.parse(fs.readFileSync(path.join(project, 'Saved/UE_MCP_Bridge/port.json'), 'utf8'));
  const response = await new Promise((resolve, reject) => {
    const socket = new WebSocket('ws://127.0.0.1:' + port);
    const timer = setTimeout(() => {socket.close(); reject(new Error('Bridge 超时，请先检查报告，不要盲目重试写入。'));}, 15000);
    socket.onopen = () => socket.send(JSON.stringify({jsonrpc: '2.0', id: 1, method, params}));
    socket.onmessage = e => {clearTimeout(timer); socket.close(); resolve(JSON.parse(e.data));};
    socket.onerror = () => {clearTimeout(timer); socket.close(); reject(new Error('Bridge 连接失败。'));};
  });
  calls.push({method, params, response});
  if (response.error || response.result?.success === false) throw new Error(JSON.stringify(response));
  return response.result;
}

async function inspect() {
  const r = await rpc('execute_python', {code: `import unreal,json
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): raise RuntimeError('请先停止 PIE。')
if '${asset}' in [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]:
 raise RuntimeError('目标 AnimBP 有未保存修改，请先手动保存。')
bp=unreal.load_asset('${asset}')
g=unreal.BlueprintEditorLibrary.find_graph(bp,'Jump_Start')
directional=[o for o in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer) if o.get_outer()==g]
if directional: raise RuntimeError('起跳已接入方向 BlendSpace；本工具仅适用旧单序列图，不能修改保留的停用节点。')
players=[o for o in unreal.ObjectIterator(unreal.AnimGraphNode_SequencePlayer) if o.get_outer()==g]
if len(players)!=1: raise RuntimeError('起跳源图播放器数量不符。')
n=players[0].get_editor_property('node')
s=n.get_editor_property('sequence')
if s.get_name()!='AS_Jump_Start_0_Seq': raise RuntimeError('起跳动画已更换，需重新核对起播时间。')
print('JUMP_RESULT='+json.dumps(dict(sequence=s.get_path_name(),length=s.get_play_length(),start=n.get_editor_property('start_position'),rate=n.get_editor_property('play_rate'),loop=n.get_editor_property('loop_animation'))))`});
  if (r.logErrorCount) throw new Error(JSON.stringify(r.log_output));
  const line = r.log_output.map(x => x.output).join('\n').split(/\r?\n/).find(x => x.startsWith('JUMP_RESULT='));
  if (!line) throw new Error('缺少起跳回读结果。');
  return JSON.parse(line.slice('JUMP_RESULT='.length));
}

const read = graphName => rpc('read_blueprint_graph', {assetPath: asset, graphName, includeLinks: true, limit: 250});
const set = (graphName, nodeId, propertyName, value) => rpc('set_node_property', {
  assetPath: asset, graphName, nodeId, propertyName, value: String(value), deferCompile: true
});

function protectedHashes() {
  const result = {};
  // 保护原 Sequence/Montage 文件；本工具只允许保存 AnimBP。
  for (const folder of ['Sequences', 'Montage']) {
    const root = path.join(project, 'Content/ThirdPerson/AnimationAsset', folder);
    if (!fs.existsSync(root)) continue;
    for (const entry of fs.readdirSync(root, {recursive: true, withFileTypes: true})) {
      if (!entry.isFile()) continue;
      const file = path.join(entry.parentPath, entry.name);
      result[path.relative(project, file)] = crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
    }
  }
  return result;
}

async function main() {
  const before = await inspect();
  if (!Number.isFinite(start) || start < 0 || start >= before.length ||
      !Number.isFinite(blend) || blend < 0 || blend > before.length - start) throw new Error('起播或混合秒数不合法。');
  const playerGraph = await read('Jump_Start');
  const player = playerGraph.nodes.filter(n => n.class === 'AnimGraphNode_SequencePlayer');
  if (player.length !== 1 || playerGraph.hasMore) throw new Error('起跳源图结构不符合预期。');
  const transitions = [];
  for (const source of sources) {
    const graph = await read(source + '->Jump_Start');
    if (graph.transition?.fromState !== source || graph.transition?.toState !== 'Jump_Start') throw new Error('转换目标不符。');
    transitions.push(graph);
  }
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-jump-start-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  const disk = path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
  for (const ext of ['.uasset', '.uexp', '.ubulk']) {
    if (fs.existsSync(disk + ext)) fs.copyFileSync(disk + ext, path.join(backup, path.basename(disk) + ext));
  }
  const hashes = protectedHashes();
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, playerGraph, transitions, hashes, requested: {start, blend}}, null, 2));
  // 逐项记录成功写入的属性。失败时不覆盖整个资产，避免影响其他未提交修改。
  const applied = [];
  try {
    await set('Jump_Start', player[0].id, 'Node.StartPosition', start);
    applied.push(['Jump_Start', player[0].id, 'Node.StartPosition', before.start]);
    for (const graph of transitions) {
      await set('MainLocomotion', graph.transition.transitionGuid, 'CrossfadeDuration', blend);
      applied.push(['MainLocomotion', graph.transition.transitionGuid, 'CrossfadeDuration', graph.transition.blendDuration]);
    }
    const after = await inspect();
    const afterTransitions = [];
    for (const source of sources) afterTransitions.push(await read(source + '->Jump_Start'));
    if (Math.abs(after.start - start) > 1e-6 || after.rate !== before.rate || after.loop !== before.loop ||
        afterTransitions.some((g, i) => Math.abs(g.transition.blendDuration - blend) > 1e-6 ||
          JSON.stringify(g.nodes) !== JSON.stringify(transitions[i].nodes)) ||
        JSON.stringify(protectedHashes()) !== JSON.stringify(hashes)) throw new Error('起跳配置、原转换条件或保护资产回读失败。');
    fs.writeFileSync(path.join(backup, 'after.json'), JSON.stringify({after, afterTransitions, calls, compiled: false}, null, 2));
    console.log('已保存：起跳起播=' + after.start + ' 秒，四条进入混合=' + blend + ' 秒。\n备份：' + backup + '\n未编译蓝图；请手动编译保存 ABP_Final_Samurai 后实测。');
  } catch (error) {
    const rollback = [];
    for (const args of applied.reverse()) {
      try {await set(...args); rollback.push({args, restored: true});}
      catch (e) {rollback.push({args, restored: false, error: String(e)});}
    }
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), rollback, calls}, null, 2));
    throw error;
  }
}

module.exports = {rpc, inspect, read, set, protectedHashes, project, asset};
if (require.main === module) main().catch(error => {console.error(error.message); process.exitCode = 1;});
