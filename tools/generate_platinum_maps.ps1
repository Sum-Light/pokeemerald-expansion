[CmdletBinding()]
param(
    [string]$ProjectRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Join-Path $PSScriptRoot '..'
}
$project = [IO.Path]::GetFullPath($ProjectRoot)
$matrixResourceRoot = Join-Path $project 'resources\maps\platinum\matrix_0000'
$ManifestPath = Join-Path $matrixResourceRoot 'manifest.json'
$mapsRoot = Join-Path $project 'data\maps'
$layoutsRoot = Join-Path $project 'data\layouts'
$mapGroupsPath = Join-Path $mapsRoot 'map_groups.json'
$layoutsPath = Join-Path $layoutsRoot 'layouts.json'
$eventScriptsPath = Join-Path $project 'data\event_scripts.s'
$managedMapPrefix = 'PlatinumMatrix0000_Cell_'
$managedLayoutPrefix = 'LAYOUT_PLATINUM_MATRIX_0000_CELL_'
$managedGroupPrefix = 'gMapGroup_PlatinumMatrix0000_'
$cellsPerGroup = 120
$expectedGroupCount = 4

function Get-CellName([int]$x, [int]$y) {
    return 'PlatinumMatrix0000_Cell_{0:D2}_{1:D2}' -f $x, $y
}

function Get-MapId([int]$x, [int]$y) {
    return 'MAP_PLATINUM_MATRIX_0000_CELL_{0:D2}_{1:D2}' -f $x, $y
}

function Get-LayoutId([int]$x, [int]$y) {
    return 'LAYOUT_PLATINUM_MATRIX_0000_CELL_{0:D2}_{1:D2}' -f $x, $y
}

function Get-GroupName([int]$index) {
    return 'gMapGroup_PlatinumMatrix0000_{0:D2}' -f $index
}

function Write-AsciiText([string]$path, [string]$text) {
    if ((Test-Path -LiteralPath $path -PathType Leaf) -and
        [IO.File]::ReadAllText($path) -ceq $text) {
        return
    }
    [IO.Directory]::CreateDirectory((Split-Path -Parent $path)) | Out-Null
    [IO.File]::WriteAllText($path, $text, [Text.Encoding]::ASCII)
}

function Write-Utf8Text([string]$path, [string]$text) {
    if ((Test-Path -LiteralPath $path -PathType Leaf) -and
        [IO.File]::ReadAllText($path) -ceq $text) {
        return
    }
    [IO.Directory]::CreateDirectory((Split-Path -Parent $path)) | Out-Null
    [IO.File]::WriteAllText($path, $text, [Text.UTF8Encoding]::new($false))
}

function Write-BytesIfChanged([string]$path, [byte[]]$bytes) {
    if (Test-Path -LiteralPath $path -PathType Leaf) {
        $existing = [IO.File]::ReadAllBytes($path)
        if ($existing.Length -eq $bytes.Length) {
            $same = $true
            for ($i = 0; $i -lt $bytes.Length; $i++) {
                if ($existing[$i] -ne $bytes[$i]) {
                    $same = $false
                    break
                }
            }
            if ($same) { return }
        }
    }
    [IO.Directory]::CreateDirectory((Split-Path -Parent $path)) | Out-Null
    [IO.File]::WriteAllBytes($path, $bytes)
}

