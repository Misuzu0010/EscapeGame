// 项目根运行；修正独立小怪巡逻，不改共享选点任务，不启动 PIE 或 C++ 构建。
const fs=require('node:fs');
const path=require('node:path');
const {rpc,python,connect,setPin,add,folder:F,reportDir}=require('./assemble_normal_enemy.cjs');
async function main(){
 if(process.argv[2]==='navigation'){
  await python(`import unreal
w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if w.get_path_name()!='/Game/Maps/BattleScene.BattleScene':raise RuntimeError('导航装配只适用 BattleScene')
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world():raise RuntimeError('请先结束 PIE')
print('BATTLE_SCENE_READY')`);
  await rpc('spawn_volume',{volumeType:'navmesh',label:'NavMeshBounds_EnemyDemo',location:{x:500,y:300,z:100},extent:{x:4000,y:4000,z:500},onConflict:'skip'});
  await python(`import unreal,json
w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
packages=[]
for a in unreal.GameplayStatics.get_all_actors_of_class(w,unreal.Actor):
 if isinstance(a,unreal.RecastNavMesh):
  a.set_editor_property('RuntimeGeneration',unreal.RuntimeGenerationType.DYNAMIC)
  packages.append(a.get_package())
 if isinstance(a,unreal.NavMeshBoundsVolume) and a.get_actor_label()=='NavMeshBounds_EnemyDemo':
  a.set_editor_property('bIsSpatiallyLoaded',False)
  packages.append(a.get_package())
if len(packages)!=2:raise RuntimeError('导航配置目标不唯一')
if any(not p.get_name().startswith('/Game/__ExternalActors__/Maps/BattleScene/') for p in packages):raise RuntimeError('拒绝保存整个地图：导航 Actor 必须使用独立外部包')
if not unreal.EditorLoadingAndSavingUtils.save_packages(packages,True):raise RuntimeError('导航外部 Actor 保存失败')
print('NAV_PACKAGES_SAVED='+json.dumps([p.get_name() for p in packages]))`);
  await rpc('rebuild_navigation',{});
  await python(`import unreal
w=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
packages=[a.get_package() for a in unreal.GameplayStatics.get_all_actors_of_class(w,unreal.RecastNavMesh)]
if not unreal.EditorLoadingAndSavingUtils.save_packages(packages,True):raise RuntimeError('导航数据保存失败')
print('NAV_DATA_SAVED')`);
  return;
 }
 const backup=path.join(reportDir,'patrol-before');
 fs.mkdirSync(backup,{recursive:true});
 for(const n of ['BT_Enemy_Katana','BP_Enemy_Katana']){
  const dst=path.join(backup,n+'.uasset');
  if(!fs.existsSync(dst))fs.copyFileSync('Content/AI/Normal/Katana/'+n+'.uasset',dst);
 }
 await python(`import unreal
source='/Game/AI/Normal/BTT_FindRandomPatrolLocation'
target='${F}/BTT_EnemyPatrolPoint'
if unreal.EditorAssetLibrary.does_asset_exist(target):raise RuntimeError('专用巡逻任务已存在，请先回读，禁止重复装配')
obj=unreal.AssetToolsHelpers.get_asset_tools().duplicate_asset('BTT_EnemyPatrolPoint','${F}',unreal.load_asset(source))
if not obj:raise RuntimeError('巡逻任务复制失败')
unreal.EditorAssetLibrary.save_loaded_asset(obj)
print('PATROL_TASK_COPIED')`);
 const a=F+'/BTT_EnemyPatrolPoint',g='EventGraph';
 const graph=await rpc('read_blueprint_graph',{assetPath:a,graphName:g,includeLinks:true});
 const random=graph.nodes.find(n=>n.pins.some(p=>p.name==='RandomLocation')).id;
 const valid=graph.nodes.find(n=>n.class==='K2Node_MacroInstance').id;
 const set=graph.nodes.find(n=>n.pins.some(p=>p.name==='NodeOwner')).id;
 const returns=graph.nodes.filter(n=>n.pins.some(p=>p.name==='bSuccess'));
 const success=returns.find(n=>n.pins.find(p=>p.name==='bSuccess').defaultValue==='true').id;
 const failure=returns.find(n=>n.id!==success).id;
 for(const n of graph.nodes.filter(n=>n.class==='K2Node_IfThenElse'))
  await rpc('delete_node',{assetPath:a,graphName:g,nodeId:n.id,deferCompile:true});
 // 显式执行一次导航随机查询，后续读取该次缓存结果，避免纯函数被多次重算。
 await setPin(a,g,random,'NodePurityOverride','Impure');
 const branch=await add(a,g,'Branch');
 await connect(a,g,valid,'Is Valid',random,'execute');
 await connect(a,g,random,'then',branch,'execute');
 await connect(a,g,random,'ReturnValue',branch,'Condition');
 await connect(a,g,branch,'then',set,'execute');
 await connect(a,g,branch,'else',failure,'execute');
 await connect(a,g,valid,'Is Not Valid',failure,'execute');
 const compiled=await rpc('compile_blueprint',{assetPath:a});
 if(!compiled.compiled || compiled.errors>0)throw Error(JSON.stringify(compiled));
 await rpc('save_asset',{assetPath:a});
 const tree=F+'/BT_Enemy_Katana';
 await rpc('remove_bt_node',{assetPath:tree,node:'PickPatrolPoint'});
 await rpc('add_bt_node',{assetPath:tree,nodeClass:a+'.BTT_EnemyPatrolPoint_C',parent:'Patrol',index:0,nodeName:'PickPatrolPoint',properties:{PatrolRadius:1000},blackboardKeys:{PatrolLocationKey:'PatrolLocation'}});
 const r=await rpc('read_blueprint_graph',{assetPath:a,graphName:g,includeLinks:true});
 fs.writeFileSync(path.join(reportDir,'patrol-final-graph.json'),JSON.stringify(r,null,2));
 const t=await rpc('read_behavior_tree_graph',{assetPath:tree,includeProperties:true});
 fs.writeFileSync(path.join(reportDir,'patrol-final-tree.json'),JSON.stringify(t,null,2));
 console.log('PATROL_READY',JSON.stringify(compiled));
}
main().catch(e=>{console.error(e);process.exitCode=1});
