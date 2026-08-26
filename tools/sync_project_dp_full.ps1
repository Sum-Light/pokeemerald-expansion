[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$SourceRoot = 'D:\DownLoad\Project-DP-1.2\Project-DP-1.2'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) { $ProjectRoot = Join-Path $PSScriptRoot '..' }
$project = [IO.Path]::GetFullPath($ProjectRoot)
$source = [IO.Path]::GetFullPath($SourceRoot)
$utf8 = [Text.UTF8Encoding]::new($false)

function Write-Utf8CrLf([string]$Path, [string]$Text) {
    $Text = [regex]::Replace($Text, '(?m)[ \t]+$', '')
    $Text = $Text.Replace("`r`n", "`n").Replace("`r", "`n").Replace("`n", "`r`n")
    [IO.File]::WriteAllText($Path, $Text, $script:utf8)
}

function Get-Labels([string]$Path) {
    $result = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $result }
    foreach ($line in Get-Content -LiteralPath $Path) {
        if ($line -match '^\s*([A-Za-z_][A-Za-z0-9_]*)(::|:)') { [void]$result.Add($Matches[1]) }
    }
    return $result
}

function Stub-File([string]$Path, [Collections.Generic.HashSet[string]]$Labels) {
    $lines = [Collections.Generic.List[string]]::new()
    $lines.Add('@ Project-DP script stub; behavior intentionally disabled.')
    $lines.Add('')
    foreach ($label in ($Labels | Sort-Object)) {
        $lines.Add("`t.ifndef $label")
        $lines.Add("$label::")
        $lines.Add("`t.byte 0")
        $lines.Add("`t.endif")
        $lines.Add('')
    }
    Write-Utf8CrLf $Path ($lines -join "`n")
}

function Sync-DirectorySet([string]$ProjectPath, [string]$SourcePath) {
    $sourceNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($item in Get-ChildItem -LiteralPath $SourcePath -Directory) { [void]$sourceNames.Add($item.Name) }
    foreach ($item in Get-ChildItem -LiteralPath $ProjectPath -Directory) {
        if (-not $sourceNames.Contains($item.Name)) { Remove-Item -LiteralPath $item.FullName -Recurse -Force }
    }
}

$sourceMaps = Join-Path $source 'data/maps'
$projectMaps = Join-Path $project 'data/maps'
$sourceLayouts = Join-Path $source 'data/layouts'
$projectLayouts = Join-Path $project 'data/layouts'
Sync-DirectorySet $projectMaps $sourceMaps
Sync-DirectorySet $projectLayouts $sourceLayouts
Copy-Item -LiteralPath (Join-Path $sourceMaps 'map_groups.json') -Destination (Join-Path $projectMaps 'map_groups.json') -Force
Copy-Item -LiteralPath (Join-Path $source 'include/constants/flags.h') -Destination (Join-Path $project 'include/constants/flags.h') -Force
Copy-Item -LiteralPath (Join-Path $source 'include/constants/vars.h') -Destination (Join-Path $project 'include/constants/vars.h') -Force
Copy-Item -LiteralPath (Join-Path $source 'spritesheet_rules.mk') -Destination (Join-Path $project 'spritesheet_rules.mk') -Force

# Project-DP owns the tileset animation frame tables and callbacks. Keep its
# logic byte-for-byte apart from adapting generated .4bpp inputs to the
# Expansion host graph's tracked PNG dependency form.
$tilesetAnims = [IO.File]::ReadAllText((Join-Path $source 'src/tileset_anims.c'))
$tilesetAnims = [regex]::Replace(
    $tilesetAnims,
    'INCBIN_U16\("([^"]+)\.4bpp"\)',
    'INCGFX_U16("$1.png", ".4bpp")')
Write-Utf8CrLf (Join-Path $project 'src/tileset_anims.c') $tilesetAnims

# Keep Project-DP flag values and ordering authoritative, then append only
# Expansion names still referenced by the retained Expansion C sources.
$dpFlagsPath = Join-Path $project 'include/constants/flags.h'
$dpFlagText = [IO.File]::ReadAllText($dpFlagsPath)
$dpFlagNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($match in [regex]::Matches($dpFlagText, '(?m)^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b')) {
    [void]$dpFlagNames.Add($match.Groups[1].Value)
}
$expFlagLines = [Collections.Generic.List[string]]::new()
foreach ($line in @(& git -C $project show 'HEAD:include/constants/flags.h' 2>$null)) {
    if ($line -match '^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b' `
        -and $Matches[1] -ne 'GUARD_CONSTANTS_FLAGS_H' `
        -and -not $dpFlagNames.Contains($Matches[1])) {
        [void]$dpFlagNames.Add($Matches[1])
        $expFlagLines.Add($line.TrimEnd())
    }
}
if ($expFlagLines.Count -gt 0) {
    $guard = $dpFlagText.LastIndexOf('#endif', [StringComparison]::Ordinal)
    $dpFlagText = $dpFlagText.Insert($guard, "`n// Expansion-only flag names appended after Project-DP.`n" + ($expFlagLines -join "`n") + "`n")
    Write-Utf8CrLf $dpFlagsPath $dpFlagText
}

