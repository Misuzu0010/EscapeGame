param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectFile,

    [Parameter(Mandatory = $true)]
    [string]$UnrealEditorCmd,

    [string]$TestFilter = "EscapeGame.Dialogue",

    [switch]$NullRHI
)

$ErrorActionPreference = "Stop"

$resolvedProjectFile = (Resolve-Path -LiteralPath $ProjectFile).Path
$resolvedEditorCmd = (Resolve-Path -LiteralPath $UnrealEditorCmd).Path

if ([IO.Path]::GetExtension($resolvedProjectFile) -ne ".uproject") {
    throw "ProjectFile must point to a .uproject file: $resolvedProjectFile"
}

if ([string]::IsNullOrWhiteSpace($TestFilter)) {
    throw "TestFilter cannot be empty."
}

$arguments = @(
    $resolvedProjectFile
    "-unattended"
    "-nop4"
    "-ExecCmds=Automation RunTests $TestFilter"
    "-TestExit=Automation Test Queue Empty"
    "-log"
)

if ($NullRHI) {
    $arguments += "-NullRHI"
}

Write-Host "Running Unreal Automation tests matching '$TestFilter'..."
Write-Host "Project: $resolvedProjectFile"
Write-Host "Editor:  $resolvedEditorCmd"

& $resolvedEditorCmd @arguments
$editorExitCode = $LASTEXITCODE

if ($editorExitCode -ne 0) {
    Write-Error "UnrealEditor-Cmd exited with code $editorExitCode. Check the project log under Saved/Logs."
    exit $editorExitCode
}

Write-Host "UnrealEditor-Cmd exited successfully. Check the log for the test summary."
exit 0
