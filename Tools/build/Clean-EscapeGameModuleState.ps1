[CmdletBinding()]
param(
    [string]$EngineRoot = 'D:\ue5.7\UE_5.7',
    [string]$ProjectRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..')),
    [string]$BackupRoot = 'D:\EpicLauncherResetBackup'
)

$ErrorActionPreference = 'Stop'

function Assert-PathInsideRoot([string]$Path, [string]$Root, [string]$Name) {
    $fullPath = [System.IO.Path]::GetFullPath($Path).TrimEnd('\')
    $fullRoot = [System.IO.Path]::GetFullPath($Root).TrimEnd('\')
    if (-not $fullPath.StartsWith($fullRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "$Name is outside the expected root: $fullPath"
    }
    return $fullPath
}

$ProjectRoot = Assert-PathInsideRoot $ProjectRoot $ProjectRoot 'ProjectRoot'
$uproject = Join-Path $ProjectRoot 'EscapeGame.uproject'
$EngineRoot = [System.IO.Path]::GetFullPath($EngineRoot).TrimEnd('\')
$BackupRoot = [System.IO.Path]::GetFullPath($BackupRoot).TrimEnd('\')

if (-not (Test-Path -LiteralPath $uproject)) {
    throw "EscapeGame.uproject was not found at $uproject"
}
if (-not (Test-Path -LiteralPath $EngineRoot)) {
    throw "UE engine was not found at $EngineRoot"
}

$busy = @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
    $_.ProcessName -in @('UnrealEditor', 'UnrealEditor-Cmd', 'devenv', 'Rider64', 'UnrealVersionSelector')
})
if ($busy.Count -gt 0) {
    $names = ($busy | ForEach-Object { "$($_.ProcessName) (PID $($_.Id))" }) -join ', '
    throw "Close Unreal Editor and the IDE before running this cleanup. Running: $names"
}

$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$backup = Join-Path $BackupRoot "EscapeGame-ModuleCleanup-$timestamp"
New-Item -ItemType Directory -Path $backup -Force | Out-Null

foreach ($name in @('Binaries', 'Intermediate', '.vs')) {
    $source = Join-Path $ProjectRoot $name
    if (Test-Path -LiteralPath $source) {
        Move-Item -LiteralPath $source -Destination $backup -Force
        Write-Host "Backed up $name"
    }
}

@(
    'This backup contains only generated module and IDE state.',
    'Source, Content, Config, Plugins, and Saved were not changed.',
    "Engine: $EngineRoot",
    "Created: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
) | Set-Content -LiteralPath (Join-Path $backup 'cleanup-info.txt') -Encoding utf8NoBOM

$ubt = Join-Path $EngineRoot 'Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe'
if (-not (Test-Path -LiteralPath $ubt)) {
    throw "UnrealBuildTool was not found at $ubt. The generated backup remains at $backup"
}

Write-Host 'Regenerating UE 5.7 project files...'
& $ubt -ProjectFiles -Project=$uproject -Game -Engine -Progress
if ($LASTEXITCODE -ne 0) {
    throw "Project file generation failed with exit code $LASTEXITCODE. Backup: $backup"
}

$numbered = @(Get-ChildItem -LiteralPath (Join-Path $ProjectRoot 'Binaries\Win64') -File -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^UnrealEditor-(EscapeGame|EscapeGameEditor)-\d+\.(dll|pdb)$' })
if ($numbered.Count -gt 0) {
    Write-Warning 'Numbered hot-reload files still exist after regeneration:'
    $numbered | ForEach-Object { Write-Warning $_.Name }
}

Write-Host "Cleanup completed. Backup: $backup"
Write-Host 'Open EscapeGame.sln and build only after the editor is closed.'