function Write-JsonFile([string]$path, $value) {
    $compact = $value | ConvertTo-Json -Depth 100 -Compress
    $builder = [Text.StringBuilder]::new()
    $indent = 0
    $inString = $false
    $escaped = $false
    for ($i = 0; $i -lt $compact.Length; $i++) {
        $character = $compact[$i]
        if ($inString) {
            [void]$builder.Append($character)
            if ($escaped) {
                $escaped = $false
            } elseif ($character -eq '\') {
                $escaped = $true
            } elseif ($character -eq '"') {
                $inString = $false
            }
            continue
        }
        switch ($character) {
            '"' {
                $inString = $true
                [void]$builder.Append($character)
            }
            { $_ -eq '{' -or $_ -eq '[' } {
                [void]$builder.Append($character)
                $indent++
                $closing = if ($character -eq '{') { '}' } else { ']' }
                if ($i + 1 -lt $compact.Length -and $compact[$i + 1] -ne $closing) {
                    [void]$builder.Append("`n")
                    [void]$builder.Append(' ' * ($indent * 2))
                }
            }
            { $_ -eq '}' -or $_ -eq ']' } {
                $indent--
                $opening = if ($character -eq '}') { '{' } else { '[' }
                if ($i -gt 0 -and $compact[$i - 1] -ne $opening) {
                    [void]$builder.Append("`n")
                    [void]$builder.Append(' ' * ($indent * 2))
                }
                [void]$builder.Append($character)
            }
            ',' {
                [void]$builder.Append(",`n")
                [void]$builder.Append(' ' * ($indent * 2))
            }
            ':' { [void]$builder.Append(': ') }
            default { [void]$builder.Append($character) }
        }
    }
    Write-Utf8Text $path ($builder.ToString() + "`n")
}

function Add-UInt16([Collections.Generic.List[byte]]$bytes, [int]$value) {
    $bytes.Add([byte]($value -band 0xFF))
    $bytes.Add([byte](($value -shr 8) -band 0xFF))
}

if (-not (Test-Path -LiteralPath $ManifestPath -PathType Leaf)) {
    throw "Manifest not found: $ManifestPath"
}

$manifest = Get-Content -Raw -LiteralPath $ManifestPath | ConvertFrom-Json
if ([int]$manifest.schema_version -ne 5 -or [int]$manifest.matrix.id -ne 0) {
    throw 'Expected matrix 0000 manifest schema 5.'
}
if ([int]$manifest.matrix.width -ne 30 -or [int]$manifest.matrix.height -ne 30) {
    throw 'Expected a 30x30 matrix.'
}
$collisionFormat = $manifest.collision_format
if ([int]$collisionFormat.schema_version -ne 1 -or
    [int]$collisionFormat.terrain_width -ne 32 -or
    [int]$collisionFormat.terrain_height -ne 32 -or
    [string]$collisionFormat.terrain_order -ne 'row_major' -or
    [int]$collisionFormat.collision_mask -ne 0x8000 -or
    [int]$collisionFormat.behavior_mask -ne 0x00FF -or
    [int]$collisionFormat.source_units_per_tile -ne 16 -or
    [int]$collisionFormat.source_units_per_world_unit -ne 16 -or
    [string]$collisionFormat.axes -ne '+x_right,+y_up,+z_down') {
    throw 'Unsupported collision format in the Platinum manifest.'
}

$collisionByKey = @{}
$collisionMapIdByKey = @{}
foreach ($asset in @($manifest.collision_assets)) {
    $key = [string]$asset.key
    $mapId = [int]$asset.map_id
    if ($key -ne ('map_{0:D4}_collision' -f $mapId) -or $collisionByKey.ContainsKey($key)) {
        throw "Duplicate or empty collision key: $key"
    }
    $raw = [Convert]::FromBase64String([string]$asset.terrain_attributes.data_base64)
    if ([int]$asset.terrain_attributes.byte_length -ne 2048 -or $raw.Length -ne 2048) {
        throw "Collision asset '$key' is not 2048 bytes."
    }
    $values = [UInt16[]]::new(1024)
    for ($i = 0; $i -lt $values.Length; $i++) {
        $values[$i] = [BitConverter]::ToUInt16($raw, $i * 2)
    }
    $collisionByKey[$key] = $values
    $collisionMapIdByKey[$key] = $mapId
}

$sourceAssetByKey = @{}
foreach ($asset in @($manifest.assets.terrain) + @($manifest.assets.buildings)) {
    $key = [string]$asset.key
    if ([string]::IsNullOrWhiteSpace($key) -or $sourceAssetByKey.ContainsKey($key)) {
        throw "Duplicate or empty source asset key: $key"
    }
    $sourceAssetByKey[$key] = $asset
}

