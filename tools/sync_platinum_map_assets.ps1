param(
    [string]$ProjectRoot
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Join-Path $PSScriptRoot '..'
}
$project = [IO.Path]::GetFullPath($ProjectRoot)
$MatrixRoot = Join-Path $project 'imports\platinum\matrix_0000'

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

if (-not (Test-Path -LiteralPath $MatrixRoot -PathType Container)) {
    throw "Matrix asset root not found: $MatrixRoot"
}
$OutputRoot = Join-Path $project 'resources\maps\platinum\matrix_0000'
$output = [IO.Path]::GetFullPath($OutputRoot)
$expected = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($category in @('terrain', 'buildings')) {
    Get-ChildItem -LiteralPath (Join-Path $MatrixRoot $category) -Recurse -Filter '*.glb' | ForEach-Object {
        $relative = $_.FullName.Substring($MatrixRoot.Length).TrimStart('\', '/')
        $destination = Join-Path $output $relative
        Write-BytesIfChanged $destination ([IO.File]::ReadAllBytes($_.FullName))
        $null = $expected.Add([IO.Path]::GetFullPath($destination))
    }
}

foreach ($name in @('manifest.json', 'material_aliases.json')) {
    $source = Join-Path $MatrixRoot $name
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Required matrix metadata not found: $source"
    }
    $destination = Join-Path $output $name
    Write-BytesIfChanged $destination ([IO.File]::ReadAllBytes($source))
    $null = $expected.Add([IO.Path]::GetFullPath($destination))
}

$textureOutput = Join-Path $output 'shared\textures'
[IO.Directory]::CreateDirectory($textureOutput) | Out-Null
$textureCount = 0
Get-ChildItem -LiteralPath (Join-Path $MatrixRoot 'shared\textures') -Filter '*.png' | ForEach-Object {
    $destination = Join-Path $textureOutput ($_.BaseName + '.tga')
    $null = $expected.Add([IO.Path]::GetFullPath($destination))
    $source = [Drawing.Image]::FromFile($_.FullName)
    try {
        $bitmap = [Drawing.Bitmap]::new($source.Width, $source.Height, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            try { $graphics.DrawImageUnscaled($source, 0, 0) } finally { $graphics.Dispose() }
            $rect = [Drawing.Rectangle]::new(0, 0, $bitmap.Width, $bitmap.Height)
            $bits = $bitmap.LockBits($rect, [Drawing.Imaging.ImageLockMode]::ReadOnly,
                                     [Drawing.Imaging.PixelFormat]::Format32bppArgb)
            try {
                $rowBytes = $bitmap.Width * 4
                $pixels = [byte[]]::new($rowBytes * $bitmap.Height)
                for ($y = 0; $y -lt $bitmap.Height; $y++) {
                    $sourceRow = if ($bits.Stride -ge 0) { $y } else { $bitmap.Height - 1 - $y }
                    $sourceAddress = [IntPtr]::Add($bits.Scan0, $sourceRow * [Math]::Abs($bits.Stride))
                    [Runtime.InteropServices.Marshal]::Copy($sourceAddress, $pixels, $y * $rowBytes, $rowBytes)
                }
            } finally { $bitmap.UnlockBits($bits) }
            $tga = [byte[]]::new(18 + $pixels.Length)
            $tga[2] = 2
            $tga[12] = $bitmap.Width -band 0xFF
            $tga[13] = ($bitmap.Width -shr 8) -band 0xFF
            $tga[14] = $bitmap.Height -band 0xFF
            $tga[15] = ($bitmap.Height -shr 8) -band 0xFF
            $tga[16] = 32
            $tga[17] = 0x28
            [Array]::Copy($pixels, 0, $tga, 18, $pixels.Length)
            Write-BytesIfChanged $destination $tga
        } finally { $bitmap.Dispose() }
    } finally { $source.Dispose() }
    $textureCount++
}

$removedCount = 0
foreach ($category in @('terrain', 'buildings', 'shared\textures')) {
    $managedOutput = Join-Path $output $category
    foreach ($file in @(Get-ChildItem -LiteralPath $managedOutput -Recurse -File -ErrorAction SilentlyContinue)) {
        if ($file.Extension -in @('.glb', '.tga', '.bmp') -and -not $expected.Contains($file.FullName)) {
            Remove-Item -LiteralPath $file.FullName -Force
            $removedCount++
        }
    }
}

# Older revisions derived reusable parts by cutting material geometry out of
# source terrain GLBs. Source terrain/building GLBs are now the only catalog
# models, so remove those obsolete generated trees when syncing a new export.
foreach ($legacyName in @('parts', 'scene', 'terrain_editable')) {
    $legacyRoot = [IO.Path]::GetFullPath((Join-Path $output $legacyName))
    if ($legacyRoot.StartsWith($output + [IO.Path]::DirectorySeparatorChar,
                               [StringComparison]::OrdinalIgnoreCase) -and
        (Test-Path -LiteralPath $legacyRoot -PathType Container)) {
        Remove-Item -LiteralPath $legacyRoot -Recurse -Force
    }
}

$glbCount = @(Get-ChildItem -LiteralPath $output -Recurse -Filter '*.glb').Count
[pscustomobject]@{ matrix = 'matrix_0000'; glbs = $glbCount; textures = $textureCount; removed = $removedCount; output = $output } |
    ConvertTo-Json -Compress
