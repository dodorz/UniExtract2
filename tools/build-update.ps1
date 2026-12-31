<#
.SYNOPSIS
    Builds the UniExtract2 update site tree for one channel (used by CI and locally).

.DESCRIPTION
    Steps:
      1. Build UniExtract.exe (C/WinAPI, x86) via build.ps1 and compile the two AutoIt updaters when Aut2Exe is available (skipped with -SkipCompile)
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
    Write-Host '=== Building C/WinAPI program (x86) ==='
    & (Join-Path $RepoRoot 'build.ps1') -Arch x86 -Clean
    $builtExe = Join-Path $RepoRoot 'build\x86\UniExtract.exe'
    if (-not (Test-Path $builtExe)) { throw "build.ps1 did not produce $builtExe" }
    $rootExe = Join-Path $RepoRoot 'UniExtract.exe'
    Copy-Item $builtExe $rootExe -Force
    Write-Host "  built UniExtract.exe ($((Get-Item $rootExe).Length) bytes)"

    # The updater helpers are still AutoIt programs; compile them if AutoIt is available.
    $aut2exe = Find-Aut2Exe
    if (-not $aut2exe) {
        Write-Host 'Aut2Exe not found - skipping updater compilation (baseline updaters will be used).'
    } else {
        Write-Host "=== Compiling updaters with $aut2exe ==="
        $au3check = Join-Path (Split-Path -Parent (Split-Path -Parent $aut2exe)) 'AU3Check.exe'
        if (-not (Test-Path $au3check)) { $au3check = Join-Path (Split-Path -Parent $aut2exe) 'AU3Check.exe' }

        Push-Location $RepoRoot
        try {
            foreach ($script in @('UniExtractUpdater.au3', 'UniExtractUpdater_Elevated.au3')) {
                $directive = (Select-String -Path (Join-Path $RepoRoot $script) -Pattern '^#AutoIt3Wrapper_Outfile=(.+?)\s*$').Matches.Groups[1].Value
                $expected = Join-Path $RepoRoot $directive
                if (Test-Path $expected) { Remove-Item $expected -Force }

                if (Test-Path $au3check) {
                    $checkOut = & $au3check -q (Join-Path $RepoRoot $script) 2>&1 | Out-String
                    Write-Host $checkOut.TrimEnd()
                    if ($checkOut -match '([1-9]\d*) error\(s\)') { throw "Syntax check failed for $script (see AU3Check output above)" }
                }

                $p = Start-Process -FilePath $aut2exe -ArgumentList @('/in', "`"$(Join-Path $RepoRoot $script)`"", '/out', "`"$expected`"", '/x86') -WorkingDirectory $RepoRoot -Wait -PassThru
                if ($p.ExitCode -ne 0 -or -not (Test-Path $expected)) {
                    throw "Compilation failed: $script (Aut2Exe exit code $($p.ExitCode))"
                }
                Write-Host "  built $((Get-Item $expected).Name) ($((Get-Item $expected).Length) bytes)"
            }
        }
        finally { Pop-Location }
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
Write-Host '=== Overlaying repository program files ==='
# Make sure the update tree always carries the fork's own definitions,
# translations and docs even if the upstream baseline index is incomplete.
foreach ($item in @('English.ini', 'def', 'lang', 'support', 'docs')) {
    $src = Join-Path $RepoRoot $item
    if (-not (Test-Path $src)) { continue }
    $dst = Join-Path $channelDir $item
    if ((Get-Item $src).PSIsContainer) {
        if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
        Copy-Item $src $dst -Recurse -Force
    } else {
        Copy-Item $src $dst -Force
    }
}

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
