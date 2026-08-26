[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ProjectRoot,
    [Parameter(Mandatory = $true)][string]$SourceRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$project = [IO.Path]::GetFullPath($ProjectRoot)
$source = [IO.Path]::GetFullPath($SourceRoot)
$utf8 = [Text.UTF8Encoding]::new($false)

function Write-Utf8CrLf([string]$Path, [string]$Text) {
    $Text = [regex]::Replace($Text, '(?m)[ \t]+$', '')
    $normalized = $Text.Replace("`r`n", "`n").Replace("`r", "`n").Replace("`n", "`r`n")
    [IO.File]::WriteAllText($Path, $normalized, $script:utf8)
}

function Read-HeadFile([string]$Path) {
    $lines = @(& git -C $script:project show ("HEAD:" + $Path) 2>$null)
    if ($LASTEXITCODE -ne 0) { throw "Unable to read Expansion baseline from HEAD:$Path" }
    return $lines -join "`n"
}

function Get-Names([string]$Text, [string]$Pattern) {
    $set = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($match in [regex]::Matches($Text, $Pattern)) { [void]$set.Add($match.Groups[1].Value) }
    return ,$set
}

function Get-DefinitionBlock([string]$Text, [string]$TypePattern, [string]$Name) {
    $pattern = '(?ms)^' + $TypePattern + '\s+' + [regex]::Escape($Name) + '\s*\[?\]?\s*=\s*\{.*?^\};\s*'
    $match = [regex]::Match($Text, $pattern)
    if ($match.Success) { return $match.Value.TrimEnd() }
    return $null
}

function Get-DefineBlocks([string]$Text) {
    $blocks = [Collections.Generic.List[object]]::new()
    $lines = $Text -split "`n"
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -notmatch '^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b') { continue }
        $name = $Matches[1]
        $block = [Collections.Generic.List[string]]::new()
        do {
            $line = $lines[$i].TrimEnd("`r")
            $block.Add($line)
            $continues = $line.EndsWith('\')
            if ($continues) { $i++ }
        } while ($continues -and $i -lt $lines.Count)
        $blocks.Add([pscustomobject]@{ Name = $name; Text = ($block -join "`n") })
    }
    return $blocks.ToArray()
}

$dpHeaderPath = Join-Path $project 'include/constants/event_objects.h'
$dpPointerPath = Join-Path $project 'src/data/object_events/object_event_graphics_info_pointers.h'
$dpInfoPath = Join-Path $project 'src/data/object_events/object_event_graphics_info.h'
$dpPicsPath = Join-Path $project 'src/data/object_events/object_event_pic_tables.h'
$dpGraphicsPath = Join-Path $project 'src/data/object_events/object_event_graphics.h'

$dpHeader = [IO.File]::ReadAllText($dpHeaderPath)
$dpPointers = [IO.File]::ReadAllText($dpPointerPath)
$dpInfo = [IO.File]::ReadAllText($dpInfoPath)
$dpPics = [IO.File]::ReadAllText($dpPicsPath)
$dpGraphics = [IO.File]::ReadAllText($dpGraphicsPath)
$expHeader = Read-HeadFile 'include/constants/event_objects.h'
$expPointers = Read-HeadFile 'src/data/object_events/object_event_graphics_info_pointers.h'
$expInfo = Read-HeadFile 'src/data/object_events/object_event_graphics_info.h'
$expPics = Read-HeadFile 'src/data/object_events/object_event_pic_tables.h'
$expGraphics = Read-HeadFile 'src/data/object_events/object_event_graphics.h'
$expPokemonGraphics = Read-HeadFile 'src/data/graphics/pokemon.h'

# Dynamic follower graphics are emitted from pokemon.c in Expansion. Preserve
# Project-DP's versions for its object tables under private names so both data
# graphs can coexist without duplicate global definitions.
foreach ($match in [regex]::Matches($expPokemonGraphics, '(?m)^\s*const\s+u(?:8|16|32)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\[')) {
    $name = $match.Groups[1].Value
    if ($dpGraphics -notmatch ('(?m)^const\s+u(?:8|16|32)\s+' + [regex]::Escape($name) + '\s*\[')) { continue }
    $privateName = 'gProjectDp_' + $name
    $dpGraphics = [regex]::Replace($dpGraphics, '\b' + [regex]::Escape($name) + '\b', $privateName)
    $dpPics = [regex]::Replace($dpPics, '\b' + [regex]::Escape($name) + '\b', $privateName)
}

