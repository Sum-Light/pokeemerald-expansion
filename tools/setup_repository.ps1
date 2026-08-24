[CmdletBinding()]
param(
    [string]$ProjectRoot = "",
    [string]$CodexSkillRoot = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}
if ([string]::IsNullOrWhiteSpace($CodexSkillRoot)) {
    $CodexSkillRoot = Join-Path $env:USERPROFILE ".codex\skills"
}

$ProjectRoot = [IO.Path]::GetFullPath($ProjectRoot).TrimEnd('\')
$CodexSkillRoot = [IO.Path]::GetFullPath($CodexSkillRoot).TrimEnd('\')
$skillName = "pokeemerald-expansion-multiplatform"
$sourceSkill = [IO.Path]::GetFullPath(
    (Join-Path $ProjectRoot ".codex\skills\$skillName")
)
$installedSkill = Join-Path $CodexSkillRoot $skillName

if (-not (Test-Path -LiteralPath (Join-Path $sourceSkill "SKILL.md") -PathType Leaf)) {
    throw "Versioned project Skill was not found: $sourceSkill"
}

New-Item -ItemType Directory -Path $CodexSkillRoot -Force | Out-Null
if (Test-Path -LiteralPath $installedSkill) {
    $item = Get-Item -LiteralPath $installedSkill -Force
    $targets = @($item.Target | ForEach-Object {
        [IO.Path]::GetFullPath([string]$_).TrimEnd('\')
    })
    if ($item.LinkType -ne "Junction" -or $targets -notcontains $sourceSkill) {
        throw "Skill install path already exists and is not the expected junction: $installedSkill"
    }
}
else {
    New-Item -ItemType Junction -Path $installedSkill -Target $sourceSkill | Out-Null
}

Write-Host "Repository setup complete."
Write-Host "  Skill: $installedSkill -> $sourceSkill"
