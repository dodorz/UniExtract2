<#
.SYNOPSIS
    Builds the UniExtract2 update site tree for one channel (used by CI and locally).

.DESCRIPTION
    Steps:
      1. Compile UniExtract.exe + both updaters with AutoIt's Aut2Exe (requires AutoIt; skipped with -SkipCompile)
      2. Assemble the program tree via tools/update-helpers.ps1 (baseline restore + curated upgrades) into a staging dir
      3. Copy the freshly compiled executables over the baseline ones
      4. Generate index files + ffmpeg packages/lookups + plugin redirect pages via tools/make-index.ps1
      5. Output layout:  <OutDir>/<channel>/...  and  <OutDir>/geturl/...

    The output is ready to be published to the gh-pages branch, which GitHub Pages
    serves at https://dodorz.github.io/UniExtract2/ (data/ = stable, nightly/ = nightly).

.EXAMPLE
    .\tools\build-update.ps1 -Channel data
    .\tools\build-update.ps1 -Channel nightly -SkipCompile   # reuse the exe already present in the repo root
#>
[CmdletBinding()]
param(
    [ValidateSet('data', 'nightly')] [string]$Channel = 'nightly',
    [string]$RepoRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$OutDir = (Join-Path ([IO.Path]::GetTempPath()) 'uniextract-site'),
    [switch]$SkipCompile,
    [string]$AutoItDir
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# 1. Compile
# ---------------------------------------------------------------------------
function Find-Aut2Exe {
    if ($AutoItDir) { $p = Join-Path $AutoItDir 'Aut2Exe\Aut2exe.exe'; if (Test-Path $p) { return $p } }
    foreach ($candidate in @(
        "$env:ProgramFiles\AutoIt3\Aut2Exe\Aut2exe.exe",
        "${env:ProgramFiles(x86)}\AutoIt3\Aut2Exe\Aut2exe.exe",
        "$env:LOCALAPPDATA\Programs\AutoIt3\Aut2Exe\Aut2exe.exe"
    )) { if (Test-Path $candidate) { return $candidate } }
    $cmd = Get-Command Aut2exe.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return $null
}

if (-not $SkipCompile) {
    $aut2exe = Find-Aut2Exe
    if (-not $aut2exe) { throw "Aut2Exe not found. Install AutoIt (or chocolatey 'autoit') or pass -SkipCompile / -AutoItDir." }
    Write-Host "=== Compiling with $aut2exe ==="
    foreach ($script in @('UniExtract.au3', 'UniExtractUpdater.au3', 'UniExtractUpdater_Elevated.au3')) {
        $expected = [IO.Path]::ChangeExtension((Join-Path $RepoRoot $script), 'exe')
        if (Test-Path $expected) { Remove-Item $expected -Force }
        & $aut2exe /in (Join-Path $RepoRoot $script) /out $expected /x86
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $expected)) { throw "Compilation failed: $script" }
        Write-Host "  built $((Get-Item $expected).Name) ($((Get-Item $expected).Length) bytes)"
    }
}
else { Write-Host '=== Skipping compilation (-SkipCompile) ===' }

# ---------------------------------------------------------------------------
# 2. Assemble the program tree (baseline + upgrades)
# ---------------------------------------------------------------------------
$channelDir = Join-Path $OutDir $Channel
if (Test-Path $channelDir) { Remove-Item -Recurse -Force $channelDir }
New-Item -ItemType Directory -Force -Path $channelDir | Out-Null
Write-Host "=== Assembling program tree into $channelDir ==="

$helpers = Join-Path $PSScriptRoot 'update-helpers.ps1'
& $helpers -Root $channelDir -Base -Upgrade
if ($LASTEXITCODE -ne 0) { throw "update-helpers.ps1 failed" }

# ---------------------------------------------------------------------------
# 3. Overlay the freshly built executables and repository-level files
# ---------------------------------------------------------------------------
Write-Host '=== Overlaying compiled executables ==='
foreach ($exe in @('UniExtract.exe', 'UniExtractUpdater.exe', 'UniExtractUpdater_NoAdmin.exe')) {
    $src = Join-Path $RepoRoot $exe
    if (Test-Path $src) { Copy-Item $src (Join-Path $channelDir $exe) -Force }
}

# ---------------------------------------------------------------------------
# 4. Index files, ffmpeg packages, plugin redirects
# ---------------------------------------------------------------------------
Write-Host '=== Generating index files and geturl lookups ==='
& (Join-Path $PSScriptRoot 'make-index.ps1') `
    -TreeDir $channelDir `
    -GetUrlDir (Join-Path $OutDir 'geturl') `
    -SiteBaseUrl 'https://dodorz.github.io/UniExtract2' `
    -FfmpegSource
if ($LASTEXITCODE -ne 0) { throw "make-index.ps1 failed" }

Write-Host "=== Done. Deploy content: $OutDir (channel: $channelDir, geturl: $(Join-Path $OutDir 'geturl')) ==="
