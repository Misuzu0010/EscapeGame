// 重装任务界面。只修改 UI 资产和显示连接；不启动 C++ 构建、PIE 或任务规则。
const fs = require('node:fs');
const path = require('node:path');
const {rpc: bridge, project} = require('./configure_yuno_jump_start.cjs');
const report = path.join(project, 'Saved/QuestUI/Assembly');
fs.mkdirSync(report, {recursive:true});
const Q = '/Game/UI/Quest';
const tracker = Q+'/QuestTrack/WBP_QuestTracker';
const objective = Q+'/QuestTrack/WBP_QuestObjectiveRow';
const journal = Q+'/QuestJournal/WBP_QuestJournal';
const row = Q+'/QuestJournal/WBP_QuestRow';
const hud = '/Game/UI/Inventory/WBP_HUD';
const phase = process.argv[2];
async function rpc(method, params) {
  const result = await bridge(method, params);
  fs.appendFileSync(path.join(report,'calls.jsonl'),JSON.stringify({phase,method,params,result})+'\n');
  if(result.logErrorCount) throw Error(result.output);
  if(result.saved === false) throw Error(JSON.stringify(result));
  if(result.failed > 0) throw Error(JSON.stringify(result));
  return result;
}
const node=(widgetClass,widgetName,properties={},children=[])=>({widgetClass,widgetName,properties:{Visibility:'SelfHitTestInvisible',...properties},children});
const rect=(x,y,w,h,z=0)=>({'slot.position':`${x},${y}`,'slot.size':`${w},${h}`,'slot.zOrder':z});
const font=(size,bold=false)=>`(FontObject="/Engine/EngineFonts/Roboto.Roboto",TypefaceFontName="${bold?'Bold':'Regular'}",Size=${size})`;
const color=(r,g,b,a=1)=>`(SpecifiedColor=(R=${r},G=${g},B=${b},A=${a}),ColorUseRule=UseColor_Specified)`;
const gold=color(.88,.72,.43), light=color(.91,.87,.76), ink=color(.055,.033,.019);
function brush(asset,box=false) {
  const name=asset.split('/').pop();
  return `(ResourceObject="${asset}.${name}",DrawAs=${box?'Box':'Image'},ImageType=FullColor,Margin=(Left=${box?.1:0},Top=${box?.16:0},Right=${box?.1:0},Bottom=${box?.16:0}))`;
}
function text(name,value,size,props={}) {return node('TextBlock',name,{Text:value,Font:font(size),ColorAndOpacity:light,AutoWrapText:true,...props});}
function image(name,asset,props={}) {return node('Image',name,{Brush:brush(asset),...props});}
function buttonStyle(normal,hover,pressed,disabled=normal){return `(Normal=${brush(normal)},Hovered=${brush(hover)},Pressed=${brush(pressed)},Disabled=${brush(disabled)},NormalPadding=(Left=0,Top=0,Right=0,Bottom=0),PressedPadding=(Left=0,Top=0,Right=0,Bottom=0))`;}
const kit=name=>Q+'/Journal_kit/T_QuestJournal_'+name;
function scroll(name,props,children){return node('ScrollBox',name,{Visibility:'Visible',Clipping:'ClipToBounds',ScrollBarVisibility:'Visible',ScrollBarThickness:'(X=5,Y=5)',ScrollBarPadding:'(Left=6,Top=0,Right=0,Bottom=0)',AllowOverscroll:false,...props},children);}
function trackerTree(){return node('ScaleBox','ScaleBox_QuestTrackerDisplay',{Stretch:'ScaleToFit'},[
 node('SizeBox','SizeBox_QuestTrackerMaster',{WidthOverride:496,HeightOverride:840},[
  node('CanvasPanel','CanvasPanel_QuestTrackerMaster',{},[
   image('Image_TrackerRoot',Q+'/QuestTrack/frames/T_tracker_root_frame',{...rect(0,12,496,828),Brush:brush(Q+'/QuestTrack/frames/T_tracker_root_frame',true)}),
   image('Image_Header',Q+'/QuestTrack/panels/T_quest_header_plate',rect(8,0,480,206,1)),
   text('Text_QuestTitle','任务标题',28,{...rect(68,92,360,62,2),Font:font(28,true),ColorAndOpacity:ink,Justification:'Center',bIsVariable:true,Clipping:'ClipToBounds'}),
   text('Text_QuestState','进行中',19,{...rect(150,160,196,30,2),ColorAndOpacity:ink,Justification:'Center',bIsVariable:true}),
   image('Image_MainCard',Q+'/QuestTrack/panels/T_main_quest_card',{...rect(22,218,452,200,1),Brush:brush(Q+'/QuestTrack/panels/T_main_quest_card',true)}),
   scroll('ScrollBox_Description',rect(48,242,402,150,2),[
    text('Text_QuestDescription','选择任务查看详情。',22,{bIsVariable:true,'slot.Padding':'(Left=0,Top=0,Right=8,Bottom=0)'})]),
   text('Text_ObjectiveHeading','任务目标',21,{...rect(36,440,424,30,2),ColorAndOpacity:gold,Font:font(21,true)}),
   scroll('ScrollBox_Objectives',rect(30,480,436,204,2),[
    node('VerticalBox','VerticalBox_ObjectiveList',{bIsVariable:true})]),
   image('Image_Divider',Q+'/QuestTrack/dividers/T_celestial_divider',rect(36,700,424,24,2)),
   node('Button','Button_TrackQuest',{...rect(30,734,436,60,3),Visibility:'Visible',bIsVariable:true,
    WidgetStyle:buttonStyle(kit('TrackButtonVariant_01'),kit('TrackButtonVariant_02'),kit('TrackButtonVariant_03'),kit('TrackButtonVariant_04'))},[
     text('Text_TrackQuestLabel','追踪任务',24,{ColorAndOpacity:gold,Font:font(24,true),Justification:'Center',AutoWrapText:false,'slot.HorizontalAlignment':'Fill','slot.VerticalAlignment':'Center','slot.Padding':'(Left=64,Top=0,Right=20,Bottom=0)'})])
  ])])]);}
