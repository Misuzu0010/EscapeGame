// 编译 C++ 并重启 Editor 后运行：node Tools/Editor/configure_yuno_stop.cjs
// 不编译蓝图、不启动 PIE、不修改 Montage/Sequence；--preflight 只读。
// Run_End→Idle 混合 0.1 秒由用户确认；--existing-only 仅配置已加载的循环/混合属性。
const fs = require('node:fs');
const path = require('node:path');
const project = path.resolve(__dirname, '../..');
const assetPath = '/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai';
const graphName = 'Run_End';
const base = {assetPath, graphName, deferCompile: true};
const report = [];

async function rpc(method, params) {
  const port = JSON.parse(fs.readFileSync(path.join(project, 'Saved/UE_MCP_Bridge/port.json'), 'utf8')).port;
  const response = await new Promise((resolve, reject) => {
    const socket = new WebSocket('ws://127.0.0.1:' + port);
    const timer = setTimeout(() => { socket.close(); reject(new Error('Bridge 超时：' + method)); }, 15000);
    socket.onopen = () => socket.send(JSON.stringify({jsonrpc: '2.0', id: 1, method, params}));
    socket.onmessage = event => { clearTimeout(timer); socket.close(); resolve(JSON.parse(event.data)); };
    socket.onerror = () => { clearTimeout(timer); socket.close(); reject(new Error('Bridge 连接失败')); };
  });
  report.push({method, params, response});
  if (response.error || response.result?.success === false) throw new Error(JSON.stringify(response));
  return response.result;
}

async function python(code) {
  const r = await rpc('execute_python', {code});
  if (r.logErrorCount) throw new Error(JSON.stringify(r.log_output));
  const output = r.log_output.map(x => x.output).join('\n');
  const line = output.split(/\r?\n/).find(x => x.startsWith('STOP_RESULT='));
  if (!line) throw new Error('未收到配置回读：' + output);
  return JSON.parse(line.slice('STOP_RESULT='.length));
}

