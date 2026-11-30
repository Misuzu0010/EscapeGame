// 项目根运行 node Tools/Editor/assemble_normal_enemy.cjs <阶段>。
// 仅操作独立小怪资产；通过现有 Editor Bridge 执行并记录每次调用，不启动 C++ 构建或 PIE。
const fs = require('node:fs');
const path = require('node:path');
const {rpc: bridge, project} = require('./configure_yuno_jump_start.cjs');
const folder = '/Game/AI/Normal/Katana';
const reportDir = path.join(project, 'Saved/UE_MCP_Bridge/normal-enemy-20261112');
const phase = process.argv[2];
fs.mkdirSync(reportDir, {recursive:true});
async function rpc(method, params) {
  const result = await bridge(method, params);
  fs.appendFileSync(path.join(reportDir, 'calls.jsonl'), JSON.stringify({phase,method,params,result})+'\n');
  return result;
}
async function python(code) {
  const result = await rpc('execute_python', {code});
  if (result.logErrorCount) throw Error(result.output);
  console.log(result.output);
  return result;
}
const add = async (assetPath,graphName,nodeClass,nodeParams={}) => {
  const r=await rpc('add_node',{assetPath,graphName,nodeClass,nodeParams,deferCompile:true});
  return r.nodeId;
};
const connect = async (assetPath,graphName,sourceNodeId,sourcePinName,targetNodeId,targetPinName) =>
  rpc('connect_pins',{assetPath,graphName,sourceNodeId,sourcePinName,targetNodeId,targetPinName,deferCompile:true});
const setPin = async (assetPath,graphName,nodeId,pinName,value) =>
  rpc('set_node_property',{assetPath,graphName,nodeId,propertyName:pinName,value:String(value),deferCompile:true});
