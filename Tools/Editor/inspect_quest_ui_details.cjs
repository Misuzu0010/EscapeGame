// 读取布局、样式与 HUD 初始化连接。
const fs=require('node:fs');
const {rpc,project}=require('./configure_yuno_jump_start.cjs');
async function main(){
 for(const [name,assetPath,widgetName] of [
  ['tracker','/Game/UI/Quest/QuestTrack/WBP_QuestTracker','SizeBox_QuestTrackerDisplay'],
  ['journal','/Game/UI/Quest/QuestJournal/WBP_QuestJournal','SizeBox_418'],
  ['row','/Game/UI/Quest/QuestJournal/WBP_QuestRow','SizeBox_QuestListRow'],
  ['hud','/Game/UI/Inventory/WBP_HUD','QuestTrackWidget']]){
  try{const r=await rpc('get_widget_properties',{assetPath,widgetName,includeSubtree:true});fs.writeFileSync(project+'/Saved/QuestUI/Before/'+name+'-properties.json',JSON.stringify(r,null,2));console.log(name,JSON.stringify(r).length);}catch(e){console.log(name,e.message);}
 }
 for(const [name,assetPath] of [['controller','/Game/ThirdPerson/Blueprints/BP_ThirdPersonPlayerController'],['hud','/Game/UI/Inventory/WBP_HUD']]){
  const r=await rpc('read_blueprint_graph',{assetPath,graphName:'EventGraph',includeLinks:true,limit:300});
  fs.writeFileSync(project+'/Saved/QuestUI/Before/'+name+'-graph.json',JSON.stringify(r,null,2));console.log(name,r.nodeCount);
 }
}
main().catch(e=>{console.error(e);process.exitCode=1;});