# Adapt Project-DP's older object-info layout to Expansion's current ABI. All
# DP entries with the removed flag already use no reflection palette when the
# flag is true, so only the new compression bit needs an explicit false value.
$dpInfo = [regex]::Replace(
    $dpInfo,
    '(?m)^\s*\.disableReflectionPaletteLoad\s*=\s*(?:TRUE|FALSE),\s*$',
    '    .compressed = FALSE,')
$dpInfo = $dpInfo.Replace('sPicTable_PechaBerryTree', 'gPicTable_PechaBerryTree')

$dpSubspritesPath = Join-Path $project 'src/data/object_events/object_event_subsprites.h'
$dpSubsprites = [IO.File]::ReadAllText($dpSubspritesPath)
$dpSubsprites = $dpSubsprites.Replace(
    'static const struct SubspriteTable sOamTables_32x32[]',
    'const struct SubspriteTable sOamTables_32x32[]')
$dpSubsprites = $dpSubsprites.Replace(
    'static const struct SubspriteTable sOamTables_64x64[]',
    'const struct SubspriteTable sOamTables_64x64[]')
Write-Utf8CrLf $dpSubspritesPath $dpSubsprites

$guardDefine = '#define GUARD_CONSTANTS_EVENT_OBJECTS_H'
$guardDefineIndex = $dpHeader.IndexOf($guardDefine, [StringComparison]::Ordinal)
if ($guardDefineIndex -lt 0) { throw 'Project-DP event objects include guard was not found.' }
$guardDefineEnd = $guardDefineIndex + $guardDefine.Length
$dpHeader = $dpHeader.Insert($guardDefineEnd, @"


#include "constants/global.h"
#include "constants/map_event_ids.h"

#ifndef LOCALID_PLAYERS_HOUSE_1F_MOM
#define LOCALID_PLAYERS_HOUSE_1F_MOM 1
#endif
"@)

# Project-DP also carries legacy hand-written map local IDs. The generated
# map_event_ids.h from the copied DP map events is authoritative when a name
# exists there; retain each legacy value only as a fallback for removed maps.
$legacyLocalIdStart = $dpHeader.IndexOf('// Object event local ids referenced in C files', [StringComparison]::Ordinal)
if ($legacyLocalIdStart -ge 0) {
    $legacyLocalIdEnd = $dpHeader.IndexOf("`n`n", $legacyLocalIdStart, [StringComparison]::Ordinal)
    if ($legacyLocalIdEnd -lt 0) { throw 'Project-DP legacy local ID block was not terminated.' }
    $legacyLocalIds = $dpHeader.Substring($legacyLocalIdStart, $legacyLocalIdEnd - $legacyLocalIdStart)
    $legacyLocalIds = [regex]::Replace(
        $legacyLocalIds,
        '(?m)^#define\s+([A-Za-z_][A-Za-z0-9_]*)\s+(.+)$',
        "#ifndef `$1`n#define `$1 `$2`n#endif")
    $dpHeader = $dpHeader.Remove($legacyLocalIdStart, $legacyLocalIdEnd - $legacyLocalIdStart).Insert($legacyLocalIdStart, $legacyLocalIds)
}

$dpPointerIds = Get-Names $dpPointers '\[(OBJ_EVENT_GFX_[A-Za-z0-9_]+)\]\s*='
$missingMappings = [Collections.Generic.List[object]]::new()
$seenMissingIds = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($match in [regex]::Matches($expPointers, '(?m)^\s*\[(OBJ_EVENT_GFX_[A-Za-z0-9_]+)\]\s*=\s*&([A-Za-z_][A-Za-z0-9_]*),?\s*$')) {
    $id = $match.Groups[1].Value
    if (-not $dpPointerIds.Contains($id) -and $seenMissingIds.Add($id)) {
        $missingMappings.Add([pscustomobject]@{ Id = $id; Info = $match.Groups[2].Value })
    }
}

# Keep every Project-DP id unchanged. Only identifiers absent from its header
# receive new values, starting at Project-DP's original NUM_OBJ_EVENT_GFX.
$numMatch = [regex]::Match($dpHeader, '(?m)^#define\s+NUM_OBJ_EVENT_GFX\s+(\d+)\s*$')
if (-not $numMatch.Success) { throw 'Project-DP NUM_OBJ_EVENT_GFX was not found.' }
$dpCount = [int]$numMatch.Groups[1].Value
$dpHeaderIds = Get-Names $dpHeader '\b(OBJ_EVENT_GFX_[A-Za-z0-9_]+)\b'
$appendIds = [Collections.Generic.List[string]]::new()
foreach ($mapping in $missingMappings) {
    if (-not $dpHeaderIds.Contains($mapping.Id)) { $appendIds.Add($mapping.Id) }
}
$appendLines = [Collections.Generic.List[string]]::new()
$appendLines.Add('// Expansion object graphics appended after the Project-DP id range.')
for ($i = 0; $i -lt $appendIds.Count; $i++) {
    $appendLines.Add(('#define {0,-44} {1}' -f $appendIds[$i], ($dpCount + $i)))
}
$appendLines.Add(('#define NUM_OBJ_EVENT_GFX {0}' -f ($dpCount + $appendIds.Count)))
$dpHeader = $dpHeader.Remove($numMatch.Index, $numMatch.Length).Insert($numMatch.Index, ($appendLines -join "`n"))

$definedHeaderNames = Get-Names $dpHeader '(?m)^#define\s+([A-Za-z_][A-Za-z0-9_]*)\b'
$extraDefines = [Collections.Generic.List[string]]::new()
$movementText = [IO.File]::ReadAllText((Join-Path $project 'src/event_object_movement.c'))
$paletteNames = Get-Names $movementText '(?m)^#define\s+(OBJ_EVENT_PAL_TAG_[A-Za-z0-9_]+)\b'
foreach ($define in Get-DefineBlocks $expHeader) {
    if ($define.Name -eq 'GUARD_CONSTANTS_EVENT_OBJECTS_H' `
        -or $define.Name -eq 'NUM_OBJ_EVENT_GFX' `
        -or $define.Name -like 'OBJ_EVENT_GFX_*') { continue }
    if (-not $definedHeaderNames.Add($define.Name)) { continue }
    if ($define.Name -like 'OBJ_EVENT_PAL_TAG_*' -and -not $paletteNames.Add($define.Name)) { continue }
    $extraDefines.Add($define.Text)
}
if ($extraDefines.Count -gt 0) {
    $guardIndex = $dpHeader.LastIndexOf('#endif', [StringComparison]::Ordinal)
    $dpHeader = $dpHeader.Insert($guardIndex, ($extraDefines -join "`n") + "`n`n")
}
Write-Utf8CrLf $dpHeaderPath $dpHeader

# Append Expansion-only pointer declarations and entries to the Project-DP
# primary array. Project-DP entries remain first and unchanged.
$declarations = [Collections.Generic.List[string]]::new()
$entries = [Collections.Generic.List[string]]::new()
foreach ($mapping in $missingMappings) {
    if ($dpPointers -notmatch ('extern const struct ObjectEventGraphicsInfo\s+' + [regex]::Escape($mapping.Info) + '\s*;')) {
        $declarations.Add('extern const struct ObjectEventGraphicsInfo ' + $mapping.Info + ';')
    }
    $entries.Add('    [' + $mapping.Id + '] = &' + $mapping.Info + ',')
}
$arrayMarker = 'const struct ObjectEventGraphicsInfo *const gObjectEventGraphicsInfoPointers[NUM_OBJ_EVENT_GFX] = {'
$arrayStart = $dpPointers.IndexOf($arrayMarker, [StringComparison]::Ordinal)
$arrayEnd = $dpPointers.IndexOf('};', $arrayStart, [StringComparison]::Ordinal)
if ($arrayStart -lt 0 -or $arrayEnd -lt 0) { throw 'Project-DP primary object pointer array was not found.' }
$declText = ($declarations -join "`n") + "`n`n"
$dpPointers = $dpPointers.Insert($arrayStart, $declText)
$arrayEnd += $declText.Length
$dpPointers = $dpPointers.Insert($arrayEnd, ($entries -join "`n") + "`n")
Write-Utf8CrLf $dpPointerPath $dpPointers

# Append the concrete Expansion-only graphics info blocks.
$infoBlocks = [Collections.Generic.List[string]]::new()
$picNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($mapping in $missingMappings) {
    if ($dpInfo -match ('\b' + [regex]::Escape($mapping.Info) + '\s*=')) { continue }
    $block = Get-DefinitionBlock $expInfo 'const struct ObjectEventGraphicsInfo' $mapping.Info
    if ($null -eq $block) { throw "Expansion graphics info block not found: $($mapping.Info)" }
    $infoBlocks.Add($block)
    foreach ($match in [regex]::Matches($block, '\b(sPicTable_[A-Za-z0-9_]+)\b')) { [void]$picNames.Add($match.Groups[1].Value) }
}
if ($infoBlocks.Count -gt 0) {
    $dpInfo = $dpInfo.TrimEnd() + "`n`n// Expansion object graphics appended after Project-DP.`n" + ($infoBlocks -join "`n`n") + "`n"
    Write-Utf8CrLf $dpInfoPath $dpInfo
}

$picBlocks = [Collections.Generic.List[string]]::new()
$graphicNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$picSupport = [Collections.Generic.List[string]]::new()
foreach ($line in $expPics -split "`n") {
    if ($line -match '^extern\s+const struct SpriteFrameImage\s+([A-Za-z_][A-Za-z0-9_]*)\[\];' `
        -and $dpPics -notmatch ('\b' + [regex]::Escape($Matches[1]) + '\b')) {
        $picSupport.Add($line.TrimEnd())
    }
}
foreach ($define in Get-DefineBlocks $expPics) {
    if ($define.Name -eq 'POKEBALL_PIC_FRAMES' -and $dpPics -notmatch '(?m)^#define\s+POKEBALL_PIC_FRAMES\b') {
        $picSupport.Add($define.Text)
    }
}
if ($picSupport.Count -gt 0) {
    $dpPics = ($picSupport -join "`n") + "`n`n" + $dpPics
}
foreach ($match in [regex]::Matches($expPics, '(?m)^static const struct SpriteFrameImage\s+(sPicTable_[A-Za-z0-9_]+)\s*\[')) {
    [void]$picNames.Add($match.Groups[1].Value)
}
foreach ($picName in $picNames) {
    if ($dpPics -match ('\b' + [regex]::Escape($picName) + '\s*\[')) { continue }
    $block = Get-DefinitionBlock $expPics 'static const struct SpriteFrameImage' $picName
    if ($null -eq $block) { throw "Expansion sprite frame table not found: $picName" }
    $picBlocks.Add($block)
    foreach ($match in [regex]::Matches($block, '\b(gObjectEventPic_[A-Za-z0-9_]+)\b')) { [void]$graphicNames.Add($match.Groups[1].Value) }
}
if ($picBlocks.Count -gt 0) {
    $dpPics = $dpPics.TrimEnd() + "`n`n// Expansion object graphics appended after Project-DP.`n" + ($picBlocks -join "`n`n") + "`n"
    Write-Utf8CrLf $dpPicsPath $dpPics
}

$graphicsBlocks = [Collections.Generic.List[string]]::new()
foreach ($match in [regex]::Matches($expGraphics, '(?m)^const\s+u(?:8|16|32)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\[')) {
    [void]$graphicNames.Add($match.Groups[1].Value)
}
foreach ($graphicName in $graphicNames) {
    if ($dpGraphics -match ('\b' + [regex]::Escape($graphicName) + '\s*\[')) { continue }
    $pattern = '(?ms)^const\s+u(?:8|16|32)\s+' + [regex]::Escape($graphicName) + '\s*\[[^\]]*\]\s*=.*?;\s*'
    $match = [regex]::Match($expGraphics, $pattern)
    if (-not $match.Success) { throw "Expansion graphics asset declaration not found: $graphicName" }
    $graphicsBlocks.Add($match.Value.TrimEnd())
}
if ($graphicsBlocks.Count -gt 0) {
    $dpGraphics = $dpGraphics.TrimEnd() + "`n`n// Expansion object graphics appended after Project-DP.`n" + ($graphicsBlocks -join "`n") + "`n"
    Write-Utf8CrLf $dpGraphicsPath $dpGraphics
}

[pscustomobject][ordered]@{
    project_dp_count = $dpCount
    expansion_ids_appended = $appendIds.Count
    expansion_pointers_appended = $missingMappings.Count
    expansion_info_appended = $infoBlocks.Count
    expansion_pic_tables_appended = $picBlocks.Count
    expansion_assets_appended = $graphicsBlocks.Count
} | ConvertTo-Json -Compress