async function main() {
if (phase === 'assets') {
 throw Error('旧备份加载路径已禁用：必须先恢复原骨架依赖，再使用 assets-v2。');
}
if (phase === 'assets-v2') {
 await python(`import unreal,json
tools=unreal.AssetToolsHelpers.get_asset_tools()
source='/Game/ThirdPerson/KatanaDemo/Mannequin/Character/Mesh/'
for original,name in [('UE4_Mannequin_Skeleton','SKEL_Enemy_UE4'),('SK_Mannequin','SK_Enemy_UE4'),('Katana_sword','SM_Enemy_Katana'),('Katana_sheath','SM_Enemy_Sheath')]:
 p='${folder}/'+name
 obj=unreal.load_asset(p) if unreal.EditorAssetLibrary.does_asset_exist(p) else tools.duplicate_asset(name,'${folder}',unreal.load_asset(source+original))
 if not obj: raise RuntimeError('复制失败：'+p)
 unreal.EditorAssetLibrary.save_loaded_asset(obj)
old='/Game/临时目录/Demo/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton'
if unreal.EditorAssetLibrary.does_asset_exist(old): raise RuntimeError('旧引用位置已存在资产，禁止覆盖')
alias=tools.duplicate_asset('UE4_Mannequin_Skeleton','/Game/临时目录/Demo/Mannequin/Character/Mesh',unreal.load_asset('${folder}/SKEL_Enemy_UE4'))
if not alias: raise RuntimeError('临时骨架依赖创建失败')
unreal.EditorAssetLibrary.save_loaded_asset(alias)
print('DEPENDENCIES_READY')`);
 await rpc('set_asset_property',{assetPath:folder+'/SK_Enemy_UE4',propertyName:'Skeleton',value:folder+'/SKEL_Enemy_UE4.SKEL_Enemy_UE4'});
 await python(`import unreal,json,os
root='${folder}'
backup=unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())+'Saved/UE_MCP_Bridge/thirdperson-migration-20261110/backup/Content/Katana_Animations/Animations/Sequence/'
names=['AS_Idle_Seq','AS_Run_Loop_F_0_Seq','AS_Combo_Attack_01_Seq','AS_Hit_F_Seq','AS_Hit_B_Seq','AS_Hit_L_Seq','AS_Hit_R_Seq','AS_Hit_Large_F_Seq','AS_Hit_Large_B_Seq','AS_Hit_Large_L_Seq','AS_Hit_Large_R_Seq','AS_Hit_Death_Seq','AS_Hit_Large_Death_Seq']
normal_enemy_source_refs=[]
out=[]
for name in names:
 files=[os.path.join(d,name+'.uasset') for d,_,fs in os.walk(backup) if name+'.uasset' in fs]
 if len(files)!=1: raise RuntimeError('来源不唯一：'+name)
 pkg=unreal.load_package(files[0])
 src=next(o for o in unreal.ObjectIterator(unreal.AnimSequence) if o.get_outer()==pkg)
 normal_enemy_source_refs.append(src)
 if not src.get_skeleton(): raise RuntimeError('原骨架依赖没有恢复：'+name)
 p=root+'/Animations/'+name
 if unreal.EditorAssetLibrary.does_asset_exist(p):
  dst=unreal.load_asset(p)
 else:
  dst=unreal.AssetToolsHelpers.get_asset_tools().duplicate_asset(name,root+'/Animations',src)
 if not dst: raise RuntimeError('动画复制失败：'+name)
 unreal.AnimationLibrary.remove_all_animation_notify_tracks(dst)
 unreal.EditorAssetLibrary.save_loaded_asset(dst)
 tracks=unreal.AnimationLibrary.get_animation_track_names(dst)
 poses=[str(unreal.AnimationLibrary.get_bone_pose_for_frame(dst,b,0,False)) for b in ['root','hand_r','katana_weapon_01']]
 out.append(dict(path=p,source=files[0],skeleton=dst.get_skeleton().get_path_name(),length=dst.get_play_length(),tracks=len(tracks),poses=poses))
print('ANIMATIONS_V2='+json.dumps(out))`);
 for(const name of ['AS_Idle_Seq','AS_Run_Loop_F_0_Seq','AS_Combo_Attack_01_Seq','AS_Hit_F_Seq','AS_Hit_B_Seq','AS_Hit_L_Seq','AS_Hit_R_Seq','AS_Hit_Large_F_Seq','AS_Hit_Large_B_Seq','AS_Hit_Large_L_Seq','AS_Hit_Large_R_Seq','AS_Hit_Death_Seq','AS_Hit_Large_Death_Seq'])
  await rpc('set_asset_property',{assetPath:folder+'/Animations/'+name,propertyName:'Skeleton',value:folder+'/SKEL_Enemy_UE4.SKEL_Enemy_UE4'});
 // 临时源仅留在内存，不保存备份包；移除本工具创建的原路径依赖之前先解除引用。
 const sourceResult=await python("import json\nprint('SOURCE_PATHS='+json.dumps([s.get_path_name() for s in normal_enemy_source_refs]))");
 const sourcePaths=JSON.parse(sourceResult.output.split(/\r?\n/).find(x=>x.startsWith('SOURCE_PATHS=')).slice(13));
 for(const assetPath of sourcePaths)
  await rpc('set_asset_property',{assetPath,propertyName:'Skeleton',value:folder+'/SKEL_Enemy_UE4.SKEL_Enemy_UE4',save:false});
 await python(`import unreal
old='/Game/临时目录/Demo/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton'
if unreal.EditorAssetLibrary.find_package_referencers_for_asset(old,False): raise RuntimeError('临时骨架仍被正式资产引用，保留供排查')
normal_enemy_source_refs=[]
if not unreal.EditorAssetLibrary.delete_asset(old): raise RuntimeError('本工具创建的临时依赖清理失败')
print('SOURCE_ALIAS_CLEANED')`);
 return;
}
throw Error('阶段必须为 assets-v2；原始资产装配已完成时不要重复加载备份。');
}
module.exports={rpc,python,add,connect,setPin,folder,reportDir};
if(require.main===module)main().catch(e=>{fs.writeFileSync(path.join(reportDir,'failure-'+phase+'.txt'),e.stack||String(e));console.error(e.message);process.exitCode=1});
