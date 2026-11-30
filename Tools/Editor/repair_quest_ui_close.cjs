// 兼容本轮初始入口；正式实现已合并进统一连接脚本。
process.argv[2]='close';
require('./connect_quest_ui.cjs');
