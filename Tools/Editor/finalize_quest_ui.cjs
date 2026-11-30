// 保存任务界面绑定与按钮图，并回读实际资产设置。
const fs=require('node:fs');
const {rpc,project,report,row,journal,tracker,objective}=require('./assemble_quest_ui.cjs');
async function main(){
 const tree=await rpc('read_widget_tree',{assetPath:journal});
 for(const widgetName of ['Text_QuestListEmpty','Text_QuestListEmptyHint'])
  if(JSON.stringify(tree.widgetTree).includes('"'+widgetName+'"')) await rpc('remove_widget',{assetPath:journal,widgetName});
 await rpc('execute_python',{code:`import unreal,json\nfor path,prop,value in [('${journal}','QuestRowClass','${row}'),('${tracker}','QuestObjectiveRowClass','${objective}')]:\n bp=unreal.load_asset(path)\n cdo=unreal.get_default_object(bp.generated_class())\n cdo.set_editor_property(prop,unreal.load_class(None,value+'.'+value.rsplit('/',1)[-1]+'_C'))\n unreal.EditorAssetLibrary.save_loaded_asset(bp)\nbp=unreal.load_asset('${journal}')\nunreal.get_default_object(bp.generated_class()).set_editor_property('is_focusable',True)\nunreal.EditorAssetLibrary.save_loaded_asset(bp)\nprint('动态行类型和日志焦点已配置')`});
 // UMG 属性保存会同步生成已连接的 Widget 蓝图，不调用 C++ 构建。
 for(const [assetPath,widgetName] of [[row,'SizeBox_QuestListRow'],[journal,'Overlay_QuestJournalRoot']]){
  const result=await rpc('set_widget_property',{assetPath,widgetName,propertyName:'RenderOpacity',value:'1'});
  console.log(assetPath,result.saved);
 }
 for(const assetPath of [objective,tracker,row,journal,'/Game/UI/Inventory/WBP_HUD']){
  for(const method of ['read_widget_tree','check_widget_structure']){
   const r=await rpc(method,{assetPath});
   fs.writeFileSync(report+'/'+assetPath.split('/').pop()+'-'+method+'.json',JSON.stringify(r,null,2));
   console.log(method,assetPath,JSON.stringify(r).slice(0,220));
  }
 }
 await rpc('open_asset',{assetPath:journal});
 const shot=await rpc('capture_screenshot',{filename:project+'/Saved/QuestUI/journal-designer.png',target:'window'});
 console.log(JSON.stringify(shot));
}
main().catch(e=>{console.error(e);process.exitCode=1;});
