// 记录当前编辑器 UI 蓝图编译诊断；不启动 C++ 构建或运行测试。
const fs=require('node:fs');
const {rpc,report,row,journal,tracker,objective,hud}=require('./assemble_quest_ui.cjs');
async function main(){
 for(const assetPath of [objective,tracker,row,journal,hud]){
  const result=await rpc('validate_blueprint',{assetPath});
  fs.writeFileSync(report+'/'+assetPath.split('/').pop()+'-compile.json',JSON.stringify(result,null,2));
  console.log(assetPath,JSON.stringify(result));
 }
}
main().catch(e=>{console.error(e);process.exitCode=1;});
