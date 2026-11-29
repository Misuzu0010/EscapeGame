// 项目根运行：node Tools/Editor/configure_yuno_directional_jump.cjs
// 用方向 BlendSpace 接管原起跳/落地姿势，并让接跑等待落地段；不编译。
const fs = require('node:fs');
const path = require('node:path');
const {rpc,read,set,project,asset} = require('./configure_yuno_jump_start.cjs');
const {python,blendPaths} = require('./configure_player_action_assets.cjs');
const marker = '八向跳跃接入 2026-11-12';
const add = (graphName,nodeClass,nodeParams={}) => rpc('add_node',{assetPath:asset,graphName,nodeClass,nodeParams,deferCompile:true});
const connect = (graphName,sourceNodeId,sourcePin,targetNodeId,targetPin,breakExistingTarget=false) => rpc('connect_pins',{assetPath:asset,graphName,sourceNodeId,sourcePin,targetNodeId,targetPin,breakExistingTarget,deferCompile:true});
const remove = (graphName,nodeId) => rpc('delete_node',{assetPath:asset,graphName,nodeId,deferCompile:true});

async function main() {
  await python(`import unreal,json
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): raise RuntimeError('请先停止 PIE。')
if '${asset}' in [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]: raise RuntimeError('AnimBP 有未保存修改。')
for p in ${JSON.stringify(blendPaths)}:
 if not unreal.load_asset(p): raise RuntimeError('请先运行动作资源装配：'+p)
print('ACTION_RESULT='+json.dumps(dict(ready=True)))`);
  const graphs = {};
  for (const name of ['Jump_Start','Jump_End','Jump_End->Run_Loop','Jump_End->Run_End']) {
    graphs[name] = await read(name);
    if (graphs[name].hasMore) throw new Error('图读取不完整：'+name);
  }
  if (graphs.Jump_Start.nodes.some(n=>n.comment===marker)) {
    console.log('方向跳跃已装配，保留现有调整。'); return;
  }
  const originals = ['Jump_Start','Jump_End'].map(g=>{
    const player = graphs[g].nodes.filter(n=>n.class==='AnimGraphNode_SequencePlayer');
    const output = graphs[g].nodes.find(n=>n.class==='AnimGraphNode_StateResult');
    if (player.length!==1 || !output || !output.pins[0].linkedTo.some(n=>n.nodeId===player[0].id)) throw new Error('原跳跃源图结构已变化：'+g);
    return {graph:g,player:player[0],output};
  });
  const startInfo=await python(`import unreal,json
bp=unreal.load_asset('${asset}')
g=unreal.BlueprintEditorLibrary.find_graph(bp,'Jump_Start')
p=[n for n in unreal.ObjectIterator(unreal.AnimGraphNode_SequencePlayer) if n.get_outer()==g][0].get_editor_property('node')
print('ACTION_RESULT='+json.dumps(dict(phase=p.get_editor_property('start_position')/p.get_editor_property('sequence').get_play_length())))`);
  const backup=path.join(project,'Saved/UE_MCP_Bridge','directional-jump-'+Date.now());
  fs.mkdirSync(backup,{recursive:true});
  const disk=path.join(project,'Content/ThirdPerson/AnimationAsset/ABP_Final_Samurai.uasset');
  fs.copyFileSync(disk,path.join(backup,'ABP_Final_Samurai.uasset'));
  fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify(graphs,null,2));
  const added=[];
  const outputs=[];
  const rebound=[];
  const getterRows=await rpc('search_blueprint_nodes',{assetPath:asset,nodeClasses:['K2Node_AnimGetter'],includeNestedGraphs:true,authoredOnly:true,limit:200});
  if(getterRows.hasMore)throw Error('getter 列表不完整。');
  const savedGetters=[];
  try {
    for(let i=0;i<originals.length;i++) {
      const {graph,player,output}=originals[i];
      const node=await add(graph,'AnimGraphNode_BlendSpacePlayer');
      added.push([graph,node.nodeId]);
      await set(graph,node.nodeId,'Node.BlendSpace',blendPaths[i]);
      await set(graph,node.nodeId,'Node.bLoop',false);
      // 保留原地起跳的既有起播相位；方向原片长度不同，按相同比例进入空中姿势。
      await set(graph,node.nodeId,'Node.StartPosition',i===0 ? startInfo.phase : 0);
      await set(graph,node.nodeId,'NodeComment',marker);
      const speed=await add(graph,'CallFunction',{functionName:'SelectFloat',targetClass:'/Script/Engine.KismetMathLibrary'});
      const moving=await add(graph,'GetVar',{variableName:'bShouldMove'});
      const angle=await add(graph,'GetVar',{variableName:'LocomotionAngle'});
      added.push([graph,speed.nodeId],[graph,moving.nodeId],[graph,angle.nodeId]);
      await set(graph,speed.nodeId,'A',500);
      await set(graph,speed.nodeId,'B',0);
      await connect(graph,moving.nodeId,'bShouldMove',speed.nodeId,'bPickA');
      await connect(graph,speed.nodeId,'ReturnValue',node.nodeId,'X');
      await connect(graph,angle.nodeId,'LocomotionAngle',node.nodeId,'Y');
      await connect(graph,node.nodeId,'Pose',output.id,'Result',true);
      outputs.push({graph,output:output.id,old:player.id,new:node.nodeId});
      // getter 保存的是节点对象引用，必须同步换成新播放器，不能继续读已断开的原序列。
      const paths=await python(`import unreal,json
bp=unreal.load_asset('${asset}')
g=unreal.BlueprintEditorLibrary.find_graph(bp,'${graph}')
old=[n for n in unreal.ObjectIterator(unreal.AnimGraphNode_SequencePlayer) if n.get_outer()==g][0]
new=[n for n in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer) if n.get_outer()==g][0]
print('ACTION_RESULT='+json.dumps(dict(old=old.get_path_name(),new=new.get_path_name())))`);
      for(const row of getterRows.nodes) {
        const prop=await rpc('read_node_property',{assetPath:asset,graphName:row.graphSelector,nodeId:row.nodeId,propertyName:'SourceNode'});
        if(prop.value.includes("'"+paths.old+"'")) {
          savedGetters.push({graph:row.graphSelector,nodeId:row.nodeId,value:prop.value});
          const value="/Script/AnimGraph.AnimGraphNode_BlendSpacePlayer'"+paths.new+"'";
          await set(row.graphSelector,row.nodeId,'SourceNode',value);
          rebound.push({graph:row.graphSelector,nodeId:row.nodeId,value});
        }
      }
      originals[i].newPath=paths.new;
    }
    for(const graph of ['Jump_End->Run_Loop','Jump_End->Run_End']) {
      const output=graphs[graph].nodes.find(n=>n.class==='AnimGraphNode_TransitionResult');
      const originalLink=output.pins.find(p=>p.name==='bCanEnterTransition').linkedTo;
      if(originalLink.length!==1)throw Error('原落地出口结构不符。');
      const getter=await add(graph,'K2Node_AnimGetter',{functionName:'GetInstanceAssetPlayerTimeFromEnd',targetClass:'/Script/Engine.AnimInstance'});
      added.push([graph,getter.nodeId]);
      await set(graph,getter.nodeId,'SourceNode',"/Script/AnimGraph.AnimGraphNode_BlendSpacePlayer'"+originals[1].newPath+"'");
      await set(graph,getter.nodeId,'SourceAnimBlueprint',"/Script/Engine.AnimBlueprint'"+asset+'.ABP_Final_Samurai'+"'");
      await set(graph,getter.nodeId,'GetterClass',"/Script/CoreUObject.Class'/Script/EscapeGame.CharacterAnimInstance'");
      const less=await add(graph,'CallFunction',{functionName:'Less_DoubleDouble',targetClass:'/Script/Engine.KismetMathLibrary'});
      const both=await add(graph,'CallFunction',{functionName:'BooleanAND',targetClass:'/Script/Engine.KismetMathLibrary'});
      added.push([graph,less.nodeId],[graph,both.nodeId]);
      await set(graph,less.nodeId,'B',.1);
      await connect(graph,getter.nodeId,'ReturnValue',less.nodeId,'A');
      await connect(graph,originalLink[0].nodeId,originalLink[0].pin,both.nodeId,'A');
      await connect(graph,less.nodeId,'ReturnValue',both.nodeId,'B');
      await connect(graph,both.nodeId,'ReturnValue',output.id,'bCanEnterTransition',true);
      outputs.push({graph,output:output.id,pin:'bCanEnterTransition',old:originalLink[0].nodeId,oldPin:originalLink[0].pin,new:both.nodeId});
    }
    const after={};
    for(const graph of Object.keys(graphs))after[graph]=await read(graph);
    for(const item of outputs) {
      if(!after[item.graph].nodes.find(n=>n.id===item.output)?.pins.find(p=>p.name===(item.pin||'Result'))?.linkedTo.some(p=>p.nodeId===item.new)) throw Error('源图接线回读失败。');
    }
    fs.writeFileSync(path.join(backup,'after.json'),JSON.stringify({after,rebound,compiled:false},null,2));
    console.log('已保存方向起跳与落地接跑；四向原片插值覆盖八向。\n落地接跑/停步出口增加剩余时间门禁；原地起跳、再次起跳和眩晕入口保留。\n备份：'+backup+'\n请手动编译并保存 ABP_Final_Samurai 后验收。');
  } catch(error) {
    const rollback=[];
    for(const item of outputs.reverse()) {
      try{await connect(item.graph,item.old,item.oldPin||'Pose',item.output,item.pin||'Result',true);}catch(e){rollback.push(String(e));}
    }
    // 先还原 getter，再移除本次节点，保留用户原图。
    for(const item of savedGetters.reverse())try{await set(item.graph,item.nodeId,'SourceNode',item.value);}catch(e){rollback.push(String(e));}
    for(const [graph,nodeId]of added.reverse())try{await remove(graph,nodeId);}catch(e){rollback.push(String(e));}
    fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),rollback},null,2));
    throw new Error(String(error)+'\n恢复报告：'+backup);
  }
}
if(require.main===module)main().catch(e=>{console.error(e.message);process.exitCode=1});
