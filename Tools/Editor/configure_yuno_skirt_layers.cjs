// 尤诺分层裙装及分段腿部碰撞；不编译 UE，不启动 PIE。
// 默认预检；--apply 写入；--rollback <本工具备份目录> 恢复。
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const {rpc,read,asset,project}=require('./configure_yuno_jump_start.cjs');
// 蓝图桥接参数。
const base={assetPath:asset,graphName:'AnimGraph'};
// 当前工具的恢复目录前缀。
const backupPrefix=path.join(project,'Saved/UE_MCP_Bridge/yuno-skirt-layers-');
// UE Python 计划生成入口。
const pythonSource=fs.readFileSync(path.join(__dirname,'configure_yuno_skirt_layers.py'),'utf8');

async function inspect(build=false) {
  const result=await rpc('execute_python',{code:'yuno_build_plan='+String(build?'True':'False')+'\n'+pythonSource});
  if(result.logErrorCount)throw Error(JSON.stringify(result));
  const line=result.log_output?.find(x=>x.output.startsWith('LAYER_STATE='));
  if(!line)throw Error('缺少分层状态。');
  return JSON.parse(line.output.slice('LAYER_STATE='.length));
}
const get=(nodeId,propertyName)=>rpc('read_node_property',{...base,nodeId,propertyName});
const set=change=>rpc('set_node_property',{...base,nodeId:change.nodeId,
  propertyName:change.propertyName,value:change.value,deferCompile:true});
function graphState(graph,whiteId) {
  return graph.nodes.map(n=>({...n,title:n.id===whiteId?'WHITE_LAYER':n.title}))
    .sort((a,b)=>a.id.localeCompare(b.id));
}
async function verify(before,expected,whiteId) {
  const state=await inspect();
  const graph=await read('AnimGraph');
  assert.equal(state.nodes.length,before.state.nodes.length);
  for(const old of before.state.nodes) {
    assert.equal(state.nodes.find(n=>n.name===old.name)?.text,expected[old.name]||old.text,'计划外差异：'+old.root);
  }
  assert.deepEqual(graphState(graph,whiteId),graphState(before.graph,whiteId),'图结构出现计划外差异。');
  return {state,graph};
}
async function main() {
  let state=await inspect();
  if(state.pie||state.dirty.includes(asset))throw Error('PIE 正在运行或目标蓝图有未保存修改，未写入。');
  const graph=await read('AnimGraph');
  assert.equal(graph.hasMore,false);
  if(process.argv[2]==='--rollback') {
    const dir=path.resolve(process.argv[3]||'');
    if(!dir.startsWith(backupPrefix))throw Error('恢复目录不属于本工具。');
    const before=JSON.parse(fs.readFileSync(path.join(dir,'before.json'),'utf8'));
    const after=JSON.parse(fs.readFileSync(path.join(dir,'after.json'),'utf8'));
    assert.deepEqual(state.nodes,after.state.nodes,'物理参数已有后续修改，停止自动恢复。');
    assert.deepEqual(graph.nodes,after.graph.nodes,'图已有后续修改，停止自动恢复。');
    for(const change of [...before.changes].reverse())await set({...change,value:change.before});
    await verify(before,{},before.whiteId);
    console.log('已恢复本轮分层及腿部碰撞；未编译 UE。');
    return;
  }
  state=await inspect(true);
  assert.equal(state.plans.length,15,'裙子求解节点数不符。');
  const changes=[];
  let whiteId;
  for(const plan of state.plans) {
    const matches=graph.nodes.filter(n=>n.class==='AnimGraphNode_KawaiiPhysics'&&n.title.endsWith('Root: '+plan.root));
    assert.equal(matches.length,1,'无法定位：'+plan.root);
    const nodeId=matches[0].id;
    if(plan.root==='左DressE_1')whiteId=nodeId;
    for(const field of plan.fields) {
      const old=await get(nodeId,field.propertyName);
      assert.equal(typeof old.value,'string');
      changes.push({...field,nodeId,before:old.value||'()'});
    }
  }
  if(process.argv[2]!=='--apply') {
    console.log(JSON.stringify({counts:state.counts,coverage:state.coverage,
      whiteNode:whiteId,changes:changes.length,compiled:false},null,2));return;
  }
  const dir=backupPrefix+Date.now();
  fs.mkdirSync(dir,{recursive:true});
  for(const ext of ['.uasset','.uexp','.ubulk']) {
    const disk=path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai'+ext);
    if(fs.existsSync(disk))fs.copyFileSync(disk,path.join(dir,path.basename(disk)));
  }
  const before={state,graph,changes,whiteId};
  fs.writeFileSync(path.join(dir,'before.json'),JSON.stringify(before,null,2));
  const attempted=[];
  try {
    for(const change of changes){attempted.push(change);await set(change);}
    const expected=Object.fromEntries(state.plans.map(p=>[p.name,p.expected]));
    const after=await verify(before,expected,whiteId);
    fs.writeFileSync(path.join(dir,'after.json'),JSON.stringify(after,null,2));
    console.log(JSON.stringify({saved:true,backup:dir,counts:state.counts,compiled:false}));
  } catch(error) {
    fs.writeFileSync(path.join(dir,'failure.txt'),String(error));
    for(const change of attempted.reverse())await set({...change,value:change.before});
    await verify(before,{},whiteId);
    throw error;
  }
}
main().catch(e=>{console.error(e);process.exitCode=1;});