function objectiveTree(){return node('SizeBox','SizeBox_ObjectiveRow',{WidthOverride:424,MinDesiredHeight:86},[
 node('Border','Border_ObjectiveRow',{Background:brush(Q+'/QuestTrack/objective_rows/T_objective_row_normal',true),Padding:'(Left=22,Top=16,Right=18,Bottom=16)'},[
  node('HorizontalBox','HorizontalBox_ObjectiveContent',{},[
   text('Text_ObjectiveCompletion','',18,{ColorAndOpacity:ink,bIsVariable:true,'slot.size':'automatic','slot.Padding':'(Left=0,Top=0,Right=6,Bottom=0)','slot.VerticalAlignment':'Center'}),
   text('Text_ObjectiveDescription','目标说明',21,{ColorAndOpacity:ink,bIsVariable:true,'slot.size':'fill','slot.VerticalAlignment':'Center','slot.Padding':'(Left=10,Top=0,Right=10,Bottom=0)'}),
   node('SizeBox','SizeBox_ObjectiveProgress',{WidthOverride:78,'slot.VerticalAlignment':'Center'},[
    text('Text_ObjectiveProgress','0 / 1',19,{ColorAndOpacity:ink,bIsVariable:true,Justification:'Right',AutoWrapText:false})])
  ])])]);}
function rowTree(){return node('SizeBox','SizeBox_QuestListRow',{WidthOverride:800,HeightOverride:116},[
 node('CanvasPanel','CanvasPanel_QuestListRow',{},[
  node('Button','Button_SelectQuest',{...rect(0,0,800,108),Visibility:'Visible',bIsVariable:true,
   WidgetStyle:buttonStyle(kit('ListRowVariant_01'),kit('ListRowVariant_02'),kit('ListRowVariant_03'))}),
  image('Image_SelectedBackground',kit('ListRowVariant_03'),{...rect(0,0,800,108,1),RenderOpacity:0,bIsVariable:true}),
  text('Text_QuestTitle','任务标题',25,{...rect(66,22,680,36,2),Font:font(25,true),bIsVariable:true,AutoWrapText:false,Clipping:'ClipToBounds',TextOverflowPolicy:'Ellipsis'}),
  text('Text_QuestStatus','进行中',18,{...rect(68,64,250,28,2),ColorAndOpacity:gold,bIsVariable:true}),
  text('Text_QuestDistance','',18,{...rect(650,64,90,28,2),Visibility:'Collapsed',bIsVariable:true})
 ])]);}