async function main() {
  const loopOnly = process.argv.includes('--loop-only') || process.argv.includes('--existing-only');
  const preflight = process.argv.includes('--preflight');
  const before = await python(`import unreal,json
bp=unreal.load_asset('${assetPath}')
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():
    raise RuntimeError('请先停止 PIE。')
graph=unreal.BlueprintEditorLibrary.find_graph(bp,'Run_End')
players=[o for o in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer) if o.get_outer()==graph]
if len(players)!=1: raise RuntimeError('Run_End 应恰有一个 BlendSpace 播放器。')
missing=[]
cdo=unreal.get_default_object(bp.generated_class())
for prop in ['StopGroundSpeed','StopLocomotionAngle']:
    try: cdo.get_editor_property(prop)
    except Exception: missing.append(prop)
dirty=bp.get_path_name().split('.')[0] in [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
print('STOP_RESULT='+json.dumps(dict(missing=missing,dirty=dirty,loop=players[0].get_editor_property('node').get_editor_property('loop')),ensure_ascii=False))`);
  const graph = await rpc('read_blueprint_graph', {...base, includeLinks: true, limit: 250});
  const transitionBefore = await rpc('read_blueprint_graph', {...base, graphName: 'Run_End->Idle', includeLinks: true, limit: 250});
  const transition = transitionBefore.transition;
  if (!transition || transition.stateMachine !== 'MainLocomotion') throw new Error('停步到 Idle 的转换未找到。');
  if (graph.hasMore) throw new Error('图读取不完整，停止修改。');
  const players = graph.nodes.filter(n => n.class === 'AnimGraphNode_BlendSpacePlayer');
  if (players.length !== 1) throw new Error('Run_End 播放器数量不正确。');
  const player = players[0];
  const original = Object.fromEntries(['X', 'Y'].map(p => [p, player.pins.find(x => x.name === p)?.linkedTo]));
  if (Object.values(original).some(x => !x || x.length !== 1)) throw new Error('现有坐标接线不符合预期，停止修改。');
  console.log(JSON.stringify({...before, idleBlend: transition.blendDuration, player: player.id, original}, null, 2));
  if (preflight) return;
  if (before.dirty) throw new Error('目标蓝图有未保存修改，请先手动保存。');
  if (!loopOnly && before.missing.length) throw new Error('新字段未加载，请先编译 C++ 并重启 Editor：' + before.missing.join(', '));
  const backup = path.join(project, 'Saved/UE_MCP_Bridge', 'yuno-stop-' + Date.now());
  fs.mkdirSync(backup, {recursive: true});
  const source = path.join(project, 'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
  for (const ext of ['.uasset', '.uexp', '.ubulk']) {
    if (fs.existsSync(source + ext)) fs.copyFileSync(source + ext, path.join(backup, 'ABP_Final_Samurai' + ext));
  }
  fs.writeFileSync(path.join(backup, 'before.json'), JSON.stringify({before, graph, transitionBefore}, null, 2));
  const added = [];
  try {
    if (!loopOnly) {
      for (const [prop, pin, y] of [['StopGroundSpeed', 'X', 0], ['StopLocomotionAngle', 'Y', 130]]) {
        let getter = graph.nodes.find(n => n.class === 'K2Node_VariableGet' && n.pins.some(p => p.name === prop));
        if (!getter) {
          getter = await rpc('add_node', {...base, nodeClass: 'K2Node_VariableGet',
            nodeParams: {variableName: prop}, posX: -450, posY: y});
          getter = {id: getter.nodeId};
          if (!getter.id) throw new Error('新 getter 未返回节点 ID。');
          added.push(getter.id);
        }
        await rpc('connect_pins', {...base, sourceNodeId: getter.id, sourcePin: prop, targetNodeId: player.id, targetPin: pin, breakExistingTarget: true});
      }
    }
    await rpc('set_node_property', {...base, nodeId: player.id, propertyName: 'Node.bLoop', value: 'False'});
    await rpc('set_node_property', {...base, graphName: transition.stateMachine,
      nodeId: transition.transitionGuid, propertyName: 'CrossfadeDuration', value: '0.1'});
    const transitionAfter = await rpc('read_blueprint_graph', {...base, graphName: 'Run_End->Idle', includeLinks: true, limit: 250});
    if (Math.abs(transitionAfter.transition.blendDuration - 0.1) > 1e-5) throw new Error('停步混合时长回读失败。');
    const after = await rpc('read_blueprint_graph', {...base, includeLinks: true, limit: 250});
    if (!loopOnly) {
      const p = after.nodes.find(n => n.id === player.id);
      for (const [pin, prop] of [['X', 'StopGroundSpeed'], ['Y', 'StopLocomotionAngle']]) {
        const links = p.pins.find(x => x.name === pin).linkedTo;
        if (links.length !== 1 || links[0].pin !== prop) throw new Error('接线回读失败：' + pin);
      }
    }
    await python(`import unreal,json
bp=unreal.load_asset('${assetPath}')
g=unreal.BlueprintEditorLibrary.find_graph(bp,'Run_End')
p=[o for o in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer) if o.get_outer()==g][0]
if p.get_editor_property('node').get_editor_property('loop'): raise RuntimeError('停步循环未关闭。')
if not unreal.EditorAssetLibrary.save_loaded_asset(bp,only_if_is_dirty=False): raise RuntimeError('保存失败。')
print('STOP_RESULT='+json.dumps(dict(saved=True,loop=False)))`);
    fs.writeFileSync(path.join(backup, 'after.json'), JSON.stringify({loopOnly, after, transitionAfter, report}, null, 2));
    console.log('已保存。备份：' + backup + '\n请手动编译并保存 ABP_Final_Samurai；本工具未编译、未启动 PIE。');
  } catch (error) {
    // 失败只还原本工具改动的两根连线、循环属性及新增节点，保留其他用户节点。
    for (const pin of ['X', 'Y']) {
      const link = original[pin][0];
      await rpc('connect_pins', {...base, sourceNodeId: link.nodeId, sourcePin: link.pin, targetNodeId: player.id, targetPin: pin, breakExistingTarget: true});
    }
    await rpc('set_node_property', {...base, nodeId: player.id, propertyName: 'Node.bLoop', value: String(before.loop)});
    await rpc('set_node_property', {...base, graphName: transition.stateMachine,
      nodeId: transition.transitionGuid, propertyName: 'CrossfadeDuration', value: String(transition.blendDuration)});
    for (const nodeId of added) await rpc('delete_node', {...base, nodeId});
    fs.writeFileSync(path.join(backup, 'failure.json'), JSON.stringify({error: String(error), report}, null, 2));
    throw error;
  }
}

main().catch(error => { console.error(error.message); process.exitCode = 1; });