$dpVarsPath = Join-Path $project 'include/constants/vars.h'
$dpVarText = [IO.File]::ReadAllText($dpVarsPath)
$dpVarNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($match in [regex]::Matches($dpVarText, '(?m)^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b')) {
    [void]$dpVarNames.Add($match.Groups[1].Value)
}
$expVarLines = [Collections.Generic.List[string]]::new()
foreach ($line in @(& git -C $project show 'HEAD:include/constants/vars.h' 2>$null)) {
    if ($line -match '^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b' `
        -and $Matches[1] -ne 'GUARD_CONSTANTS_VARS_H' `
        -and -not $dpVarNames.Contains($Matches[1])) {
        [void]$dpVarNames.Add($Matches[1])
        $expVarLines.Add($line.TrimEnd())
    }
}
if ($expVarLines.Count -gt 0) {
    $guard = $dpVarText.LastIndexOf('#endif', [StringComparison]::Ordinal)
    $dpVarText = $dpVarText.Insert($guard, "`n// Expansion-only variable names appended after Project-DP.`n" + ($expVarLines -join "`n") + "`n")
    Write-Utf8CrLf $dpVarsPath $dpVarText
}

# Project-DP is authoritative for object graphics. Overwrite every file it
# owns byte-for-byte; retain only Expansion-only files required by the host.
$sourceObjectGraphics = Join-Path $source 'graphics/object_events'
$projectObjectGraphics = Join-Path $project 'graphics/object_events'
Copy-Item -Path (Join-Path $sourceObjectGraphics '*') -Destination $projectObjectGraphics -Recurse -Force
Copy-Item -LiteralPath (Join-Path $source 'include/constants/event_objects.h') -Destination (Join-Path $project 'include/constants/event_objects.h') -Force
foreach ($name in @(
    'object_event_graphics.h',
    'object_event_graphics_info.h',
    'object_event_graphics_info_pointers.h',
    'object_event_pic_tables.h'
)) {
    Copy-Item -LiteralPath (Join-Path (Join-Path $source 'src/data/object_events') $name) -Destination (Join-Path (Join-Path $project 'src/data/object_events') $name) -Force
}
foreach ($name in @(
    'base_oam.h',
    'berry_tree_graphics_tables.h',
    'movement_action_func_tables.h',
    'movement_type_func_tables.h',
    'object_event_anims.h',
    'object_event_subsprites.h'
)) {
    $lines = @(& git -C $project show ("HEAD:src/data/object_events/" + $name) 2>$null)
    if ($LASTEXITCODE -ne 0) { throw "Unable to restore Expansion object-event ABI table: $name" }
    Write-Utf8CrLf (Join-Path (Join-Path $project 'src/data/object_events') $name) ($lines -join "`n")
}
& (Join-Path $PSScriptRoot 'merge_project_dp_object_graphics.ps1') -ProjectRoot $project -SourceRoot $source | Write-Verbose

# Map event data is authoritative in Project-DP. Remove files that do not
# exist there and copy map.json byte-for-byte; only script sources are stubbed.
foreach ($map in Get-ChildItem -LiteralPath $sourceMaps -Directory) {
    $sourceMapFiles = Get-ChildItem -LiteralPath $map.FullName -File
    $sourceMapNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($file in $sourceMapFiles) { [void]$sourceMapNames.Add($file.Name) }
    $projectMap = Join-Path $projectMaps $map.Name
    foreach ($file in Get-ChildItem -LiteralPath $projectMap -File) {
        if ($file.Name -ne 'scene.json' -and -not $sourceMapNames.Contains($file.Name)) {
            Remove-Item -LiteralPath $file.FullName -Force
        }
    }
    foreach ($file in $sourceMapFiles) {
        if ($file.Name -eq 'map.json') {
            Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $projectMap $file.Name) -Force
        }
    }
}

