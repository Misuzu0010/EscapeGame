// 项目根运行：node Tools/Editor/configure_player_action_assets.cjs
// 创建新动作资源并回读；已有资源只核对，不覆盖；不编译、不启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {rpc, project} = require('./configure_yuno_jump_start.cjs');
const root = '/Game/ThirdPerson/AnimationAsset';
const seq = name => root + '/Sequences/' + name;
const directions = ['F_0','F_R_45','R_90','B_R_45','B_180','B_L_45','L_90','F_L_45'];
const rollPaths = directions.map(d => root + '/Montages/Roll/AS_Roll_' + d + '_Seq_Montage');
const airPath = root + '/Montages/AirAttack/AM_Yuno_AirAttack_02';
const blendPaths = [root + '/BlendSpaces/BS_Yuno_JumpStart', root + '/BlendSpaces/BS_Yuno_JumpLand'];
const outputPaths = [...rollPaths,airPath,...blendPaths];

async function python(code) {
  const result = await rpc('execute_python', {code});
  if (result.logErrorCount) throw new Error(result.output || JSON.stringify(result));
  const line = result.log_output.map(x => x.output).join('\n').split(/\r?\n/).find(x => x.startsWith('ACTION_RESULT='));
  if (!line) throw new Error('缺少装配回读结果：' + result.output);
  return JSON.parse(line.slice(14));
}

function sourceHashes() {
  const output = {};
  // 全部原始序列及原有 Montage 均为保护对象，不修改原通知帧或原轨迹。
  for (const folder of ['Sequences','Montages']) {
    const dir = path.join(project,'Content/ThirdPerson/AnimationAsset',folder);
    for (const entry of fs.readdirSync(dir,{recursive:true,withFileTypes:true})) {
      if (!entry.isFile()) continue;
      const file = path.join(entry.parentPath,entry.name);
      if (file.includes(path.join('Montages','Roll')) || file.includes(path.join('Montages','AirAttack'))) continue;
      output[path.relative(project,file)] = crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
    }
  }
  return output;
}

