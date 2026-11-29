// 在项目根执行：node Tools/Editor/configure_yuno_run_start.cjs
// 关闭起跑循环，并刷新闪避蓝图的默认属性复制缓存；不编译、不启动游戏。
const fs = require('node:fs');
const path = require('node:path');
const project = path.resolve(__dirname, '../..');
const anim = '/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai';
const ability = '/Game/ThirdPerson/Blueprints/Abilities/BP_GA_Dodge_Yuno';
const calls = [];

async function rpc(method, params) {
  const {port} = JSON.parse(fs.readFileSync(path.join(project, 'Saved/UE_MCP_Bridge/port.json'), 'utf8'));
  const response = await new Promise((resolve, reject) => {
    const socket = new WebSocket('ws://127.0.0.1:' + port);
    const timer = setTimeout(() => {socket.close(); reject(new Error('Bridge 超时：' + method));}, 15000);
    socket.onopen = () => socket.send(JSON.stringify({jsonrpc: '2.0', id: 1, method, params}));
    socket.onmessage = e => {clearTimeout(timer); socket.close(); resolve(JSON.parse(e.data));};
    socket.onerror = () => {clearTimeout(timer); socket.close(); reject(new Error('Bridge 连接失败'));};
  });
  calls.push({method, params, response});
  if (response.error || response.result?.success === false) throw new Error(JSON.stringify(response));
  return response.result;
}

async function inspect() {
  const r = await rpc('execute_python', {code: `import unreal,json
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): raise RuntimeError('请先停止 PIE。')
targets=['${anim}','${ability}']
dirty=[p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
if any(p in dirty for p in targets): raise RuntimeError('目标蓝图有未保存修改，请先手动保存。')
bp=unreal.load_asset('${anim}')
g=unreal.BlueprintEditorLibrary.find_graph(bp,'Run_Start')
nodes=[o for o in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer) if o.get_outer()==g]
if len(nodes)!=1: raise RuntimeError('Run_Start 播放器数量不符。')
cls=unreal.load_class(None,'${ability}.BP_GA_Dodge_Yuno_C')
cdo=unreal.get_default_object(cls)
rows=[x.export_text() for x in cdo.get_editor_property('RunHandoffSettings')]
if len(rows)!=8 or any(len(x.get_editor_property('RunStartPhases'))!=8 for x in cdo.get_editor_property('RunHandoffSettings')):
    raise RuntimeError('默认八向相位数据不完整，请先配置交接数据。')
probe=unreal.new_object(cls)
copied=[x.export_text() for x in probe.get_editor_property('RunHandoffSettings')]
print('RUN_START_RESULT='+json.dumps(dict(loop=nodes[0].get_editor_property('node').get_editor_property('loop'),defaults=rows,new_instance=copied),ensure_ascii=False))`});
  if (r.logErrorCount) throw new Error(JSON.stringify(r.log_output));
  const line = r.log_output.map(x => x.output).join('\n').split(/\r?\n/).find(x => x.startsWith('RUN_START_RESULT='));
  if (!line) throw new Error('缺少回读结果。');
  return JSON.parse(line.slice('RUN_START_RESULT='.length));
}

async function main() {
  const before = await inspect();
  const startGraph = await rpc('read_blueprint_graph', {assetPath: anim, graphName: 'Run_Start', includeLinks: true, limit: 250});
  const abilityGraph = await rpc('read_blueprint_graph', {assetPath: ability, graphName: 'EventGraph', includeLinks: true, limit: 250});
  const players = startGraph.nodes.filter(x => x.class === 'AnimGraphNode_BlendSpacePlayer');
  const note = abilityGraph.nodes.find(x => x.class === 'K2Node_Event' && x.pins.every(p => !p.connected));
  if (players.length !== 1 || !note || startGraph.hasMore || abilityGraph.hasMore) throw new Error('源图结构不符合预期。');
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-run-start-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  for (const p of [anim, ability]) {
    const disk = path.join(project, 'Content', p.slice('/Game/'.length));
    for (const extension of ['.uasset', '.uexp', '.ubulk']) {
      if (fs.existsSync(disk + extension)) fs.copyFileSync(disk + extension, path.join(backup, path.basename(disk) + extension));
    }
  }
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, startGraph, abilityGraph}, null, 2));
  const set = (assetPath, graphName, nodeId, propertyName, value) =>
    rpc('set_node_property', {assetPath, graphName, nodeId, propertyName, value, deferCompile: true});
  try {
    await set(anim, 'Run_Start', players[0].id, 'Node.bLoop', 'False');
    // 原生 Python 写 CDO 后仅保存资产不会刷新默认属性复制缓存。
    // 更新禁用事件的说明，走引擎 MarkBlueprintAsModified 路径；不改引脚或可执行逻辑。
    const comment = (note.comment || '').split('\n[接跑配置缓存]')[0] +
      '\n[接跑配置缓存] 八向相位已同步；修改配置后请编译保存蓝图。同步时间：' + new Date().toISOString();
    await set(ability, 'EventGraph', note.id, 'NodeComment', comment);
    const after = await inspect();
    if (after.loop || JSON.stringify(after.defaults) !== JSON.stringify(before.defaults) ||
        JSON.stringify(after.new_instance) !== JSON.stringify(after.defaults)) throw new Error('起跑或新实例继承回读失败。');
    fs.writeFileSync(path.join(backup, 'after.json'), JSON.stringify({after, calls}, null, 2));
    console.log('已保存：起跑循环关闭，新 Ability 实例继承 8×8 相位。\n备份：' + backup + '\n未编译蓝图；请手动编译保存 ABP_Final_Samurai、BP_GA_Dodge_Yuno 后重新进入游戏。');
  } catch (error) {
    await set(anim, 'Run_Start', players[0].id, 'Node.bLoop', String(before.loop));
    await set(ability, 'EventGraph', note.id, 'NodeComment', note.comment || '');
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), calls}, null, 2));
    throw error;
  }
}

main().catch(error => {console.error(error.message); process.exitCode = 1;});
