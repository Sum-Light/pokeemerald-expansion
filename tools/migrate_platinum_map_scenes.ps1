[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$Python = 'python',
    [switch]$Force,
    [switch]$ExportScenes
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Join-Path $PSScriptRoot '..'
}
$project = [IO.Path]::GetFullPath($ProjectRoot)
$script = Join-Path $project 'tools\migrate_platinum_map_scenes.py'
$arguments = @($script, '--project-root', $project)
if ($Force) { $arguments += '--force' }
if ($ExportScenes) { $arguments += '--export-scenes' }
& $Python @arguments
if ($LASTEXITCODE -ne 0) {
    throw "Map scene migration failed with exit code $LASTEXITCODE."
}
