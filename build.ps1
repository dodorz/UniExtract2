#requires -Version 5.1
<#
  Build script for the C/WinAPI port of Universal Extractor 2.
  Requires MSVC Build Tools (cl.exe, rc.exe) or a Visual Studio installation.
#>
param(
    [switch]$Clean,
    [switch]$Debug,
    [ValidateSet('x64', 'x86', 'arm64')]
    [string]$Arch = 'x86'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $root "build\$Arch"
$objDir = Join-Path $buildDir 'obj'

if ($Clean -and (Test-Path $buildDir)) { Remove-Item $buildDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

function Find-VcVarsAll {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $instances = & $vswhere -all -products * -property installationPath 2>$null
        $inst = $instances |
            Where-Object { Test-Path (Join-Path $_ 'VC\Auxiliary\Build\vcvarsall.bat') } |
            Select-Object -First 1
        if ($inst) { return (Join-Path $inst 'VC\Auxiliary\Build\vcvarsall.bat') }
    }
    $roots = @(
        "${env:ProgramFiles}\Microsoft Visual Studio",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio"
    )
    foreach ($r in $roots) {
        if (-not (Test-Path $r)) { continue }
        $found = Get-ChildItem $r -Recurse -Filter 'vcvarsall.bat' -ErrorAction SilentlyContinue |
                 Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    throw 'Could not find Visual Studio Build Tools (vcvarsall.bat).'
}

$vcvars = Find-VcVarsAll
# On x64 hosts, vcvarsall expects the cross-compiler name 'x64_arm64'
# ('arm64' selects the native ARM64 host toolchain in VS 2026).
$vcArch = if ($Arch -eq 'arm64') { 'x64_arm64' } else { $Arch }
$srcDir = Join-Path $root 'src'
$sources = Get-ChildItem $srcDir -Filter '*.c' | Sort-Object Name | ForEach-Object { '"' + $_.FullName + '"' }
$rcFile = Join-Path $srcDir 'UniExtract.rc'
$rcObj = Join-Path $objDir 'UniExtract.res'
$outExe = Join-Path $buildDir 'UniExtract.exe'
$resObj = Join-Path $objDir 'UniExtract.res'
$crt = if ($Debug) { '/MTd' } else { '/MT' }
$opt = if ($Debug) { '/Od /Zi /RTC1' } else { '/O2 /GL /Gy' }
$linkOpt = if ($Debug) { '/DEBUG' } else { '/LTCG /OPT:REF /OPT:ICF' }
$defs = '/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /DUNICODE /Zc:preprocessor'

$cmd = @"
call "$vcvars" $vcArch >nul
if errorlevel 1 exit /b 1
where cl.exe >nul 2>&1 || (echo MSVC toolchain for $Arch not installed & exit /b 1)
rc.exe /nologo /fo "$resObj" "$rcFile"
if errorlevel 1 exit /b 1
cl.exe /nologo /utf-8 /W3 /MP /EHsc $crt $opt $defs /I"$srcDir" /Fo"$objDir\\" /Fe"$outExe" $($sources -join ' ') "$resObj" /link $linkOpt /STACK:16777216 /SUBSYSTEM:WINDOWS /OUT:"$outExe" kernel32.lib user32.lib gdi32.lib shell32.lib comctl32.lib comdlg32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shlwapi.lib version.lib winhttp.lib crypt32.lib gdiplus.lib msimg32.lib
if errorlevel 1 exit /b 1
echo BUILD_OK "$outExe"
"@

$tmpBat = Join-Path $buildDir 'build.bat'
Set-Content -Path $tmpBat -Value $cmd -Encoding ASCII
$out = cmd /c "`"$tmpBat`"" 2>&1
$code = $LASTEXITCODE
$out | ForEach-Object { Write-Host $_ }
if ($code -ne 0) {
    throw "Build failed with exit code $code"
}
Write-Host "Built: $outExe"





