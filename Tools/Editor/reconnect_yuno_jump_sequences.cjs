// 项目根运行：node Tools/Editor/reconnect_yuno_jump_sequences.cjs
// 恢复原始起跳、落地序列输出，保留方向混合空间供回退；不调用 UE 编译。
const fs=require('node:fs');
const path=require('node:path');
const crypto=require('node:crypto');
const {rpc,read,set,project,asset}=require('./configure_yuno_jump_start.cjs');
// 本次只管理两个动作输出和引用它们的时间 getter。
const states=['Jump_Start','Jump_End'];
const property=(graphName,nodeId,propertyName)=>rpc('read_node_property',{assetPath:asset,graphName,nodeId,propertyName});
const connect=(graphName,sourceNodeId,sourcePin,targetNodeId,targetPin)=>rpc('connect_pins',{assetPath:asset,graphName,sourceNodeId,sourcePin,targetNodeId,targetPin,breakExistingTarget:true,deferCompile:true});
function hashes(){
 const root=path.join(project,'Content/ThirdPerson/AnimationAsset'),out={};
 for(const row of fs.readdirSync(root,{recursive:true,withFileTypes:true})){
  if(!row.isFile())continue;
  const file=path.join(row.parentPath,row.name),relative=path.relative(root,file);
  if(relative==='ABP_Final_Samurai.uasset')continue;
  out[relative]=crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
 }
 return out;
}
async function python(code){
 const result=await rpc('execute_python',{code});
 if(result.logErrorCount)throw Error(JSON.stringify(result));
 const line=result.log_output.map(x=>x.output).find(x=>x.startsWith('JUMP_RECONNECT='));
 if(!line)throw Error('缺少编辑器回读。');
 return JSON.parse(line.slice('JUMP_RECONNECT='.length));
}
async function inspect(){
 return python(`import unreal as u,json
bp=u.load_asset('${asset}')
out=dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),dirty=[x.get_path_name() for x in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()],players=[])
for name in ['Jump_Start','Jump_End']:
 g=u.BlueprintEditorLibrary.find_graph(bp,name)
 for cls in [u.AnimGraphNode_SequencePlayer,u.AnimGraphNode_BlendSpacePlayer]:
  for node in u.ObjectIterator(cls):
   if node.get_outer()!=g: continue
   st=node.get_editor_property('node')
   row=dict(graph=name,path=node.get_path_name(),kind='sequence' if cls==u.AnimGraphNode_SequencePlayer else 'blend')
   if row['kind']=='sequence':
    seq=st.get_editor_property('sequence')
    row.update(sequence=seq.get_name(),start=st.get_editor_property('start_position'),rate=st.get_editor_property('play_rate'),loop=st.get_editor_property('loop_animation'))
   out['players'].append(row)
print('JUMP_RECONNECT='+json.dumps(out,ensure_ascii=False))`);
}
async function main(){
 let before=await inspect();
 if(before.dirty.includes(asset))throw Error('AnimBP 有未保存修改，不能覆盖。');
 if(before.pie){
  await rpc('execute_python',{code:"import unreal as u\nu.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_end_play()"});
  for(let i=0;i<8;i++){before=await inspect();if(!before.pie)break;}
  if(before.pie)throw Error('PIE 尚未结束，未修改资产。');
 }
 const graphs={};
 for(const name of ['MainLocomotion',...states,'Jump_Start->Jump_Loop','Jump_Loop->Jump_End','Jump_End->Idle','Jump_End->Run_Loop','Jump_End->Run_End','Jump_End->Jump_Start']){
  graphs[name]=await read(name);
  if(graphs[name].hasMore)throw Error('图未完整读取：'+name);
 }
 const outputs=states.map(name=>{
  const graph=graphs[name],player=graph.nodes.filter(n=>n.class==='AnimGraphNode_SequencePlayer');
  const output=graph.nodes.find(n=>n.class==='AnimGraphNode_StateResult');
  const info=before.players.find(p=>p.graph===name&&p.kind==='sequence');
  const blend=before.players.find(p=>p.graph===name&&p.kind==='blend');
  if(player.length!==1||!output||!info||!blend||info.sequence!==`AS_${name}_0_Seq`)throw Error('源动作结构不符：'+name);
  const old=output.pins.find(p=>p.name==='Result').linkedTo;
  if(old.length!==1)throw Error('状态输出结构不符：'+name);
  return {name,player:player[0],output,info,blend,old:old[0]};
 });
 const found=await rpc('search_blueprint_nodes',{assetPath:asset,nodeClasses:['K2Node_AnimGetter'],includeNestedGraphs:true,authoredOnly:true,limit:250});
 if(found.hasMore)throw Error('时间 getter 未完整读取。');
 const getters=[];
 for(const node of found.nodes){
  const value=(await property(node.graphSelector,node.nodeId,'SourceNode')).value;
  const target=outputs.find(p=>value.includes("'"+p.blend.path+"'"));
  if(target)getters.push({graph:node.graphSelector,id:node.nodeId,old:value,value:"/Script/AnimGraph.AnimGraphNode_SequencePlayer'"+target.info.path+"'"});
 }
 for(const name of ['Jump_Start->Jump_Loop','Jump_End->Idle','Jump_End->Run_Loop','Jump_End->Run_End']){
  if(!getters.some(g=>graphs[name].nodes.some(n=>n.id===g.id)))throw Error('找不到出口播放器引用：'+name);
 }
 const backup=path.join(project,'Saved/UE_MCP_Bridge','yuno-jump-reconnect-'+Date.now());
 fs.mkdirSync(backup,{recursive:true});
 fs.copyFileSync(path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai.uasset'),path.join(backup,'ABP_Final_Samurai.uasset'));
 const protectedHashes=hashes();
 fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify({before,graphs,getters,protectedHashes},null,2));
 const changes=[],links=[];
 async function change(graph,id,prop,value){
  const row=await property(graph,id,prop),old=row.value??row.defaultValue;
  if(old===undefined)throw Error('缺少恢复值：'+prop);
  await set(graph,id,prop,value);changes.push([graph,id,prop,old]);
  const after=await property(graph,id,prop);
  const actual=after.value??after.defaultValue;
  if(Number.isFinite(Number(value))&&Number.isFinite(Number(actual))){if(Math.abs(Number(value)-Number(actual))>1e-6)throw Error('属性回读不符：'+prop);}
  else if(String(actual).toLowerCase()!==String(value).toLowerCase())throw Error('属性回读不符：'+prop);
 }
 try{
  for(const entry of outputs){
   await change(entry.name,entry.player.id,'Node.StartPosition',0);
   await change(entry.name,entry.player.id,'Node.bLoopAnimation',false);
   await connect(entry.name,entry.player.id,'Pose',entry.output.id,'Result');
   links.push([entry.name,entry.old.nodeId,entry.old.pin,entry.output.id,'Result']);
   await change(entry.name,entry.player.id,'NodeComment','恢复原始起跳/落地动作 2026-11-12');
  }
  // 输出播放器变化后，所有时间 getter 必须同步改引用，避免读到停用节点。
  for(const getter of getters)await change(getter.graph,getter.id,'SourceNode',getter.value);
  const after=await inspect(),afterGraphs={};
  for(const name of Object.keys(graphs))afterGraphs[name]=await read(name);
  for(const entry of outputs){
   if(!afterGraphs[entry.name].nodes.find(n=>n.id===entry.output.id).pins.find(p=>p.name==='Result').linkedTo.some(p=>p.nodeId===entry.player.id))throw Error('输出接线回读失败。');
   const player=after.players.find(p=>p.graph===entry.name&&p.kind==='sequence');
   if(player.start!==0||player.loop||player.rate!==entry.info.rate)throw Error('序列设置回读失败。');
  }
  // getter 显示标题可以随资产引用刷新，规则节点、引脚及转换参数必须保持。
  const normalize=g=>({...g,nodes:g.nodes.map(({title,...node})=>node)});
  for(const name of Object.keys(graphs).filter(n=>!states.includes(n)))
   if(JSON.stringify(normalize(afterGraphs[name]))!==JSON.stringify(normalize(graphs[name])))throw Error('状态转换或其规则发生意外变化：'+name);
  if(JSON.stringify(hashes())!==JSON.stringify(protectedHashes))throw Error('保护资源哈希变化。');
  fs.writeFileSync(path.join(backup,'report.json'),JSON.stringify({complete:true,compiled:false,runtimeVerified:false,after,afterGraphs,changes,links,getters,protectedAssetCount:Object.keys(protectedHashes).length},null,2));
  console.log('原始 Jump_Start / Jump_End 已接回输出，均从第 0 秒播放；'+getters.length+' 个时间 getter 已同步绑定。\n备份及报告：'+backup+'\n未调用 UE 编译。');
 }catch(error){
  const rollback=[];
  for(const args of changes.reverse())try{await set(...args);}catch(e){rollback.push(String(e));}
  for(const args of links.reverse())try{await connect(...args);}catch(e){rollback.push(String(e));}
  fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),rollback},null,2));
  throw Error(String(error)+'\n回退记录：'+backup);
 }
}
main().catch(e=>{console.error(e);process.exitCode=1});