$cellsByCoord = @{}
foreach ($cell in @($manifest.cells)) {
    $x = [int]$cell.x
    $y = [int]$cell.y
    $coord = "$x,$y"
    if ($x -lt 0 -or $x -ge 30 -or $y -lt 0 -or $y -ge 30 -or $cellsByCoord.ContainsKey($coord)) {
        throw "Duplicate or out-of-range cell: $coord"
    }
    if (-not $collisionByKey.ContainsKey([string]$cell.collision_asset_key)) {
        throw "Cell $coord has no collision asset."
    }
    if ($collisionMapIdByKey[[string]$cell.collision_asset_key] -ne [int]$cell.map_id) {
        throw "Cell $coord collision asset does not match its map ID."
    }
    if (-not $sourceAssetByKey.ContainsKey([string]$cell.terrain_asset_key)) {
        throw "Cell $coord has no terrain source asset."
    }
    if ([int]$cell.altitude -lt 0 -or [int]$cell.altitude -gt 30) {
        throw "Cell $coord altitude cannot fit the native map elevation field."
    }
    foreach ($building in @($cell.buildings)) {
        if (-not $sourceAssetByKey.ContainsKey([string]$building.asset_key)) {
            throw "Cell $coord references an unknown building asset."
        }
    }
    $cellsByCoord[$coord] = $cell
}

$sortedCells = @($manifest.cells) | Sort-Object @{ Expression = { [int]$_.y } }, @{ Expression = { [int]$_.x } }
if ($sortedCells.Count -gt $cellsPerGroup * $expectedGroupCount) {
    throw "Matrix has too many cells for $expectedGroupCount groups."
}

$mapGroups = Get-Content -Raw -LiteralPath $mapGroupsPath | ConvertFrom-Json
$currentGroupOrder = @($mapGroups.group_order)
$managedGroupOrder = 0..($expectedGroupCount - 1) | ForEach-Object { Get-GroupName $_ }
$existingManagedGroupOrder = @($currentGroupOrder | Where-Object { ([string]$_).StartsWith($managedGroupPrefix) })
$existingManagedProperties = @($mapGroups.PSObject.Properties.Name | Where-Object { ([string]$_).StartsWith($managedGroupPrefix) })
if ($existingManagedGroupOrder.Count -eq 0) {
    if ($existingManagedProperties.Count -ne 0) {
        throw 'Managed map groups exist outside group_order; an explicit save migration is required.'
    }
    $mapGroups.group_order = @($currentGroupOrder + $managedGroupOrder)
} else {
    $groupOrderMatches = $existingManagedGroupOrder.Count -eq $managedGroupOrder.Count
    for ($i = 0; $groupOrderMatches -and $i -lt $managedGroupOrder.Count; $i++) {
        $groupOrderMatches = [string]$existingManagedGroupOrder[$i] -eq [string]$managedGroupOrder[$i]
    }
    if (-not $groupOrderMatches) {
        throw 'Managed map groups were reordered or partially removed; an explicit save migration is required.'
    }
    foreach ($groupName in $managedGroupOrder) {
        if ($mapGroups.PSObject.Properties.Name -notcontains $groupName) {
            throw "Managed map group '$groupName' is missing; an explicit save migration is required."
        }
    }
}

$mapNameByCoord = @{}
foreach ($cell in $sortedCells) {
    $mapNameByCoord["$([int]$cell.x),$([int]$cell.y)"] = Get-CellName ([int]$cell.x) ([int]$cell.y)
}

