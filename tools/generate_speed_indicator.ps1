$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing

$patterns = @{
    '2' = @('01110', '10001', '00001', '00010', '00100', '01000', '11111')
    '3' = @('11110', '00001', '00001', '01110', '00001', '00001', '11110')
    '4' = @('00010', '00110', '01010', '10010', '11111', '00010', '00010')
    '5' = @('11111', '10000', '10000', '11110', '00001', '00001', '11110')
    '6' = @('01110', '10000', '10000', '11110', '10001', '10001', '01110')
    '7' = @('11111', '00001', '00010', '00100', '01000', '01000', '01000')
    '8' = @('01110', '10001', '10001', '01110', '10001', '10001', '01110')
    '9' = @('01110', '10001', '10001', '01111', '00001', '00001', '01110')
    'multiply' = @('00000', '10001', '01010', '00100', '01010', '10001', '00000')
    'M' = @('10001', '11011', '10101', '10101', '10001', '10001', '10001')
    'A' = @('01110', '10001', '10001', '11111', '10001', '10001', '10001')
    'X' = @('10001', '10001', '01010', '00100', '01010', '10001', '10001')
}

$labels = @('2x', '3x', '4x', '5x', '6x', '7x', '8x', '9x', 'MAX')
$cellWidth = 24
$cellHeight = 12
$bitmap = [System.Drawing.Bitmap]::new($cellWidth * $labels.Count, $cellHeight)
$key = [System.Drawing.Color]::FromArgb(255, 0, 255)
$white = [System.Drawing.Color]::White
$black = [System.Drawing.Color]::Black

for ($y = 0; $y -lt $bitmap.Height; $y++) {
    for ($x = 0; $x -lt $bitmap.Width; $x++) {
        $bitmap.SetPixel($x, $y, $key)
    }
}

function Draw-Label([string]$label, [int]$cell, [int]$offsetX, [int]$offsetY, [System.Drawing.Color]$color) {
    for ($glyphIndex = 0; $glyphIndex -lt $label.Length; $glyphIndex++) {
        $key = if ($label[$glyphIndex] -ceq 'x') { 'multiply' } else { [string]$label[$glyphIndex] }
        $glyph = $patterns[$key]
        for ($row = 0; $row -lt $glyph.Count; $row++) {
            for ($column = 0; $column -lt 5; $column++) {
                if ($glyph[$row][$column] -eq '1') {
                    $x = $cell * $cellWidth + $offsetX + $glyphIndex * 6 + $column
                    $y = $offsetY + $row
                    $bitmap.SetPixel($x, $y, $color)
                }
            }
        }
    }
}

for ($cell = 0; $cell -lt $labels.Count; $cell++) {
    $label = $labels[$cell]
    $width = $label.Length * 5 + ($label.Length - 1)
    $x = [Math]::Floor(($cellWidth - $width) / 2)
    Draw-Label $label $cell ($x + 1) 3 $black
    Draw-Label $label $cell $x 2 $white
}

$output = Join-Path $PSScriptRoot '..\resources\ui\speed_indicator.bmp'
$directory = Split-Path -Parent $output
[System.IO.Directory]::CreateDirectory($directory) | Out-Null
$bitmap.Save($output, [System.Drawing.Imaging.ImageFormat]::Bmp)
$bitmap.Dispose()

Write-Host "Generated $output"
