#requires -Version 5.1
<#
.SYNOPSIS
    Creates a portable zip package of UniExtract2 for one target architecture.

.DESCRIPTION
    Assembles the runtime tree (UniExtract.exe, helper binaries in bin/, language
    files, extractor definitions, docs/support files and updater executables if
    present) and compresses it into a single zip archive.

    The caller is responsible for restoring bin/ first (tools/update-helpers.ps1).

.PARAMETER Arch
    Target architecture: x86, x64 or arm64. Used for the default output name.

.PARAMETER Exe
    Path to the UniExtract.exe built for that architecture.

.PARAMETER OutFile
    Output zip path. Defaults to dist\UniExtract-<arch>.zip under the repo root.
#>
param(
    [Parameter(Mandatory)]
    [ValidateSet('x86', 'x64', 'arm64')]
    [string]$Arch,
    [Parameter(Mandatory)]
    [string]$Exe,
    [string]$RepoRoot = '',
    [string]$OutFile = '',
    [switch]$KeepStage
)

$ErrorActionPreference = 'Stop'
if (-not $RepoRoot) {
    $scriptDir = $PSScriptRoot
    if (-not $scriptDir) { $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
    $RepoRoot = Split-Path -Parent $scriptDir
}

if (-not (Test-Path $Exe)) { throw "Executable not found: $Exe" }
$Exe = (Resolve-Path $Exe).Path
if (-not $OutFile) { $OutFile = Join-Path $RepoRoot "dist\UniExtract-$Arch.zip" }
$outDir = Split-Path -Parent $OutFile
if ($outDir) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }

if (-not (Test-Path (Join-Path $RepoRoot 'bin'))) {
    throw "bin/ not found in $RepoRoot. Restore the helper binaries first (tools/update-helpers.ps1)."
}
if (-not (Test-Path (Join-Path $RepoRoot 'English.ini'))) {
    throw "English.ini not found in $RepoRoot."
}

$stage = Join-Path ([IO.Path]::GetTempPath()) ("uniextract-pkg-$Arch-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force -Path $stage | Out-Null

try {
    Write-Host "=== Staging portable package ($Arch) ==="

    # Runtime files from the repository
    foreach ($item in @('English.ini', 'def', 'lang', 'bin', 'docs', 'support')) {
        $src = Join-Path $RepoRoot $item
        if (-not (Test-Path $src)) { continue }
        if ((Get-Item $src).PSIsContainer) {
            Copy-Item $src (Join-Path $stage $item) -Recurse -Force
        } else {
            Copy-Item $src (Join-Path $stage $item) -Force
        }
    }

    # Updater helpers are deployment artifacts (not committed to git); include
    # them when they have been restored next to the repository root.
    Get-ChildItem $RepoRoot -Filter 'UniExtractUpdater*.exe' -File -ErrorAction SilentlyContinue |
        ForEach-Object { Copy-Item $_.FullName (Join-Path $stage $_.Name) -Force }

    # Architecture specific main executable
    Copy-Item $Exe (Join-Path $stage 'UniExtract.exe') -Force

    if (Test-Path $OutFile) { Remove-Item $OutFile -Force }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory(
        $stage, $OutFile, [System.IO.Compression.CompressionLevel]::Optimal, $false)

    $sizeMB = [math]::Round((Get-Item $OutFile).Length / 1MB, 1)
    Write-Host "Packaged UniExtract-$Arch -> $OutFile ($sizeMB MB)"
} finally {
    if (-not $KeepStage) { Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue }
}