$registeredNames = [Collections.Generic.List[string]]::new()
foreach ($groupName in $managedGroupOrder) {
    if ($mapGroups.PSObject.Properties.Name -contains $groupName) {
        foreach ($name in @($mapGroups.$groupName)) {
            if ($registeredNames.Contains([string]$name)) { throw "Duplicate registered map: $name" }
            $registeredNames.Add([string]$name)
        }
    }
}
foreach ($name in $registeredNames) {
    if (-not $mapNameByCoord.ContainsValue($name)) {
        throw "Registered map '$name' disappeared from the manifest; an explicit save migration is required."
    }
}
foreach ($cell in $sortedCells) {
    $name = $mapNameByCoord["$([int]$cell.x),$([int]$cell.y)"]
    if (-not $registeredNames.Contains($name)) { $registeredNames.Add($name) }
}
if ($registeredNames.Count -gt $cellsPerGroup * $expectedGroupCount) {
    throw 'The stable map registry exceeds its configured group capacity.'
}
for ($groupIndex = 0; $groupIndex -lt $expectedGroupCount; $groupIndex++) {
    $groupName = Get-GroupName $groupIndex
    $start = $groupIndex * $cellsPerGroup
    $count = [Math]::Min($cellsPerGroup, [Math]::Max(0, $registeredNames.Count - $start))
    $names = if ($count -gt 0) { @($registeredNames.GetRange($start, $count)) } else { @() }
    if ($mapGroups.PSObject.Properties.Name -contains $groupName) {
        $mapGroups.$groupName = $names
    } else {
        $mapGroups | Add-Member -NotePropertyName $groupName -NotePropertyValue $names
    }
}

foreach ($property in @($mapGroups.PSObject.Properties)) {
    if ($property.Name.StartsWith($managedGroupPrefix) -and $managedGroupOrder -notcontains $property.Name) {
        $mapGroups.PSObject.Properties.Remove($property.Name)
    }
}
Write-JsonFile $mapGroupsPath $mapGroups

$layoutsJson = Get-Content -Raw -LiteralPath $layoutsPath | ConvertFrom-Json
$managedLayouts = [Collections.Generic.List[object]]::new()

$existingManagedMaps = Get-ChildItem -LiteralPath $mapsRoot -Directory -Filter "$managedMapPrefix*" -ErrorAction SilentlyContinue
foreach ($directory in @($existingManagedMaps)) {
    if (-not $mapNameByCoord.ContainsValue($directory.Name)) {
        throw "Stale generated map directory requires an explicit migration: $($directory.FullName)"
    }
}

