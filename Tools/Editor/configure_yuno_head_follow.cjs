// 项目根运行：node Tools/Editor/configure_yuno_head_follow.cjs --apply
// 默认只读；--pilot 仅生成并回读一个侧跑副本；--resume <报告目录> 完成同批次。
// --verify <报告目录> 仅读回修正版、混合空间引用与保护资源哈希。
// --rollback <报告目录> 恢复三个混合空间的原引用，保留修正版供比较；不编译、不启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {rpc, project} = require('./configure_yuno_jump_start.cjs');
// Python 实现只通过编辑器桥接执行，不导入外部动画处理库。
const pythonSource = fs.readFileSync(path.join(__dirname,'configure_yuno_head_follow.py'),'utf8');
// 当前运行参数。
const args = process.argv.slice(2);
// 每次调用的编辑器结果都回读，完整记录保存在报告目录。
async function python(request) {
  const result=await rpc('execute_python',{code:'import json\nHEAD_FOLLOW_REQUEST=json.loads('+JSON.stringify(JSON.stringify(request))+')\n'+pythonSource});
  if(result.logErrorCount)throw Error(JSON.stringify(result));
  const marker='HEAD_FOLLOW_RESULT=';
  const line=result.log_output?.find(x=>x.output.startsWith(marker));
  if(!line)throw Error('缺少编辑器回读结果：'+JSON.stringify(result));
  return JSON.parse(line.output.slice(marker.length));
}
// 资源文件路径由固定 /Game 挂载转换，禁止写入工作区之外。
function disk(packagePath){
  if(!packagePath.startsWith('/Game/'))throw Error('非项目资源：'+packagePath);
  return path.join(project,'Content',packagePath.slice(6)+'.uasset');
}
function hash(file){return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');}
async function main(){
  const rollbackIndex=args.indexOf('--rollback');
  const resumeIndex=args.indexOf('--resume');
  const verifyIndex=args.indexOf('--verify');
  let folder,report;
  if(rollbackIndex>=0||resumeIndex>=0||verifyIndex>=0){
    const optionIndex=rollbackIndex>=0?rollbackIndex:(resumeIndex>=0?resumeIndex:verifyIndex);
    if(!args[optionIndex+1]||args[optionIndex+1].startsWith('--'))throw Error('请提供报告目录。');
    folder=path.resolve(args[optionIndex+1]);
    report=JSON.parse(fs.readFileSync(path.join(folder,'report.json'),'utf8'));
  }else{
    const before=await python({action:'inspect'});
    if(!args.includes('--apply')&&!args.includes('--pilot')){
      console.log(JSON.stringify({clips:before.clips.length,blends:before.blends.length,mode:'只读'}));return;
    }
    folder=path.join(project,'Saved/UE_MCP_Bridge','yuno-head-follow-'+Date.now());
    fs.mkdirSync(folder,{recursive:true});
    report={before,baked:[],verified:[],swaps:[],protectedHashes:{},status:'prepared'};
    // 原序列、Montage 与 AnimBP 只记录哈希；三个混合空间另有磁盘备份。
    for(const root of ['Content/ThirdPerson/AnimationAsset/Sequences','Content/ThirdPerson/AnimationAsset/Montage','Content/ThirdPerson/AnimationAsset/Montages']){
      const dir=path.join(project,root);if(!fs.existsSync(dir))continue;
      for(const entry of fs.readdirSync(dir,{recursive:true,withFileTypes:true})){
        if(!entry.isFile())continue;
        const file=path.join(entry.parentPath,entry.name);
        if(file.includes(path.sep+'HeadFollowBody'+path.sep))continue;
        report.protectedHashes[path.relative(project,file)]=hash(file);
      }
    }
    const abp=disk('/Game/ThirdPerson/AnimationAsset/ABP_Final_Samurai');
    report.protectedHashes[path.relative(project,abp)]=hash(abp);
    for(const blend of before.blends){
      const source=disk(blend.path);
      fs.copyFileSync(source,path.join(folder,path.basename(source)));
    }
  }
  const save=()=>fs.writeFileSync(path.join(folder,'report.json'),JSON.stringify(report,null,2));
  console.log('REPORT '+folder);
  if(verifyIndex>=0){
    const results=[];
    for(const clip of report.before.clips)results.push(await python({action:'verify',...clip}));
    const state=await python({action:'snapshot'});
    for(const blend of report.before.blends){
      const actual=state.blends.find(b=>b.path===blend.path);
      if(!actual||actual.samples.length!==blend.samples.length)throw Error('混合空间样本数量不符。');
      for(const sample of blend.samples){
        const expected=report.status==='rolled_back'?sample.animation:(report.before.clips.find(c=>c.source===sample.animation)?.destination||sample.animation);
        const active=actual.samples[sample.index];
        if(active.animation!==expected||JSON.stringify(active.position)!==JSON.stringify(sample.position))throw Error('混合空间样本引用或位置不符。');
      }
    }
    for(const [name,expected]of Object.entries(report.protectedHashes))if(hash(path.join(project,name))!==expected)throw Error('保护资源发生变化：'+name);
    console.log(JSON.stringify({status:'verified',clips:results.length,maxYawError:Math.max(...results.map(r=>r.after_max_error))}));return;
  }
  save();
  if(rollbackIndex>=0){
    const state=await python({action:'snapshot'});
    if(state.dirty.some(p=>report.before.blends.some(b=>b.path===p)))throw Error('混合空间存在未保存改动，未覆盖。');
    for(const blend of report.before.blends){
      const current=state.blends.find(b=>b.path===blend.path);
      for(const sample of blend.samples){
        const active=current.samples[sample.index];
        const fixed=report.before.clips.find(c=>c.source===sample.animation)?.destination;
        if(active.animation!==sample.animation&&active.animation!==fixed)throw Error('检测到其他修改，停止回退。');
        if(active.animation!==sample.animation)await rpc('set_blend_sample',{assetPath:blend.path,sampleIndex:sample.index,animation:sample.animation});
      }
    }
    report.status='rolled_back';save();console.log('已恢复原动画引用。');return;
  }
  const pilot=report.before.clips.find(c=>c.source.endsWith('/AS_Run_Loop_F_R_90_Seq'));
  const clips=args.includes('--pilot')?[pilot]:[pilot,...report.before.clips.filter(c=>c!==pilot)];
  for(const clip of clips){
    if(!report.baked.some(c=>c.source===clip.source)){
      report.baked.push(await python({action:'bake',...clip}));save();
    }
    if(!report.verified.some(c=>c.source===clip.source)){
      const result=await python({action:'verify',...clip});report.verified.push(result);save();
      console.log(JSON.stringify({clip:path.posix.basename(clip.source),before:result.before_mean_error,after:result.after_mean_error,done:report.verified.length,total:report.before.clips.length}));
    }
  }
  if(args.includes('--pilot')){report.status='pilot_verified';save();return;}
  if(report.verified.length!==report.before.clips.length)throw Error('修正版尚未全部回读。');
  for(const [name,expected]of Object.entries(report.protectedHashes))if(hash(path.join(project,name))!==expected)throw Error('保护资源发生变化：'+name);
  const state=await python({action:'snapshot'});
  if(state.dirty.some(p=>report.before.blends.some(b=>b.path===p)))throw Error('混合空间存在未保存改动，未覆盖。');
  for(const blend of report.before.blends){
    const current=state.blends.find(b=>b.path===blend.path);
    for(const sample of blend.samples){
      const clip=report.before.clips.find(c=>c.source===sample.animation);if(!clip)continue;
      if(current.samples[sample.index].animation!==sample.animation)throw Error('样本引用已被其他操作修改。');
      const result=await rpc('set_blend_sample',{assetPath:blend.path,sampleIndex:sample.index,animation:clip.destination});
      report.swaps.push({blend:blend.path,index:sample.index,source:sample.animation,destination:clip.destination,result});save();
    }
    console.log('已装配 '+blend.path);
  }
  report.after=await python({action:'snapshot'});
  for(const blend of report.before.blends){
    const after=report.after.blends.find(b=>b.path===blend.path);
    if(after.samples.length!==blend.samples.length)throw Error('样本数量变化。');
    for(const sample of blend.samples){
      const expected=report.before.clips.find(c=>c.source===sample.animation)?.destination||sample.animation;
      const actual=after.samples[sample.index];
      if(actual.animation!==expected||JSON.stringify(actual.position)!==JSON.stringify(sample.position))throw Error('装配回读失败。');
    }
  }
  for(const [name,expected]of Object.entries(report.protectedHashes))if(hash(path.join(project,name))!==expected)throw Error('保护资源发生变化：'+name);
  report.status='complete';save();
  console.log(JSON.stringify({status:report.status,clips:report.baked.length,swaps:report.swaps.length,protectedFiles:Object.keys(report.protectedHashes).length,folder}));
}
main().catch(error=>{console.error(error);process.exitCode=1});