async function main() {
  const before = await python(`import unreal,json
if unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(): raise RuntimeError('请先停止 PIE。')
paths=${JSON.stringify(outputPaths)}
dirty={p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
if dirty.intersection(paths): raise RuntimeError('目标动作资源有未保存修改。')
s=unreal.load_asset('${seq('AS_Roll_F_0_Seq')}')
if not s: raise RuntimeError('缺少翻滚源动画。')
print('ACTION_RESULT='+json.dumps(dict(skeleton=s.get_editor_property('skeleton').get_path_name(),existing=[p for p in paths if unreal.EditorAssetLibrary.does_asset_exist(p)])))`);
  const hashes = sourceHashes();
  const backup = path.join(project,'Saved/UE_MCP_Bridge','player-action-assets-'+Date.now());
  fs.mkdirSync(backup,{recursive:true});
  fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify({before,hashes},null,2));
  const created = [];
  try {
    for (let i=0;i<directions.length;i++) {
      if (before.existing.includes(rollPaths[i])) continue;
      await rpc('create_anim_montage',{name:path.posix.basename(rollPaths[i]),packagePath:root+'/Montages/Roll',animSequencePath:seq('AS_Roll_'+directions[i]+'_Seq'),onConflict:'error'});
      created.push(rollPaths[i]);
      await rpc('set_montage_properties',{assetPath:rollPaths[i],blendIn:.08,blendOut:.12});
    }
    if (!before.existing.includes(airPath)) {
      await rpc('create_anim_montage',{name:path.posix.basename(airPath),packagePath:root+'/Montages/AirAttack',animSequencePath:seq('AS_Attack_Air_to_Floor_02_Start_Seq'),onConflict:'error'});
      created.push(airPath);
      await rpc('set_montage_properties',{assetPath:airPath,blendIn:.05,blendOut:.12});
      for (const phase of ['Loop','End']) await rpc('add_montage_segment',{assetPath:airPath,animSequencePath:seq('AS_Attack_Air_to_Floor_02_'+phase+'_Seq'),slotIndex:0});
      await rpc('add_montage_section',{assetPath:airPath,sectionName:'Start',segmentIndex:0,linkedSection:'Loop'});
      await rpc('remove_montage_section',{assetPath:airPath,sectionName:'Default'});
      await rpc('add_montage_section',{assetPath:airPath,sectionName:'Loop',segmentIndex:1,linkedSection:'Loop'});
      await rpc('add_montage_section',{assetPath:airPath,sectionName:'End',segmentIndex:2});
      // End 原片第 3–21 帧覆盖落地劈砍；使用新 Montage 的通知，不动原片。
      await rpc('add_anim_notify_state',{assetPath:airPath,notifyName:'AirAttack_Landing_Melee',notifyStateClass:'/Script/EscapeGame.ANS_MeleeWeaponDetection',triggerTime:31/60+3/60,duration:18/60,branchingPoint:true});
    }
    for (let i=0;i<blendPaths.length;i++) {
      if (before.existing.includes(blendPaths[i])) continue;
      await rpc('create_blendspace',{name:path.posix.basename(blendPaths[i]),packagePath:root+'/BlendSpaces',skeletonPath:before.skeleton,axisHorizontal:'Speed',horizontalMin:0,horizontalMax:500,axisVertical:'Direction',verticalMin:-180,verticalMax:180,onConflict:'error'});
      created.push(blendPaths[i]);
      const stationary = i === 0 ? 'AS_Jump_Start_0_Seq' : 'AS_Jump_End_0_Seq';
      const movingPrefix = i === 0 ? 'AS_Jump_Start_' : 'AS_Jump_to_Run_';
      const samples = [];
      for (const [angle,suffix] of [[-180,'B_180'],[-90,'L_90'],[0,'F_0'],[90,'R_90'],[180,'B_180']]) {
        samples.push({animationPath:seq(stationary),x:0,y:angle});
        samples.push({animationPath:seq(movingPrefix+suffix+'_Seq'),x:500,y:angle});
      }
      await rpc('populate_blendspace',{assetPath:blendPaths[i],samples,clearExisting:true});
    }
    const after = await python(`import unreal,json
out=[]
for p in ${JSON.stringify(outputPaths)}:
 a=unreal.load_asset(p)
 if not a: raise RuntimeError('资源未加载：'+p)
 item=dict(path=p,skeleton=a.get_editor_property('skeleton').get_path_name())
 if item['skeleton']!='${before.skeleton}': raise RuntimeError('骨架不符：'+p)
 out.append(item)
print('ACTION_RESULT='+json.dumps(out))`);
    for (const p of [...rollPaths,airPath]) {
      const montage = await rpc('read_anim_montage',{assetPath:p});
      after.find(x=>x.path===p).montage = montage;
      if (montage.slotAnimTracks.length!==1 || montage.slotAnimTracks[0].slotName!=='DefaultSlot') throw new Error('Slot 不符：'+p);
      if (p!==airPath && (montage.slotAnimTracks[0].segments.length!==1 || montage.slotAnimTracks[0].segments[0].animation.split('.').pop()!=='AS_Roll_'+directions[rollPaths.indexOf(p)]+'_Seq')) throw new Error('翻滚源片不符：'+p);
    }
    const air = after.find(x=>x.path===airPath).montage;
    if (air.slotAnimTracks[0].segments.length!==3 || !air.sections.some(s=>s.name==='Loop'&&s.nextSection==='Loop') || !air.sections.some(s=>s.name==='Start'&&s.nextSection==='Loop') || !air.sections.some(s=>s.name==='End'&&s.nextSection==='None') || air.notifyStates.length!==1) throw new Error('跳劈三段、循环接线或检测窗口回读不符。');
    if (JSON.stringify(sourceHashes())!==JSON.stringify(hashes)) throw new Error('原动画或原 Montage 保护哈希变化。');
    fs.writeFileSync(path.join(backup,'after.json'),JSON.stringify({created,after,compiled:false,sourceHashesUnchanged:true},null,2));
    console.log('动作资源已创建并回读：八向 Roll、三段跳劈、四向插值的起跳/落地接跑 BlendSpace。\n报告：'+backup+'\n未编译，未改原序列与原通知。');
  } catch (error) {
    fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),created},null,2));
    throw new Error(String(error)+'\n部分创建结果已记录：'+backup+'；请先检查报告，避免覆盖已有资源。');
  }
}
module.exports={python,root,blendPaths,rollPaths,airPath};
if(require.main===module) main().catch(e=>{console.error(e.message);process.exitCode=1});
