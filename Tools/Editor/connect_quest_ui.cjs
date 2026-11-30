// 按钮与选中态仅调用现有 C++ 接口，事件驱动，不给任务界面增加 Tick。
const fs=require('node:fs');
const {rpc,project,report,row,journal}=require('./assemble_quest_ui.cjs');
const phase=process.argv[2];
const base=assetPath=>({assetPath,graphName:'EventGraph'});
async function add(assetPath,nodeClass,nodeParams={},x=0,y=0){
 const r=await rpc('add_node',{...base(assetPath),nodeClass,nodeParams,posX:x,posY:y,deferCompile:true});
 console.log(nodeClass,r.nodeId,JSON.stringify(r.pins));return r.nodeId;
}
const link=(assetPath,sourceNodeId,sourcePinName,targetNodeId,targetPinName)=>rpc('connect_pins',{...base(assetPath),sourceNodeId,sourcePinName,targetNodeId,targetPinName,deferCompile:true});
const pin=(assetPath,nodeId,propertyName,value)=>rpc('set_node_property',{...base(assetPath),nodeId,propertyName,value:String(value),deferCompile:true});
// 只删除本工具记录的节点，重跑时保留用户自行添加的图表逻辑。
async function clearRecorded(assetPath,files){
 const graph=await rpc('read_blueprint_graph',{...base(assetPath),limit:1000});
 if(graph.hasMore) throw Error('图表节点超过读取上限，停止修改。');
 const ids=new Set(graph.nodes.map(n=>n.nodeId ?? n.id));
 const removed=new Set();
 for(const file of files){
  const record=report+'/'+file;
  if(!fs.existsSync(record)) continue;
  for(const id of Object.values(JSON.parse(fs.readFileSync(record,'utf8')))){
   if(typeof id==='string' && ids.has(id) && !removed.has(id)){
    await rpc('delete_node',{...base(assetPath),nodeId:id,deferCompile:true});removed.add(id);
   }
  }
 }
}
async function main(){
 if(phase==='selected'){
  await clearRecorded(row,['selected-nodes.json']);
  const event=await add(row,'K2Node_Event',{eventName:'BP_ApplySelectedState',eventClass:'/Script/EscapeGame.QuestListRowWidget'},0,650);
  const branch=await add(row,'K2Node_IfThenElse',{},300,650);
  const image=await add(row,'K2Node_VariableGet',{variableName:'Image_SelectedBackground'},300,950);
  const show=await add(row,'K2Node_CallFunction',{functionName:'SetRenderOpacity',targetClass:'/Script/UMG.Widget'},600,600);
  const hide=await add(row,'K2Node_CallFunction',{functionName:'SetRenderOpacity',targetClass:'/Script/UMG.Widget'},600,830);
  await pin(row,show,'InOpacity','1');await pin(row,hide,'InOpacity','0');
  await link(row,event,'then',branch,'execute');await link(row,event,'bSelected',branch,'Condition');
  await link(row,branch,'then',show,'execute');await link(row,branch,'else',hide,'execute');
  await link(row,image,'Image_SelectedBackground',show,'self');await link(row,image,'Image_SelectedBackground',hide,'self');
  fs.writeFileSync(report+'/selected-nodes.json',JSON.stringify({event,branch,image,show,hide}));
 }else if(phase==='close'){
  await clearRecorded(journal,['close-nodes.json','close-public-interface-nodes.json']);
  const event=await add(journal,'K2Node_ComponentBoundEvent',{componentName:'Button_CloseJournal',delegateName:'OnClicked'},0,650);
  const owner=await add(journal,'K2Node_CallFunction',{functionName:'GetOwningPlayer',targetClass:'/Script/UMG.UserWidget'},0,950);
  const call=(functionName,targetClass,x)=>add(journal,'K2Node_CallFunction',{functionName,targetClass},x,650);
  const hide=await call('HideQuestJournal','/Script/EscapeGame.QuestJournalWidget',300);
  const mode=await call('SetInputMode_GameOnly','/Script/UMG.WidgetBlueprintLibrary',600);
  const move=await call('SetIgnoreMoveInput','/Script/Engine.Controller',950);
  const look=await call('SetIgnoreLookInput','/Script/Engine.Controller',1250);
  const cursor=await call('SetBoolPropertyByName','/Script/Engine.KismetSystemLibrary',1550);
  await pin(journal,move,'bNewMoveInput','false');await pin(journal,look,'bNewLookInput','false');
  await pin(journal,cursor,'PropertyName','bShowMouseCursor');await pin(journal,cursor,'Value','false');
  let previous=event;
  for(const id of [hide,mode,move,look,cursor]){await link(journal,previous,'then',id,'execute');previous=id;}
  for(const [id,targetPin] of [[mode,'PlayerController'],[move,'self'],[look,'self'],[cursor,'Object']])await link(journal,owner,'ReturnValue',id,targetPin);
  fs.writeFileSync(report+'/close-public-interface-nodes.json',JSON.stringify({event,owner,hide,mode,move,look,cursor},null,2));
 }else throw Error('阶段：selected / close');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
