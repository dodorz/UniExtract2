#requires -Version 5.1
<#
  Build script for the C/WinAPI port of Universal Extractor 2.
  Requires MSVC Build Tools (cl.exe, rc.exe) or a Visual Studio installation.
#>
param(
    [switch]$Clean,
    [switch]$Debug,
    [ValidateSet('x64', 'x86')]
    [string]$Arch = 'x86'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $root "build\$Arch"
$objDir = Join-Path $buildDir 'obj'

if ($Clean -and (Test-Path $buildDir)) { Remove-Item $buildDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

function Find-VcVars {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $inst = & $vswhere -all -products * -latest -property installationPath 2>$null
        if ($inst) {
            $cand = Join-Path $inst 'VC\Auxiliary\Build\vcvars64.bat'
            if ($Arch -eq 'x86') { $cand = Join-Path $inst 'VC\Auxiliary\Build\vcvars32.bat' }
            if (Test-Path $cand) { return $cand }
        }
    }
    $roots = @(
        "${env:ProgramFiles}\Microsoft Visual Studio",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio"
    )
    foreach ($r in $roots) {
        if (-not (Test-Path $r)) { continue }
        $found = Get-ChildItem $r -Recurse -Filter 'vcvars64.bat' -ErrorAction SilentlyContinue |
                 Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    throw 'Could not find Visual Studio Build Tools (vcvars*.bat).'
}

$vcvars = Find-VcVars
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
call "$vcvars" >nul
if errorlevel 1 exit /b 1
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