$numericCompat = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$definedFlagNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$definedSongNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($line in Get-Content -LiteralPath (Join-Path $project 'include/constants/flags.h')) {
    if ($line -match '^\s*#define\s+(FLAG_[A-Za-z0-9_]+)\b') { [void]$definedFlagNames.Add($Matches[1]) }
}
foreach ($line in Get-Content -LiteralPath (Join-Path $project 'include/constants/songs.h')) {
    if ($line -match '^\s*#define\s+(MUS_[A-Za-z0-9_]+)\b') { [void]$definedSongNames.Add($Matches[1]) }
}
foreach ($mapFile in Get-ChildItem -LiteralPath $projectMaps -Recurse -Filter 'map.json') {
    $mapText = Get-Content -Raw -LiteralPath $mapFile.FullName
    foreach ($match in [regex]::Matches($mapText, '"trainer_sight_or_berry_tree_id"\s*:\s*"(BERRY_TREE_[A-Za-z0-9_]+)"')) { [void]$numericCompat.Add($match.Groups[1].Value) }
    foreach ($match in [regex]::Matches($mapText, '"flag"\s*:\s*"(FLAG_[A-Za-z0-9_]+)\s*"')) {
        if (-not $definedFlagNames.Contains($match.Groups[1].Value)) { [void]$numericCompat.Add($match.Groups[1].Value) }
    }
    foreach ($match in [regex]::Matches($mapText, '"music"\s*:\s*"(MUS_[A-Za-z0-9_]+)"')) {
        if (-not $definedSongNames.Contains($match.Groups[1].Value)) { [void]$numericCompat.Add($match.Groups[1].Value) }
    }
}
$numericLines = [Collections.Generic.List[string]]::new()
$numericLines.Add('@ Generated Project-DP numeric compatibility symbols.')
$numericLines.Add('')
foreach ($name in ($numericCompat | Sort-Object)) {
    $numericLines.Add("`t.global $name")
    $numericLines.Add("$name = 0")
}
Write-Utf8CrLf (Join-Path $project 'data/project_dp_link_values.s') ($numericLines -join "`n")

$labels = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$sourceEventScripts = Join-Path $source 'data/event_scripts.s'
foreach ($label in (Get-Labels $sourceEventScripts)) { [void]$labels.Add($label) }

$sourceScriptDir = Join-Path $source 'data/scripts'
$projectScriptDir = Join-Path $project 'data/scripts'
$sourceScriptNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($file in Get-ChildItem -LiteralPath $sourceScriptDir -File) {
    [void]$sourceScriptNames.Add($file.Name)
    foreach ($label in (Get-Labels $file.FullName)) { [void]$labels.Add($label) }
    $destination = Join-Path $projectScriptDir $file.Name
    Stub-File $destination (Get-Labels $file.FullName)
}
foreach ($file in Get-ChildItem -LiteralPath $projectScriptDir -File) {
    if (-not $sourceScriptNames.Contains($file.Name)) { Remove-Item -LiteralPath $file.FullName -Force }
}

foreach ($map in Get-ChildItem -LiteralPath $sourceMaps -Directory) {
    $projectMap = Join-Path $projectMaps $map.Name
    $mapLabels = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($sourceScript in Get-ChildItem -LiteralPath $map.FullName -File -Filter 'scripts.inc') {
        foreach ($label in (Get-Labels $sourceScript.FullName)) { [void]$mapLabels.Add($label) }
    }
    foreach ($label in $mapLabels) { [void]$labels.Add($label) }
    $mapJson = Join-Path $map.FullName 'map.json'
    if (Test-Path -LiteralPath $mapJson -PathType Leaf) {
        foreach ($match in [regex]::Matches((Get-Content -Raw -LiteralPath $mapJson), '"script"\s*:\s*"([A-Za-z_][A-Za-z0-9_]*)"')) {
            if ($match.Groups[1].Value -ne 'NULL') { [void]$labels.Add($match.Groups[1].Value) }
        }
    }
    foreach ($sourceScript in Get-ChildItem -LiteralPath $map.FullName -File -Filter 'scripts.inc') {
        Stub-File (Join-Path $projectMap $sourceScript.Name) (Get-Labels $sourceScript.FullName)
    }
    foreach ($sourceScript in Get-ChildItem -LiteralPath $map.FullName -File -Filter '*.pory') {
        Write-Utf8CrLf (Join-Path $projectMap $sourceScript.Name) '// Project-DP script stub; behavior intentionally disabled.'
    }
}

