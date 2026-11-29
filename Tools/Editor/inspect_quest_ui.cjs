// 只读现有任务控件树与创建图，保留装配前快照。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, project} = require('./configure_yuno_jump_start.cjs');
async function main() {
  const folder = path.join(project, 'Saved/QuestUI/Before');
  fs.mkdirSync(folder, {recursive:true});
  for (const assetPath of ['/Game/UI/Quest/QuestTrack/WBP_QuestTracker', '/Game/UI/Quest/QuestTrack/WBP_QuestObjectiveRow', '/Game/UI/Quest/QuestJournal/WBP_QuestJournal', '/Game/UI/Quest/QuestJournal/WBP_QuestRow', '/Game/UI/Inventory/WBP_HUD']) {
    for (const method of ['read_widget_tree', 'read_blueprint_graph']) {
      const result = await rpc(method, {assetPath, ...(method === 'read_blueprint_graph' ? {graphName:'EventGraph',includeLinks:true} : {})});
      fs.writeFileSync(path.join(folder, assetPath.split('/').pop()+'-'+method+'.json'), JSON.stringify(result,null,2));
      console.log(assetPath,method,JSON.stringify(result).length);
    }
  }
}
main().catch(e=>{console.error(e);process.exitCode=1;});
