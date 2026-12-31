<#
.SYNOPSIS
    Ensures the MSVC ARM64 cross-compilation toolchain is available.

.DESCRIPTION
    GitHub-hosted Windows runners usually ship the ARM64 build tools with the
    C++ workload, but not always. This script checks whether
    `vcvarsall.bat arm64` works and, if not, installs the Visual Studio
    component "Microsoft.VisualStudio.Component.VC.Tools.ARM64" via the
    Visual Studio Installer.
#>
$ErrorActionPreference = 'Stop'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found - Visual Studio is not installed.' }

$instances = & $vswhere -all -products * -property installationPath
$inst = $instances |
    Where-Object { Test-Path (Join-Path $_ 'VC\Auxiliary\Build\vcvarsall.bat') } |
    Select-Object -First 1
if (-not $inst) { throw 'No Visual Studio installation with C++ build tools found.' }

$vcvars = Join-Path $inst 'VC\Auxiliary\Build\vcvarsall.bat'
cmd /c "`"$vcvars`" arm64 >nul 2>&1"
if ($LASTEXITCODE -eq 0) {
    Write-Host 'ARM64 MSVC toolchain is available.'
    exit 0
}

Write-Host 'ARM64 MSVC toolchain missing - installing Visual Studio component Microsoft.VisualStudio.Component.VC.Tools.ARM64 ...'
$installerDir = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$setup = @('setup.exe', 'vs_installer.exe') |
    ForEach-Object { Join-Path $installerDir $_ } |
    Where-Object { Test-Path $_ } |
    Select-Object -First 1
if (-not $setup) { throw 'Visual Studio Installer (setup.exe) not found.' }

$p = Start-Process -FilePath $setup -ArgumentList @(
    'modify', '--installPath', "`"$inst`"",
    '--add', 'Microsoft.VisualStudio.Component.VC.Tools.ARM64',
    '--quiet', '--norestart'
) -Wait -PassThru
if ($p.ExitCode -ne 0 -and $p.ExitCode -ne 3010) {
    throw "Visual Studio installer failed with exit code $($p.ExitCode)"
}

cmd /c "`"$vcvars`" arm64 >nul 2>&1"
if ($LASTEXITCODE -ne 0) { throw 'ARM64 MSVC toolchain still unavailable after installation.' }
Write-Host 'ARM64 MSVC toolchain installed.'