foreach ($cell in $sortedCells) {
    $x = [int]$cell.x
    $y = [int]$cell.y
    $coord = "$x,$y"
    $mapName = $mapNameByCoord[$coord]
    $mapId = Get-MapId $x $y
    $layoutId = Get-LayoutId $x $y
    $layoutName = "${mapName}_Layout"
    $mapDirectory = Join-Path $mapsRoot $mapName
    $layoutDirectory = Join-Path $layoutsRoot $mapName
    [IO.Directory]::CreateDirectory($mapDirectory) | Out-Null
    [IO.Directory]::CreateDirectory($layoutDirectory) | Out-Null

    $connections = [Collections.Generic.List[object]]::new()
    foreach ($connectionSpec in @(
        @{ dx = 0; dy = -1; direction = 'up' },
        @{ dx = 0; dy = 1; direction = 'down' },
        @{ dx = -1; dy = 0; direction = 'left' },
        @{ dx = 1; dy = 0; direction = 'right' }
    )) {
        $targetCoord = "$($x + $connectionSpec.dx),$($y + $connectionSpec.dy)"
        if ($mapNameByCoord.ContainsKey($targetCoord)) {
            $target = $cellsByCoord[$targetCoord]
            $connections.Add([ordered]@{
                map = Get-MapId ([int]$target.x) ([int]$target.y)
                offset = 0
                direction = $connectionSpec.direction
            })
        }
    }

    $mapData = [ordered]@{
        id = $mapId
        name = $mapName
        layout = $layoutId
        music = 'MUS_ROUTE101'
        region_map_section = 'MAPSEC_NONE'
        requires_flash = $false
        weather = 'WEATHER_SUNNY'
        map_type = 'MAP_TYPE_ROUTE'
        allow_cycling = $true
        allow_escaping = $false
        allow_running = $true
        show_map_name = $false
        battle_scene = 'MAP_BATTLE_SCENE_NORMAL'
        shared_scripts_map = 'PlatinumMatrix0000'
        connections = if ($connections.Count -gt 0) { @($connections) } else { $null }
        object_events = @()
        warp_events = @()
        coord_events = @()
        bg_events = @()
    }
    Write-JsonFile (Join-Path $mapDirectory 'map.json') $mapData

    $attributes = $collisionByKey[[string]$cell.collision_asset_key]
    $mapBytes = [Collections.Generic.List[byte]]::new(2048)
    $elevation = ((([int][Math]::Floor(([int]$cell.altitude) / 2)) -band 0xF) -shl 12)
    foreach ($attribute in $attributes) {
        $behavior = $attribute -band 0xFF
        $metatile = if ($behavior -eq 0x10 -or $behavior -eq 0x13 -or $behavior -eq 0x15) {
            0x170
        } elseif ($behavior -eq 0x02) {
            0x00D
        } elseif ($behavior -eq 0x03) {
            0x015
        } else {
            0x001
        }
        $packed = $metatile -bor $elevation
        if (($attribute -band 0x8000) -ne 0) { $packed = $packed -bor 0x0400 }
        Add-UInt16 $mapBytes $packed
    }
    Write-BytesIfChanged (Join-Path $layoutDirectory 'map.bin') ($mapBytes.ToArray())
    Write-BytesIfChanged (Join-Path $layoutDirectory 'border.bin') ([byte[]](0xD4, 0x01, 0xD5, 0x01, 0xDC, 0x01, 0xDD, 0x01))

    $managedLayouts.Add([ordered]@{
        id = $layoutId
        name = $layoutName
        width = 32
        height = 32
        primary_tileset = 'gTileset_General'
        secondary_tileset = 'gTileset_Petalburg'
        border_filepath = "data/layouts/$mapName/border.bin"
        blockdata_filepath = "data/layouts/$mapName/map.bin"
    })

}

$generatedLayoutById = @{}
foreach ($layout in $managedLayouts) { $generatedLayoutById[[string]$layout.id] = $layout }
$stableLayouts = [Collections.Generic.List[object]]::new()
foreach ($layout in @($layoutsJson.layouts)) {
    $id = [string]$layout.id
    if ($id.StartsWith($managedLayoutPrefix)) {
        if (-not $generatedLayoutById.ContainsKey($id)) {
            throw "Registered layout '$id' disappeared from the manifest; an explicit save migration is required."
        }
        $stableLayouts.Add($generatedLayoutById[$id])
        $generatedLayoutById.Remove($id)
    } else {
        $stableLayouts.Add($layout)
    }
}
foreach ($layout in $managedLayouts) {
    if ($generatedLayoutById.ContainsKey([string]$layout.id)) {
        $stableLayouts.Add($layout)
        $generatedLayoutById.Remove([string]$layout.id)
    }
}
$layoutsJson.layouts = @($stableLayouts)
Write-JsonFile $layoutsPath $layoutsJson

$eventScripts = Get-Content -Raw -LiteralPath $eventScriptsPath
if ($eventScripts -notmatch '(?m)^\s*\.include "data/scripts/platinum_matrix_0000\.inc"') {
    $eventScripts = $eventScripts.TrimEnd([char[]]"`r`n") +
        "`n`n.include `"data/scripts/platinum_matrix_0000.inc`"`n"
    Write-AsciiText $eventScriptsPath $eventScripts
}
Write-AsciiText (Join-Path $project 'data\scripts\platinum_matrix_0000.inc') ("PlatinumMatrix0000_MapScripts::`n`t.byte 0`n")

[pscustomobject][ordered]@{
    matrix = 'matrix_0000'
    maps = $sortedCells.Count
    groups = $expectedGroupCount
    layouts = $managedLayouts.Count
    start_map = Get-MapId 3 27
} | ConvertTo-Json -Compress