function journalTree(){return node('Overlay','Overlay_QuestJournalRoot',{},[
 node('Border','Border_JournalDim',{BrushColor:'(R=0.002,G=0.004,B=0.008,A=0.82)',Visibility:'Visible'}),
 node('ScaleBox','ScaleBox_QuestJournalDisplay',{Stretch:'ScaleToFit','slot.Padding':'(Left=24,Top=24,Right=24,Bottom=24)'},[
  node('SizeBox','SizeBox_QuestJournalMaster',{WidthOverride:1600,HeightOverride:900},[
   node('CanvasPanel','CanvasPanel_QuestJournalMaster',{},[
    image('Image_JournalBackground',Q+'/QuestJournal/T_Menu',rect(32,22,1536,856)),
    text('Text_JournalHeading','任务日志',36,{...rect(126,100,600,58,1),Font:font(36,true),ColorAndOpacity:gold}),
    text('Text_JournalSubtitle','选择一项任务，查看目标与当前进度',19,{...rect(130,165,800,34,1),ColorAndOpacity:light}),
    text('Text_QuestListHeading','进行中的任务',21,{...rect(132,224,700,34,1),ColorAndOpacity:gold}),
    image('Image_QuestListPanel',Q+'/QuestTrack/panels/T_main_quest_card',rect(116,264,852,510,1)),
    scroll('ScrollBox_QuestList',rect(134,285,818,466,3),[
     node('VerticalBox','VerticalBox_QuestList',{bIsVariable:true})]),
    node(tracker,'QuestTrackWidget',{...rect(1040,112,448,688,2),bIsVariable:true}),
    node('Button','Button_CloseJournal',{...rect(1454,65,56,56,4),Visibility:'Visible',bIsVariable:true,ToolTipText:'关闭任务日志',
     WidgetStyle:buttonStyle(kit('CloseButtonVariant_01'),kit('CloseButtonVariant_02'),kit('CloseButtonVariant_03'),kit('CloseButtonVariant_04'))}),
    text('Text_JournalFooter','J  关闭日志     ·     点击任务查看详情     ·     右侧按钮设为 HUD 追踪',17,{...rect(134,804,845,34,2),ColorAndOpacity:gold})
   ])])])]);}
async function rebuild(assetPath,tree){
 const before=await rpc('read_widget_tree',{assetPath});
 fs.writeFileSync(path.join(report,assetPath.split('/').pop()+'-before.json'),JSON.stringify(before,null,2));
 if(before.widgetTree) await rpc('remove_widget',{assetPath,widgetName:before.widgetTree.name});
 const result=await rpc('build_tree',{assetPath,tree});
 console.log(assetPath, result.createdCount ?? 'assembled');
}
async function main(){
 if(phase==='backup'){
  const result=await rpc('execute_python',{code:`import unreal,json,shutil\nfrom pathlib import Path\nroot=Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))\ntargets=${JSON.stringify([tracker,objective,journal,row,hud])}\ndirty={p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}\nfor p in targets:\n if p in dirty:raise RuntimeError('目标控件有未保存修改：'+p)\n src=root/'Content'/(p.removeprefix('/Game/')+'.uasset')\n dst=root/'Saved/QuestUI/Assembly/Backup'/src.relative_to(root)\n if dst.exists():raise RuntimeError('装配前备份已存在，禁止覆盖：'+str(dst))\n dst.parent.mkdir(parents=True,exist_ok=True)\n shutil.copy2(src,dst)\nprint('任务控件备份完成')`});
  console.log(result.output); return;
 }
 if(phase==='objective')return rebuild(objective,objectiveTree());
 if(phase==='tracker')return rebuild(tracker,trackerTree());
 if(phase==='row')return rebuild(row,rowTree());
 if(phase==='journal')return rebuild(journal,journalTree());
 if(phase==='hud'){
  console.log(await rpc('set_widget_property',{assetPath:hud,widgetName:'QuestTrackWidget',propertyName:'slot.LayoutData',value:'(Offsets=(Left=-30,Top=72,Right=300,Bottom=508),Anchors=(Minimum=(X=1,Y=0),Maximum=(X=1,Y=0)),Alignment=(X=1,Y=0))'}));
  console.log(await rpc('set_widget_property',{assetPath:hud,widgetName:'QuestTrackWidget',propertyName:'slot.zOrder',value:'5'})); return;
 }
 throw Error('阶段：backup / objective / tracker / row / journal / hud');
}
module.exports={rpc,project,report,tracker,objective,journal,row,hud};
if(require.main===module)main().catch(e=>{console.error(e);process.exitCode=1;});
