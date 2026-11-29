// 追加臀部专用包络，保留全部现有衣层/腿部配置；不编译 UE。
// 默认预检；--apply 应用；--rollback <本工具备份目录> 回滚。
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {rpc,read,asset,project}=require('./configure_yuno_jump_start.cjs');
// 动画图属性桥接参数。
const base={assetPath:asset,graphName:'AnimGraph'};
// 本轮恢复目录前缀。
const prefix=path.join(project,'Saved/UE_MCP_Bridge/yuno-pelvis-');
// 配套 Python 计划入口。
const source=fs.readFileSync(path.join(__dirname,'configure_yuno_pelvis_collision.py'),'utf8');

async function inspect(build=false) {
  const r=await rpc('execute_python',{code:'pelvis_build_plan='+(build?'True':'False')+'\n'+source});
  if(r.logErrorCount)throw Error(JSON.stringify(r));
  const line=r.log_output?.find(v=>v.output.startsWith('PELVIS_STATE='));
  if(!line)throw Error('缺少臀部状态回读。');
  return JSON.parse(line.output.slice('PELVIS_STATE='.length));
}
const set=c=>rpc('set_node_property',{...base,nodeId:c.nodeId,propertyName:c.propertyName,value:c.value,deferCompile:true});
async function verify(before,expected={}) {
  const state=await inspect();
  const graph=await read('AnimGraph');
  assert.equal(state.nodes.length,before.state.nodes.length);
  for(const old of before.state.nodes)assert.equal(state.nodes.find(n=>n.name===old.name)?.text,
    expected[old.name]||old.text,'存在计划外差异：'+old.root);
  assert.deepEqual(graph.nodes,before.graph.nodes,'动画图连线或布局已变化。');
  return {state,graph};
}
async function main() {
  let state=await inspect();
  if(state.pie||state.dirty.includes(asset))throw Error('PIE 正在运行或目标蓝图未保存，未写入。');
  const graph=await read('AnimGraph');
  assert.equal(graph.hasMore,false);
  if(process.argv[2]==='--rollback') {
    const dir=path.resolve(process.argv[3]||'');
    if(!dir.startsWith(prefix))throw Error('不是本工具的恢复目录。');
    const before=JSON.parse(fs.readFileSync(path.join(dir,'before.json'),'utf8'));
    const after=JSON.parse(fs.readFileSync(path.join(dir,'after.json'),'utf8'));
    assert.deepEqual(state.nodes,after.state.nodes,'物理配置已有后续修改，停止自动恢复。');
    assert.deepEqual(graph.nodes,after.graph.nodes,'动画图已有后续修改，停止自动恢复。');
    for(const c of [...before.changes].reverse())await set({...c,value:c.before});
    await verify(before);
    console.log('已恢复本轮臀部碰撞；未编译 UE。');return;
  }
  state=await inspect(true);
  assert.equal(state.plans.length,15,'目标裙子/白饰节点数变化。');
  const changes=[];
  for(const plan of state.plans) {
    const nodes=graph.nodes.filter(n=>n.class==='AnimGraphNode_KawaiiPhysics'&&n.title.endsWith('Root: '+plan.root));
    assert.equal(nodes.length,1,'目标节点不唯一：'+plan.root);
    for(const field of plan.fields) {
      const old=await rpc('read_node_property',{...base,nodeId:nodes[0].id,propertyName:field.propertyName});
      assert.equal(typeof old.value,'string');
      changes.push({...field,nodeId:nodes[0].id,before:old.value||'()'});
    }
  }
  if(process.argv[2]!=='--apply') {
    console.log(JSON.stringify({nodes:state.plans.map(p=>p.root),addedCapsulesPerNode:4,
      addedSpheresPerNode:2,driver:'下半身',coverage:state.coverage},null,2));return;
  }
  // 长时间预检后再次检查会话，避免在用户重新开始 PIE 时保存。
  const latest=await inspect();
  assert.equal(latest.pie,false,'PIE 已重新运行。');
  assert.equal(latest.dirty.includes(asset),false,'目标出现未保存修改。');
  assert.deepEqual(latest.nodes,state.nodes,'预检期间参数已修改。');
  const dir=prefix+Date.now();
  fs.mkdirSync(dir,{recursive:true});
  const before={state,graph,changes};
  for(const ext of ['.uasset','.uexp','.ubulk']) {
    const file=path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai'+ext);
    if(fs.existsSync(file))fs.copyFileSync(file,path.join(dir,path.basename(file)));
  }
  fs.writeFileSync(path.join(dir,'before.json'),JSON.stringify(before,null,2));
  const attempted=[];
  try {
    for(const c of changes){attempted.push(c);await set(c);}
    const after=await verify(before,Object.fromEntries(state.plans.map(p=>[p.name,p.expected])));
    fs.writeFileSync(path.join(dir,'after.json'),JSON.stringify(after,null,2));
    console.log(JSON.stringify({saved:true,backup:dir,changedNodes:15,addedCapsulesPerNode:4,addedSpheresPerNode:2,compiled:false}));
  } catch(error) {
    fs.writeFileSync(path.join(dir,'failure.txt'),String(error));
    for(const c of attempted.reverse())await set({...c,value:c.before});
    await verify(before);throw error;
  }
}
main().catch(e=>{console.error(e);process.exitCode=1;});
