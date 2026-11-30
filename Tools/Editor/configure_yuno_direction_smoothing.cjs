// 项目根运行：node Tools/Editor/configure_yuno_direction_smoothing.cjs --apply
// 默认只读；--rollback <报告目录> 仅恢复本工具调整的三个字段；不编译、不启动 PIE。
const fs=require('node:fs');
const path=require('node:path');
const crypto=require('node:crypto');
const {rpc,project}=require('./configure_yuno_jump_start.cjs');
// 同目录的编辑器实现，仅读取必要资源。
const implementation=fs.readFileSync(path.join(__dirname,'configure_yuno_direction_smoothing.py'),'utf8');
// 本次运行参数。
const args=process.argv.slice(2);
async function python(request){
 const result=await rpc('execute_python',{code:'import json\nYUNO_DIRECTION_SMOOTHING_REQUEST=json.loads('+JSON.stringify(JSON.stringify(request))+')\n'+implementation});
 const marker='DIRECTION_SMOOTHING=';
 const line=result.log_output?.find(row=>row.output.startsWith(marker));
 if(result.logErrorCount||!line)throw Error(JSON.stringify(result));
 return JSON.parse(line.output.slice(marker.length));
}
function hash(file){return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');}
async function main(){
 const before=await python({action:'inspect'});
 if(!args.includes('--apply')&&!args.includes('--rollback')&&!args.includes('--resume')){
  console.log(JSON.stringify(before));return;
 }
 if(before.pie)throw Error('当前 PIE 正在运行，未写入。');
 if(before.assets.some(row=>before.dirty.includes(row.path)))throw Error('混合空间有未保存修改，未写入。');
 const rollback=args.indexOf('--rollback');
 if(rollback>=0){
  if(!args[rollback+1])throw Error('请提供报告目录。');
  const folder=path.resolve(args[rollback+1]);
  const report=JSON.parse(fs.readFileSync(path.join(folder,'report.json'),'utf8'));
  for(const current of before.assets){
   const applied=report.after.assets.find(row=>row.path===current.path);
   if(!applied||['speed','ease','angle_wrap'].some(k=>current[k]!==applied[k]))throw Error('平滑参数已有其他修改，未覆盖。');
  }
  report.rollback=await python({action:'apply',restore:report.before.assets});
  fs.writeFileSync(path.join(folder,'report.json'),JSON.stringify(report,null,2));
  console.log('已恢复原平滑参数。');return;
 }
 const resume=args.indexOf('--resume');
 if(resume>=0&&!args[resume+1])throw Error('请提供报告目录。');
 const folder=resume>=0?path.resolve(args[resume+1]):path.join(project,'Saved/UE_MCP_Bridge','yuno-direction-smoothing-'+Date.now());
 fs.mkdirSync(folder,{recursive:true});
 const report=resume>=0?JSON.parse(fs.readFileSync(path.join(folder,'report.json'),'utf8')):{before,protectedHashes:{}};
 if(resume>=0&&report.status==='complete')throw Error('该批次已经完成。');
 const animationRoot=path.join(project,'Content/ThirdPerson/AnimationAsset');
 const changed=new Set(before.assets.map(row=>path.normalize(path.join(project,'Content',row.path.slice(6)+'.uasset'))));
 for(const entry of resume>=0?[]:fs.readdirSync(animationRoot,{recursive:true,withFileTypes:true})){
  if(!entry.isFile())continue;
  const file=path.join(entry.parentPath,entry.name);
  if(changed.has(path.normalize(file)))fs.copyFileSync(file,path.join(folder,entry.name));
  else report.protectedHashes[path.relative(project,file)]=hash(file);
 }
 const save=()=>fs.writeFileSync(path.join(folder,'report.json'),JSON.stringify(report,null,2));
 save();console.log('REPORT '+folder);
 report.after=await python({action:'apply'});
 for(const [name,expected]of Object.entries(report.protectedHashes))if(hash(path.join(project,name))!==expected)throw Error('非目标资源发生变化：'+name);
 report.status='complete';save();
 console.log(JSON.stringify({status:report.status,assets:report.after.assets.map(({path,speed,ease,angle_wrap})=>({path,speed,ease,angle_wrap})),protectedFiles:Object.keys(report.protectedHashes).length}));
}
main().catch(e=>{console.error(e);process.exitCode=1});