$eventLines = [Collections.Generic.List[string]]::new()
$eventLines.Add('@ Project-DP script table; all script bodies intentionally disabled.')
$eventLines.Add('')
$eventLines.Add('#include "constants/global.h"')
$eventLines.Add('#include "constants/event_objects.h"')
$eventLines.Add('#include "constants/flags.h"')
$eventLines.Add('#include "constants/items.h"')
$eventLines.Add('#include "constants/map_scripts.h"')
$eventLines.Add('#include "constants/maps.h"')
$eventLines.Add('#include "constants/vars.h"')
$eventLines.Add("`t.include `"asm/macros.inc`"")
$eventLines.Add("`t.include `"asm/macros/event.inc`"")
$eventLines.Add("`t.include `"constants/constants.inc`"")
$eventLines.Add("`t.section .rodata")
$eventLines.Add('')
$eventSourceLines = @(& git -C $project show 'HEAD:data/event_scripts.s' 2>$null)
foreach ($line in $eventSourceLines) {
    if ($line -match '^\s*\.include\s+"data/text/[^" ]+"') {
        $eventLines.Add($line)
    }
}
$eventLines.Add('')
$existingDataLabels = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($dataScript in Get-ChildItem -LiteralPath (Join-Path $project 'data') -File -Filter '*.s') {
    if ($dataScript.Name -ne 'event_scripts.s') {
        foreach ($label in (Get-Labels $dataScript.FullName)) { [void]$existingDataLabels.Add($label) }
    }
}
foreach ($scriptFile in Get-ChildItem -LiteralPath (Join-Path $project 'data/scripts') -File) {
    foreach ($label in (Get-Labels $scriptFile.FullName)) { [void]$existingDataLabels.Add($label) }
}
$allStubLabels = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($label in $labels) { [void]$allStubLabels.Add($label) }
foreach ($label in @(
    'EventScript_FollowerFaceResult', 'EventScript_FollowerGeneric',
    'Common_Movement_WalkDownSlow', 'Common_Movement_WalkDown',
    'Common_Movement_WalkDownFast', 'Common_Movement_WalkDownFaster',
    'Common_Movement_WalkUpSlow', 'Common_Movement_WalkUp',
    'Common_Movement_WalkUpFast', 'Common_Movement_WalkUpFaster',
    'Common_Movement_WalkLeftSlow', 'Common_Movement_WalkLeft',
    'Common_Movement_WalkLeftFast', 'Common_Movement_WalkLeftFaster',
    'Common_Movement_WalkRightSlow', 'Common_Movement_WalkRight',
    'Common_Movement_WalkRightFast', 'Common_Movement_WalkRightFaster'
)) { [void]$allStubLabels.Add($label) }
foreach ($label in ($allStubLabels | Sort-Object)) {
    $eventLines.Add("`t.weak $label")
    $eventLines.Add("$label::")
    $eventLines.Add("`t.byte 0")
    $eventLines.Add('')
}
Write-Utf8CrLf (Join-Path $project 'data/event_scripts.s') ($eventLines -join "`n")

$stubC = [Collections.Generic.List[string]]::new()
$stubC.Add('#include "global.h"')
$stubC.Add('')
$stubC.Add('/* Weak empty bodies for Project-DP script/text references. */')
$compiledLabels = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($includeLine in ($eventLines | Where-Object { $_ -match '^\s*\.include\s+"([^"]+)"' })) {
    if ($Matches[1] -like 'data/scripts/*' -or $Matches[1] -like 'data/text/*') {
        $includedPath = Join-Path $project ($Matches[1].Replace('/', '\'))
        foreach ($label in (Get-Labels $includedPath)) { [void]$compiledLabels.Add($label) }
    }
}
foreach ($dataScript in Get-ChildItem -LiteralPath (Join-Path $project 'data') -File -Filter '*.s') {
    foreach ($line in Get-Content -LiteralPath $dataScript.FullName) {
        if ($line -match '^\s*\.include\s+"(data/scripts|data/text)/([^"]+)"') {
            $includedPath = Join-Path $project ($Matches[1] + '/' + $Matches[2]).Replace('/', '\')
            foreach ($label in (Get-Labels $includedPath)) { [void]$compiledLabels.Add($label) }
        }
    }
}
foreach ($label in ($allStubLabels | Sort-Object)) {
    if (-not $compiledLabels.Contains($label)) {
        $stubC.Add("const u8 $label`[`] = {0};")
    }
}
Write-Utf8CrLf (Join-Path $project 'src/project_dp_script_stubs.c') ($stubC -join "`n")

[pscustomobject][ordered]@{
    maps = @(Get-ChildItem -LiteralPath $sourceMaps -Directory).Count
    layouts = @(Get-ChildItem -LiteralPath $sourceLayouts -Directory).Count
    common_scripts = $sourceScriptNames.Count
    labels_stubbed = $labels.Count
} | ConvertTo-Json -Compress
