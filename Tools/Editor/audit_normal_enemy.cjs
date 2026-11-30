// 只回读本轮装配结果并写审计快照；不启动编译、PIE 或测试。
const fs=require('node:fs');
const path=require('node:path');
const crypto=require('node:crypto');
const {rpc,python,folder:F,reportDir}=require('./assemble_normal_enemy.cjs');
async function main(){
 const result=await python(`import unreal,json
F='${F}'
def asset(p):
 a=unreal.load_asset(p)
 if not a:raise RuntimeError('资产缺失：'+p)
 return a
def cdo(name):return unreal.get_default_object(unreal.load_class(None,F+'/'+name+'.'+name+'_C'))
c=cdo('BP_Enemy_Katana');m=c.get_editor_property('Mesh');s=c.get_editor_property('StateMachineComp')
w=asset(F+'/DA_Enemy_Katana');a=cdo('BP_GA_EnemyMelee');ctrl=cdo('BP_EnemyKatanaController')
report=dict(assets=list(unreal.EditorAssetLibrary.list_assets(F,True,False)),mesh=m.get_editor_property('skeletal_mesh_asset').get_path_name(),anim_class=m.get_editor_property('anim_class').get_path_name(),mesh_location=str(m.get_editor_property('relative_location')),mesh_rotation=str(m.get_editor_property('relative_rotation')),controller=c.get_editor_property('AIControllerClass').get_path_name(),behavior_tree=ctrl.get_editor_property('EnemyBehaviorTree').get_path_name(),startup_abilities=[v.get_path_name() for v in c.get_editor_property('StartupAbilities')],weapon=c.get_editor_property('MeleeWeaponDefinition').get_path_name(),weapon_socket=str(w.get_editor_property('AttachSocketName')),sheath_socket=str(w.get_editor_property('SheathAttachSocketName')),attack_attributes=c.get_editor_property('AbilityAttributeSet').get_editor_property('AttackPower').export_text(),damage_multiplier=a.get_editor_property('DamageMultiplier'),attack_range=a.get_editor_property('AttackRange'),posture_damage=a.get_editor_property('PostureDamage'),hit_duration=s.get_editor_property('HitReactionDuration'),normal_hit=str(s.get_editor_property('NormalHitMontages')),large_hit=str(s.get_editor_property('LargeHitMontages')),normal_death=s.get_editor_property('NormalHitDeathMontage').get_path_name(),large_death=s.get_editor_property('LargeHitDeathMontage').get_path_name())
animations=[]
for p in report['assets']:
 obj=asset(p)
 if isinstance(obj,unreal.AnimSequence):animations.append(dict(path=p,skeleton=obj.get_skeleton().get_path_name(),duration=obj.get_play_length(),tracks=len(unreal.AnimationLibrary.get_animation_track_names(obj)),root_motion=obj.get_editor_property('enable_root_motion'),root_lock=obj.get_editor_property('force_root_lock')))
report['animations']=animations
report['dirty_content']=[p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
report['temporary_alias_exists']=unreal.EditorAssetLibrary.does_asset_exist('/Game/临时目录/Demo/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton')
print('AUDIT='+json.dumps(report))
`);
 const report=JSON.parse(result.output.split(/\r?\n/).find(x=>x.startsWith('AUDIT=')).slice(6));
 fs.writeFileSync(path.join(reportDir,'final-assembly.json'),JSON.stringify(report,null,2));
 for(const [asset,graphName] of [['ABP_Enemy_Katana','AnimGraph'],['BTD_EnemyCanAct','PerformConditionCheckAI']]){
  const r=await rpc('read_blueprint_graph',{assetPath:F+'/'+asset,graphName,includeLinks:true});
  fs.writeFileSync(path.join(reportDir,'final-'+asset+'.json'),JSON.stringify(r,null,2));
 }
 const tree=await rpc('read_behavior_tree_graph',{assetPath:F+'/BT_Enemy_Katana',includeProperties:true});
 fs.writeFileSync(path.join(reportDir,'final-behavior-tree.json'),JSON.stringify(tree,null,2));
 const montage=await rpc('read_anim_montage',{assetPath:F+'/Animations/AM_Enemy_Combo_Attack_01'});
 fs.writeFileSync(path.join(reportDir,'final-attack-montage.json'),JSON.stringify(montage,null,2));
 const base=JSON.parse(fs.readFileSync(path.join(reportDir,'protected-before.json'),'utf8'));
 const changed=[];
 for(const [file,hash] of Object.entries(base)){
  const actual=crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
  if(actual!==hash)changed.push(file);
 }
 const hashes={checked:Object.keys(base).length,changed};
 fs.writeFileSync(path.join(reportDir,'final-protected-hashes.json'),JSON.stringify(hashes,null,2));
 console.log(JSON.stringify({assets:report.assets.length,animations:report.animations.length,dirtyContent:report.dirty_content,temporaryAliasExists:report.temporary_alias_exists,blackboard:tree.blackboardAsset,hashes}));
}
main().catch(e=>{console.error(e);process.exitCode=1});
