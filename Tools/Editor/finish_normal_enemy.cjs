// 项目根执行 node Tools/Editor/finish_normal_enemy.cjs <阶段>；只装配独立资产，不启动 PIE 或 C++ 编译。
const fs=require('node:fs');
const {rpc,python,add,connect,setPin,folder:F,reportDir}=require('./assemble_normal_enemy.cjs');
const phase=process.argv[2];
const object=p=>p+'.'+p.split('/').pop();
const cls=p=>object(p)+'_C';
const create=(name,parentClass)=>rpc('create_blueprint',{assetPath:F+'/'+name,parentClass,onConflict:'error'});
const prop=(assetPath,propertyName,value)=>rpc('set_asset_property',{assetPath,propertyName,value});
const component=(assetPath,componentName,propertyName,value)=>rpc('set_blueprint_component_property',{assetPath,componentName,propertyName,value});
async function compile(assetPath){
 const r=await rpc('compile_blueprint',{assetPath});
 if(r.errors?.length || r.errors>0 || r.errorCount>0 || r.compiled===false)throw Error(JSON.stringify(r));
 await rpc('save_asset',{assetPath});
 console.log('COMPILED',assetPath,JSON.stringify(r));
}
async function main(){
if(phase==='animation'){
 const items=['Combo_Attack_01','Hit_F','Hit_B','Hit_L','Hit_R','Hit_Large_F','Hit_Large_B','Hit_Large_L','Hit_Large_R','Hit_Death','Hit_Large_Death'];
 for(const n of items){
  const assetPath=F+'/Animations/AM_Enemy_'+n;
  await rpc('create_anim_montage',{name:'AM_Enemy_'+n,packagePath:F+'/Animations',animSequencePath:F+'/Animations/AS_'+n+'_Seq',onConflict:'error'});
  await rpc('set_montage_slot',{assetPath,slotName:'DefaultSlot'});
  await rpc('set_montage_properties',{assetPath,blendIn:0.08,blendOut:0.12});
 }
 // 原片 60fps，第 9–18 帧包含首次拔刀斩的高速扫掠；其余时间保留前后摇。
 await rpc('add_anim_notify_state',{assetPath:F+'/Animations/AM_Enemy_Combo_Attack_01',notifyName:'EnemyMeleeWindow',notifyStateClass:'/Script/EscapeGame.ANS_MeleeWeaponDetection',triggerTime:9/60,duration:9/60,branchingPoint:true});
 await rpc('create_blendspace_1d',{name:'BS_Enemy_Locomotion',packagePath:F+'/Animations',skeletonPath:F+'/SKEL_Enemy_UE4',axisName:'Speed',axisMin:0,axisMax:500,onConflict:'error'});
 for(const [name,x] of [['AS_Idle_Seq',0],['AS_Run_Loop_F_0_Seq',500]])
  await rpc('add_blend_sample',{assetPath:F+'/Animations/BS_Enemy_Locomotion',animation:F+'/Animations/'+name,x});
 await rpc('create_anim_blueprint',{name:'ABP_Enemy_Katana',packagePath:F,skeletonPath:F+'/SKEL_Enemy_UE4',parentClass:'/Script/EscapeGame.CharacterAnimInstance',onConflict:'error'});
 const a=F+'/ABP_Enemy_Katana',g='AnimGraph';
 const graph=await rpc('read_blueprint_graph',{assetPath:a,graphName:g});
 const root=graph.nodes.find(n=>n.class==='AnimGraphNode_Root').id;
 const player=await add(a,g,'AnimGraphNode_BlendSpacePlayer');
 await setPin(a,g,player,'Node.BlendSpace',object(F+'/Animations/BS_Enemy_Locomotion'));
 const speed=await add(a,g,'GetVar',{variableName:'GroundSpeed'});
 const slot=await add(a,g,'AnimGraphNode_Slot');
 await setPin(a,g,slot,'Node.SlotName','DefaultSlot');
 await connect(a,g,speed,'GroundSpeed',player,'X');
 await connect(a,g,player,'Pose',slot,'Source');
 await connect(a,g,slot,'Pose',root,'Result');
 await compile(a);
}
if(phase==='decorator'){
 const a=F+'/BTD_EnemyCanAct';
 await create('BTD_EnemyCanAct','/Script/AIModule.BTDecorator_BlueprintBase');
 console.log(JSON.stringify(await rpc('override_function',{assetPath:a,functionName:'PerformConditionCheckAI',preferFunction:true})));
 const g='PerformConditionCheckAI';
 const graph=await rpc('read_blueprint_graph',{assetPath:a,graphName:g});
 fs.writeFileSync(reportDir+'/decorator-initial.json',JSON.stringify(graph,null,2));
 const entry=graph.nodes.find(n=>n.class==='K2Node_FunctionEntry').id;
 const result=graph.nodes.find(n=>n.class==='K2Node_FunctionResult').id;
 const cast=await add(a,g,'DynamicCast',{targetClass:'/Script/EscapeGame.EscapeMeleeEnemyCharacter'});
 const check=await add(a,g,'CallFunction',{functionName:'CanRunCombatActions',targetClass:'/Script/EscapeGame.EscapeMeleeEnemyCharacter'});
 await connect(a,g,entry,'then',cast,'execute');
 await connect(a,g,entry,'ControlledPawn',cast,'Object');
 await connect(a,g,cast,'then',result,'execute');
 await connect(a,g,cast,'AsEscape Melee Enemy Character',check,'self');
 await connect(a,g,check,'ReturnValue',result,'ReturnValue');
 // 非本角色不允许执行；失败路径使用独立的 false Return。
 const fail=await add(a,g,'Return');
 await connect(a,g,cast,'CastFailed',fail,'execute');
 await setPin(a,g,fail,'ReturnValue','false');
 await prop(a,'bCheckConditionOnlyBlackBoardChanges',false);
 await compile(a);
}
if(phase==='character'){
 await rpc('create_data_asset',{name:'DA_Enemy_Katana',packagePath:F,className:'/Script/EscapeGame.WeaponDefinition',onConflict:'error',properties:{WeaponMesh:object(F+'/SM_Enemy_Katana'),SheathMesh:object(F+'/SM_Enemy_Sheath'),AttachSocketName:'katana_weapon_01',SheathAttachSocketName:'katana_sheath_01'}});
 await create('BP_GA_EnemyMelee','/Script/EscapeGame.EscapeEnemyMeleeAbility');
 await prop(F+'/BP_GA_EnemyMelee','AttackMontage',object(F+'/Animations/AM_Enemy_Combo_Attack_01'));
 await compile(F+'/BP_GA_EnemyMelee');
 await create('BP_Enemy_Katana','/Script/EscapeGame.EscapeMeleeEnemyCharacter');
 const a=F+'/BP_Enemy_Katana';
 await component(a,'Mesh','SkeletalMeshAsset',object(F+'/SK_Enemy_UE4'));
 await component(a,'Mesh','AnimClass',cls(F+'/ABP_Enemy_Katana'));
 await component(a,'Mesh','RelativeLocation',{x:0,y:0,z:-90});
 await component(a,'Mesh','RelativeRotation',{pitch:0,yaw:-90,roll:0});
 await prop(a,'MeleeWeaponDefinition',object(F+'/DA_Enemy_Katana'));
 await component(a,'MeleeWeaponMesh','StaticMesh',object(F+'/SM_Enemy_Katana'));
 await component(a,'MeleeWeaponMesh','AttachSocketName','katana_weapon_01');
 await component(a,'MeleeSheathMesh','StaticMesh',object(F+'/SM_Enemy_Sheath'));
 await component(a,'MeleeSheathMesh','AttachSocketName','katana_sheath_01');
 await prop(a,'StartupAbilities',[cls(F+'/BP_GA_EnemyMelee')]);
 for(const [set,suffix] of [['NormalHitMontages','Hit'],['LargeHitMontages','Hit_Large']])
  for(const [dir,letter] of [['Front','F'],['Back','B'],['Left','L'],['Right','R']])
   await component(a,'StateMachineComp',set+'.'+dir,object(F+'/Animations/AM_Enemy_'+suffix+'_'+letter));
 await component(a,'StateMachineComp','NormalHitDeathMontage',object(F+'/Animations/AM_Enemy_Hit_Death'));
 await component(a,'StateMachineComp','LargeHitDeathMontage',object(F+'/Animations/AM_Enemy_Hit_Large_Death'));
 await compile(a);
}
if(phase==='behavior'){
 await python(`import unreal
tools=unreal.AssetToolsHelpers.get_asset_tools()
for src,name in [('/Game/AI/Normal/BB_Enemy_Base','BB_Enemy_Katana'),('/Game/AI/Normal/BP_EnemyAIController','BP_EnemyKatanaController')]:
 if unreal.EditorAssetLibrary.does_asset_exist('${F}/'+name): continue
 obj=tools.duplicate_asset(name,'${F}',unreal.load_asset(src))
 if not obj: raise RuntimeError('复制失败：'+name)
 unreal.EditorAssetLibrary.save_loaded_asset(obj)
print('CONTROLLER_BLACKBOARD_COPIED')`);
 const a=F+'/BT_Enemy_Katana';
 await rpc('create_behavior_tree',{name:'BT_Enemy_Katana',packagePath:F,blackboardPath:F+'/BB_Enemy_Katana',onConflict:'skip'});
 const before=await rpc('read_behavior_tree_graph',{assetPath:a,includeProperties:true});
 const existing=new Set();
 const collect=x=>{if(!x||typeof x!=='object')return;if(x.nodeName)existing.add(x.nodeName);for(const v of Object.values(x))collect(v)};
 collect(before.root);
 const node=async(nodeClass,parent,nodeName,properties={},blackboardKeys={})=>{
  if(existing.has(nodeName))return;
  return rpc('add_bt_node',{assetPath:a,nodeClass,parent,nodeName,properties,blackboardKeys});
 };
 await node('BTComposite_Selector','root','EnemyRoot');
 // UE 创建编辑器根时会套用默认黑板，需同时修正图节点与运行树。
 await python(`import unreal
bb=unreal.load_asset('${F}/BB_Enemy_Katana')
found=0
for o in unreal.ObjectIterator(unreal.Object):
 try:p=o.get_path_name()
 except (TypeError,AttributeError):continue
 if p.startswith('${F}/BT_Enemy_Katana.') and o.get_class() and o.get_class().get_name()=='BehaviorTreeGraphNode_Root':
  o.set_editor_property('BlackboardAsset',bb)
  found+=1
if found!=1:raise RuntimeError('行为树编辑器根不唯一')
print('ROOT_BLACKBOARD_BOUND')`);
 await rpc('set_behavior_tree_blackboard',{behaviorTreePath:a,blackboardPath:F+'/BB_Enemy_Katana'});
 await node('BTComposite_Sequence','EnemyRoot','Dead');
 await node('BTDecorator_Blackboard','Dead','IsDead',{FlowAbortMode:'Both',BasicOperation:'Set'},{BlackboardKey:'bIsdead'});
 await node('BTTask_Wait','Dead','WaitForDespawn',{WaitTime:10000,RandomDeviation:0});
 await node('BTComposite_Selector','EnemyRoot','AliveActions');
 await node(cls(F+'/BTD_EnemyCanAct'),'AliveActions','CanAct',{FlowAbortMode:'Both',bCheckConditionOnlyBlackBoardChanges:false});
 await node('BTComposite_Selector','AliveActions','Combat');
 await node('BTDecorator_Blackboard','Combat','HasTarget',{FlowAbortMode:'Both',BasicOperation:'Set'},{BlackboardKey:'TargetActor'});
 await node('BTComposite_Sequence','Combat','ChaseAndSlash');
 await node('BTTask_MoveTo','ChaseAndSlash','ApproachTarget',{AcceptableRadius:120,bReachTestIncludesAgentRadius:false,bReachTestIncludesGoalRadius:false,bObserveBlackboardValue:true},{BlackboardKey:'TargetActor'});
 await node('BTTask_RotateToFaceBBEntry','ChaseAndSlash','FaceTarget',{Precision:15},{BlackboardKey:'TargetActor'});
 await node('/Script/EscapeGame.BTTask_EnemyMeleeAttack','ChaseAndSlash','SingleSlash',{AttackAbilityClass:cls(F+'/BP_GA_EnemyMelee')});
 await node('BTTask_Wait','ChaseAndSlash','AttackInterval',{WaitTime:0.6,RandomDeviation:0});
 await node('BTTask_Wait','Combat','RetryDelay',{WaitTime:0.25,RandomDeviation:0});
 await node('BTComposite_Sequence','AliveActions','Patrol');
 await node('/Game/AI/Normal/BTT_FindRandomPatrolLocation.BTT_FindRandomPatrolLocation_C','Patrol','PickPatrolPoint',{}, {PatrolLocationKey:'PatrolLocation'});
 await node('BTTask_MoveTo','Patrol','MoveToPatrol',{AcceptableRadius:50},{BlackboardKey:'PatrolLocation'});
 await node('BTTask_Wait','Patrol','PatrolPause',{WaitTime:0.5,RandomDeviation:0.05});
 await node('BTTask_Wait','EnemyRoot','ControlledWait',{WaitTime:0.2,RandomDeviation:0});
 await prop(F+'/BP_EnemyKatanaController','EnemyBehaviorTree',object(a));
 await compile(F+'/BP_EnemyKatanaController');
 await prop(F+'/BP_Enemy_Katana','AIControllerClass',cls(F+'/BP_EnemyKatanaController'));
 await component(F+'/BP_Enemy_Katana','CharacterMovement','bOrientRotationToMovement',false);
 await component(F+'/BP_Enemy_Katana','CharacterMovement','bUseControllerDesiredRotation',true);
 await compile(F+'/BP_Enemy_Katana');
 const tree=await rpc('read_behavior_tree_graph',{assetPath:a,includeProperties:true});
 fs.writeFileSync(reportDir+'/final-behavior-tree.json',JSON.stringify(tree,null,2));
 console.log('BEHAVIOR_READY');
}
if(phase==='finalize'){
 const a=F+'/BP_Enemy_Katana';
 await component(a,'MeleeWeaponMesh','StaticMesh',object(F+'/SM_Enemy_Katana'));
 await component(a,'MeleeWeaponMesh','AttachSocketName','katana_weapon_01');
 await component(a,'MeleeSheathMesh','StaticMesh',object(F+'/SM_Enemy_Sheath'));
 await component(a,'MeleeSheathMesh','AttachSocketName','katana_sheath_01');
 await python(`import unreal
F='${F}'
for p in unreal.EditorAssetLibrary.list_assets(F+'/Animations',recursive=False,include_folder=False):
 a=unreal.load_asset(p)
 if isinstance(a,unreal.AnimSequence):
  if a.get_name() in ['AS_Idle_Seq','AS_Run_Loop_F_0_Seq']:a.set_editor_property('force_root_lock',True)
  else:a.set_editor_property('enable_root_motion',True)
  unreal.EditorAssetLibrary.save_loaded_asset(a)
 if isinstance(a,unreal.AnimMontage) and 'Death' in a.get_name():
  a.set_editor_property('enable_auto_blend_out',False)
  unreal.EditorAssetLibrary.save_loaded_asset(a)
print('ROOT_MOTION_AND_DEATH_SAVED')`);
 await compile(F+'/BP_Enemy_Katana');
}
if(!['animation','decorator','character','behavior','finalize'].includes(phase))
 throw Error('阶段必须为 animation / decorator / character / behavior / finalize；资产创建阶段仅运行一次。');
}
main().catch(e=>{fs.writeFileSync(reportDir+'/failure-finish-'+phase+'.txt',e.stack);console.error(e);process.exitCode=1});
