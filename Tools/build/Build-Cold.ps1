# 关闭 Unreal Editor 后运行：powershell -ExecutionPolicy Bypass -File .\Tools\build\Build-Cold.ps1
[CmdletBinding()]
param(
    # UE 引擎根目录，默认使用当前项目实际使用的 UE 5.7。
    [string]$EngineRoot = 'D:\ue5.7\UE_5.7'
)

# 遇到脚本错误立即停止。
$ErrorActionPreference = 'Stop'
# 根据脚本位置定位项目根目录，不依赖终端当前目录。
$projectRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
# 当前项目的描述文件路径。
$projectFile = Join-Path $projectRoot 'EscapeGame.uproject'
# UE 官方构建脚本路径。
$buildScript = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'

if (-not (Test-Path -LiteralPath $projectFile -PathType Leaf)) {
    throw "找不到项目文件：$projectFile"
}
if (-not (Test-Path -LiteralPath $buildScript -PathType Leaf)) {
    throw "找不到构建脚本：$buildScript"
}

# 冷编译前检查编辑器进程，只提示关闭，不强制结束进程。
$editorProcesses = @(Get-Process -Name 'UnrealEditor', 'UnrealEditor-Cmd' -ErrorAction SilentlyContinue)
if ($editorProcesses.Count -gt 0) {
    throw '请先关闭 Unreal Editor（包括 UnrealEditor-Cmd），再执行冷编译。'
}

# 保留用户实际使用的目标、平台、配置及 UBT 参数。
$buildArguments = @(
    'EscapeGameEditor'
    'Win64'
    'Development'
    "-Project=$projectFile"
    '-WaitMutex'
    '-NoHotReloadFromIDE'
    '-NoUBTMakefiles'
)

Write-Host "开始冷编译：EscapeGameEditor Win64 Development"
Write-Host "项目：$projectFile"
& $buildScript @buildArguments
# 将 UE 构建结果原样传递给调用方。
$buildExitCode = $LASTEXITCODE
if ($buildExitCode -ne 0) {
    Write-Host "冷编译失败，退出码：$buildExitCode" -ForegroundColor Red
} else {
    Write-Host '冷编译成功。' -ForegroundColor Green
}
exit $buildExitCode
