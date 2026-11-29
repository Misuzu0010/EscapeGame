// 任务界面装配入口：复用项目本地桥接，不触发 C++ 编译。
const fs = require('node:fs');
const path = require('node:path');
const {rpc} = require('./configure_yuno_jump_start.cjs');
async function main() {
  const file = path.resolve(process.argv[2]);
  const request = file.endsWith('.py')
    ? {method: 'execute_python', params: {code: fs.readFileSync(file, 'utf8')}}
    : JSON.parse(fs.readFileSync(file, 'utf8'));
  const result = await rpc(request.method, request.params);
  if (process.argv[3]) fs.writeFileSync(process.argv[3], JSON.stringify(result, null, 2));
  console.log(JSON.stringify(result, null, 2));
  if (result.logErrorCount) process.exitCode = 1;
}
main().catch(error => { console.error(error); process.exitCode = 1; });
