// 项目根运行：node Tools/Editor/configure_yuno_jump_smoothing.cjs
// 局部调整三段跳跃的播放和混合；逐项备份、回读，不调用 UE 编译。
const fs=require('node:fs');
const path=require('node:path');
const crypto=require('node:crypto');
const {rpc,read,set,project,asset}=require('./configure_yuno_jump_start.cjs');
// 原始动画只读；所有姿势变化由状态混合完成。
const marker='三段跳跃平滑 2026-11-12';
const pythonSource=fs.readFileSync(path.join(__dirname,'configure_yuno_jump_smoothing.py'),'utf8');
const property=(graphName,nodeId,propertyName)=>rpc('read_node_property',{assetPath:asset,graphName,nodeId,propertyName});
const add=(graphName,nodeClass,nodeParams={})=>rpc('add_node',{assetPath:asset,graphName,nodeClass,nodeParams,deferCompile:true});
const connect=(graphName,sourceNodeId,sourcePin,targetNodeId,targetPin)=>rpc('connect_pins',{assetPath:asset,graphName,sourceNodeId,sourcePin,targetNodeId,targetPin,breakExistingTarget:true,deferCompile:true});
async function python(request){
 const result=await rpc('execute_python',{code:'import json\nJUMP_SMOOTHING_REQUEST=json.loads('+JSON.stringify(JSON.stringify(request))+')\n'+pythonSource});
 if(result.logErrorCount)throw Error(JSON.stringify(result));
 const line=result.log_output.map(x=>x.output).find(x=>x.startsWith('JUMP_SMOOTHING='));
 if(!line)throw Error('缺少跳跃平滑回读结果。');
 return JSON.parse(line.slice('JUMP_SMOOTHING='.length));
}
function hashes(){
 const root=path.join(project,'Content/ThirdPerson/AnimationAsset');
 const allowed=new Set(['ABP_Final_Samurai.uasset','BlendSpaces/BS_Yuno_JumpStart.uasset','BlendSpaces/BS_Yuno_JumpLand.uasset']);
 const result={};
 for(const row of fs.readdirSync(root,{recursive:true,withFileTypes:true})){
  if(!row.isFile())continue;
  const file=path.join(row.parentPath,row.name),relative=path.relative(root,file).replaceAll('\\','/');
  if(!allowed.has(relative))result[relative]=crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
 }
 return result;
}
async function main(){
 const before=await python({action:'inspect'});
 if(before.pie||before.dirty.some(p=>p===asset||before.assets.some(a=>a.path===p)))throw Error('目标资产未保存或 PIE 尚未结束。');
 const graphs={};
 for(const name of ['Jump_Start','Jump_Loop','Jump_End','Jump_Start->Jump_Loop','Jump_Loop->Jump_End','Jump_End->Idle','Jump_End->Run_Loop','Jump_End->Run_End','Jump_End->Jump_Start']){
  graphs[name]=await read(name);
  if(graphs[name].hasMore)throw Error('图未完整读取：'+name);
 }
 if(graphs.Jump_Start.nodes.some(n=>n.comment===marker)){console.log('本次平滑已装配，保留后续手调。');return;}
 const start=graphs.Jump_Start.nodes.find(n=>n.class==='AnimGraphNode_BlendSpacePlayer');
 const loop=graphs.Jump_Loop.nodes.find(n=>n.class==='AnimGraphNode_SequencePlayer');
 const select=graphs.Jump_Start.nodes.find(n=>n.pins.some(p=>p.name==='bPickA'));
 const oldMoving=select?.pins.find(p=>p.name==='bPickA').linkedTo[0];
 const exitGraph=graphs['Jump_Start->Jump_Loop'];
 const comparator=exitGraph.nodes.find(n=>n.pins.some(p=>p.name==='B')&&n.pins.some(p=>p.name==='A'));
 const oldTime=comparator?.pins.find(p=>p.name==='A').linkedTo[0];
 const oldGetter=exitGraph.nodes.find(n=>n.id===oldTime?.nodeId);
 if(!start||!loop||!oldMoving||!oldGetter||oldGetter.class!=='K2Node_AnimGetter')throw Error('跳跃图结构变化，不能直接应用。');
 const source=(await property('Jump_Start->Jump_Loop',oldGetter.id,'SourceNode')).value;
 if(!source.includes('Jump_Start.AnimGraphNode_BlendSpacePlayer'))throw Error('原时间 getter 没有引用当前起跳播放器。');
 // 每条出口使用剩余秒数和混合时长一致的窗口，避免源动画先停帧。
 const duration={'Jump_Start->Jump_Loop':.10,'Jump_Loop->Jump_End':.06,'Jump_End->Idle':.16,'Jump_End->Run_Loop':.16,'Jump_End->Run_End':.16};
 const thresholds=['Jump_End->Idle','Jump_End->Run_Loop','Jump_End->Run_End'].map(name=>{
  const node=graphs[name].nodes.find(n=>n.pins.some(p=>p.name==='B'&&Number(p.defaultValue)===.1)&&n.pins.find(p=>p.name==='A')?.linkedTo.some(p=>graphs[name].nodes.find(x=>x.id===p.nodeId)?.class==='K2Node_AnimGetter'));
  if(!node)throw Error('找不到落地时间门禁：'+name);
  return {name,node};
 });
 const backup=path.join(project,'Saved/UE_MCP_Bridge','yuno-jump-smoothing-'+Date.now());
 fs.mkdirSync(backup,{recursive:true});
 for(const name of ['ABP_Final_Samurai','BlendSpaces/BS_Yuno_JumpStart','BlendSpaces/BS_Yuno_JumpLand']){
  const src=path.join(project,'Content/ThirdPerson/AnimationAsset',name+'.uasset');
  fs.copyFileSync(src,path.join(backup,path.basename(src)));
 }
 const protectedHashes=hashes(),applied=[],added=[],links=[];
 fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify({before,graphs,protectedHashes},null,2));
 const change=async(g,id,p,v)=>{
  const old=await property(g,id,p),oldValue=old.value??old.defaultValue;
  if(oldValue===undefined)throw Error('属性缺少回退值：'+p);
  await set(g,id,p,v);applied.push([g,id,p,oldValue]);
  const after=await property(g,id,p);
  const afterValue=after.value??after.defaultValue;
  if(Number.isFinite(Number(v))&&Number.isFinite(Number(afterValue))){if(Math.abs(Number(v)-Number(afterValue))>1e-6)throw Error('属性回读不符：'+p);}
  else if(String(afterValue).toLowerCase()!==String(v).toLowerCase())throw Error('属性回读不符：'+p);
 };
 try{
  // 起跳来源已由原生实例缓存，复用现成变量，防止空中松键导致换片。
  const moving=await add('Jump_Start','GetVar',{variableName:'bJumpedFromRunLoop'});
  added.push(['Jump_Start',moving.nodeId]);
  await connect('Jump_Start',moving.nodeId,'bJumpedFromRunLoop',select.id,'bPickA');
  links.push(['Jump_Start',oldMoving.nodeId,oldMoving.pin,select.id,'bPickA']);
  const getter=await add('Jump_Start->Jump_Loop','K2Node_AnimGetter',{functionName:'GetInstanceAssetPlayerTimeFromEnd',targetClass:'/Script/Engine.AnimInstance'});
  added.push(['Jump_Start->Jump_Loop',getter.nodeId]);
  await set('Jump_Start->Jump_Loop',getter.nodeId,'SourceNode',source);
  for(const prop of ['SourceAnimBlueprint','GetterClass'])await set('Jump_Start->Jump_Loop',getter.nodeId,prop,(await property('Jump_Start->Jump_Loop',oldGetter.id,prop)).value);
  await connect('Jump_Start->Jump_Loop',getter.nodeId,'ReturnValue',comparator.id,'A');
  links.push(['Jump_Start->Jump_Loop',oldTime.nodeId,oldTime.pin,comparator.id,'A']);
  await change('Jump_Loop',loop.id,'Node.bLoopAnimation',true);
  for(const [name,time]of Object.entries(duration))await change('MainLocomotion',graphs[name].transition.transitionGuid,'CrossfadeDuration',time);
  for(const {name,node}of thresholds)await change(name,node.id,'B',.16);
  await python({action:'apply'});
  await change('Jump_Start',start.id,'NodeComment',marker);
  const after={};
  for(const name of Object.keys(graphs))after[name]=await read(name);
  const pick=after.Jump_Start.nodes.find(n=>n.id===select.id).pins.find(p=>p.name==='bPickA').linkedTo;
  const seconds=after['Jump_Start->Jump_Loop'].nodes.find(n=>n.id===comparator.id).pins.find(p=>p.name==='A').linkedTo;
  if(!pick.some(p=>p.nodeId===moving.nodeId)||!seconds.some(p=>p.nodeId===getter.nodeId))throw Error('跳跃接线回读不符。');
  if(JSON.stringify(after['Jump_End->Jump_Start'])!==JSON.stringify(graphs['Jump_End->Jump_Start']))throw Error('连续起跳被意外修改。');
  if(JSON.stringify(hashes())!==JSON.stringify(protectedHashes))throw Error('保护资产发生变化。');
  const report={complete:true,compiled:false,runtimeVerified:false,after,assets:await python({action:'inspect'}),applied,added,links,protectedAssetCount:Object.keys(protectedHashes).length};
  fs.writeFileSync(path.join(backup,'report.json'),JSON.stringify(report,null,2));
  console.log('已保存跳跃平滑：起跳按剩余秒数退出；滞空循环；落地混合 0.06 秒；落地出口窗口 0.16 秒；起跳来源固定；方向权重平滑。\n报告：'+backup+'\n未编译蓝图，需用户手动编译 ABP_Final_Samurai 后实测。');
 }catch(error){
  const rollback=[];
  for(const args of applied.reverse())try{await set(...args);}catch(e){rollback.push(String(e));}
  for(const args of links.reverse())try{await connect(...args);}catch(e){rollback.push(String(e));}
  for(const [graphName,nodeId]of added.reverse())try{await rpc('delete_node',{assetPath:asset,graphName,nodeId,deferCompile:true});}catch(e){rollback.push(String(e));}
  try{await python({action:'apply',restore:before.assets});}catch(e){rollback.push(String(e));}
  fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),rollback},null,2));
  throw Error(String(error)+'\n恢复报告：'+backup);
 }
}
if(require.main===module)main().catch(e=>{console.error(e);process.exitCode=1});
