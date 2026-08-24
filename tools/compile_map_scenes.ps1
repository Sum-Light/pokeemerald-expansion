[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$Python = 'python'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Join-Path $PSScriptRoot '..'
}
$project = [IO.Path]::GetFullPath($ProjectRoot)
$script = Join-Path $project 'tools\compile_map_scenes.py'
& $Python $script --project-root $project
if ($LASTEXITCODE -ne 0) {
    throw "Map scene compilation failed with exit code $LASTEXITCODE."
}

