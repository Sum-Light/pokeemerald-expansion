[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$Python = 'python',
    [switch]$SyncAssets,
    [switch]$ExportMaps,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Join-Path $PSScriptRoot '..'
}
$project = [IO.Path]::GetFullPath($ProjectRoot)

if ($SyncAssets) {
    & (Join-Path $project 'tools\sync_platinum_map_assets.ps1') -ProjectRoot $project
    if ($LASTEXITCODE -ne 0) { throw "Platinum asset sync failed with exit code $LASTEXITCODE." }
}

$migrationArgs = @(
    (Join-Path $project 'tools\migrate_platinum_map_scenes.py'),
    '--project-root', $project
)
if ($ExportMaps) { $migrationArgs += '--export-scenes' }
if ($Force) { $migrationArgs += '--force' }
& $Python @migrationArgs
if ($LASTEXITCODE -ne 0) { throw "Platinum model catalog generation failed with exit code $LASTEXITCODE." }

if ($ExportMaps) {
    & (Join-Path $project 'tools\generate_platinum_maps.ps1') -ProjectRoot $project
    if ($LASTEXITCODE -ne 0) { throw "Platinum map export failed with exit code $LASTEXITCODE." }
}

& $Python (Join-Path $project 'tools\validate_map_scenes.py') --project-root $project --source-only
if ($LASTEXITCODE -ne 0) { throw "3D map source validation failed with exit code $LASTEXITCODE." }
& $Python (Join-Path $project 'tools\compile_map_scenes.py') --project-root $project
if ($LASTEXITCODE -ne 0) { throw "3D map scene compilation failed with exit code $LASTEXITCODE." }
& $Python (Join-Path $project 'tools\validate_map_scenes.py') --project-root $project
if ($LASTEXITCODE -ne 0) { throw "3D map runtime validation failed with exit code $LASTEXITCODE." }

[pscustomobject][ordered]@{
    models = 'source-only'
    assets_synced = [bool]$SyncAssets
    maps_exported = [bool]$ExportMaps
    status = 'ok'
} | ConvertTo-Json -Compress
