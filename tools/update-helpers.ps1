<#
.SYNOPSIS
    Restores/updates UniExtract2 helper binaries (bin/) for the dodorz fork.

.DESCRIPTION
    Two stages:
      1. -Base   : downloads the complete baseline helper set from Bioruebe's
                   update server (recursive 'index' files, MD5 verified). This
                   reproduces the layout UniExtract.au3 expects, since upstream
                   does not commit bin/ to git.
      2. -Upgrade: applies curated upstream upgrades declared in tools/helpers.json
                   (official vendor sites / GitHub releases) over the baseline.

    By default both stages run. Use -Base or -Upgrade to run a single stage,
    and -Only <id,...> to restrict upgrades.

.EXAMPLE
    .\tools\update-helpers.ps1
    .\tools\update-helpers.ps1 -Base
    .\tools\update-helpers.ps1 -Upgrade -Only 7zip,trid,plugin-asar
#>
[CmdletBinding()]
param(
    [string]$Root = $(if ($PSScriptRoot) { Split-Path -Parent $PSScriptRoot } else { (Get-Location).Path }),
    [switch]$Base,
    [switch]$Upgrade,
    [string[]]$Only = @(),
    [switch]$SkipBaseVerify,
    [string]$BaseUrl,
    [int]$TimeoutSec = 120
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$manifest = Get-Content (Join-Path $PSScriptRoot 'helpers.json') -Raw | ConvertFrom-Json
$baseUrl = if ($BaseUrl) { $BaseUrl } else { $manifest.base.url }
$report = [System.Collections.Generic.List[object]]::new()

if (-not $Base -and -not $Upgrade) { $Base = $true; $Upgrade = $true }

function Get-Bytes([string]$Url) {
    $attempt = 0
    while ($attempt -lt 3) {
        $attempt++
        try {
            $response = Invoke-WebRequest -Uri $Url -UseBasicParsing -TimeoutSec $TimeoutSec
            # RawContentStream keeps the exact bytes as sent (avoids text re-encoding)
            if ($response.PSObject.Properties['RawContentStream'] -and $response.RawContentStream) {
                return $response.RawContentStream.ToArray()
            }
            $bytes = $response.Content
            if ($bytes -isnot [byte[]]) { $bytes = [Text.Encoding]::UTF8.GetBytes([string]$bytes) }
            return $bytes
        } catch {
            if ($attempt -eq 3) { throw }
            Start-Sleep -Milliseconds 800
        }
    }
}

function Get-Md5([string]$Path) {
    $md5 = [System.Security.Cryptography.MD5CryptoServiceProvider]::new()
    try {
        $fs = [IO.File]::OpenRead($Path)
        try { return ([BitConverter]::ToString($md5.ComputeHash($fs)) -replace '-', '').ToLower() }
        finally { $fs.Dispose() }
    } finally { $md5.Dispose() }
}

function Save-File([string]$Url, [string]$Destination, [string]$ExpectedMd5 = '') {
    $dir = Split-Path -Parent $Destination
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    if (Test-Path $Destination) {
        $cur = Get-Md5 $Destination
        if (-not $ExpectedMd5 -or $cur -eq $ExpectedMd5.ToLower()) { return 'cached' }
    }
    # Prefer curl.exe (fast, reliable); fall back to the .NET stack
    if (Get-Command curl.exe -ErrorAction SilentlyContinue) {
        & curl.exe -sSL --retry 3 --connect-timeout 30 --max-time 600 -o $Destination $Url
        if ($LASTEXITCODE -eq 0) {
            if ($ExpectedMd5) {
                $got = Get-Md5 $Destination
                if ($got -ne $ExpectedMd5.ToLower()) {
                    Remove-Item $Destination -Force
                    throw "MD5 mismatch for $Destination (expected $ExpectedMd5, got $got)"
                }
            }
            return 'downloaded'
        }
        Write-Host "      (curl failed with exit code $LASTEXITCODE, falling back to Invoke-WebRequest: $Url)"
    }
    try {
        $bytes = Get-Bytes $Url
        [IO.File]::WriteAllBytes($Destination, $bytes)
    } catch {
        # Fall back to curl.exe (handles hosts where the .NET stack stalls)
        if (-not (Get-Command curl.exe -ErrorAction SilentlyContinue)) { throw }
        Write-Host "      (retrying with curl: $Url)"
        & curl.exe -sSL --retry 3 --connect-timeout 30 -o $Destination $Url
        if ($LASTEXITCODE -ne 0) { throw "curl failed with exit code $LASTEXITCODE for $Url" }
    }
    if ($ExpectedMd5) {
        $got = Get-Md5 $Destination
        if ($got -ne $ExpectedMd5.ToLower()) {
            Remove-Item $Destination -Force
            throw "MD5 mismatch for $Destination (expected $ExpectedMd5, got $got)"
        }
    }
    return 'downloaded'
}

function Get-7zExe {
    foreach ($candidate in @('bin/x64/7z.exe', 'bin/x86/7z.exe')) {
        $p = Join-Path $Root $candidate
        if (Test-Path $p) { return $p }
    }
    $cmd = Get-Command 7z.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '7z.exe not found in bin/ or PATH; run -Base first.'
}

function Sync-Baseline {
    Write-Host '=== Stage 1: baseline helper set ===' -ForegroundColor Cyan
    $queue = [System.Collections.Queue]::new()
    $queue.Enqueue('')
    $files = [System.Collections.Generic.List[object]]::new()
    while ($queue.Count -gt 0) {
        $dir = $queue.Dequeue()
        try {
            $txt = [Text.Encoding]::UTF8.GetString((Get-Bytes ($baseUrl + $dir + 'index')))
        } catch {
            Write-Warning "Index unavailable: $dir ($($_.Exception.Message))"
            continue
        }
        foreach ($line in $txt -split "`n" | Where-Object { $_ }) {
            $p = $line -split ','
            if ($p[0].EndsWith('/')) { $queue.Enqueue($p[0]) }
            else { $files.Add([pscustomobject]@{ Path = $p[0]; Size = [int64]$p[1]; MD5 = $p[2] }) }
        }
    }
    $downloaded = 0; $cached = 0; $failed = 0
    $timeout = $TimeoutSec; $skipVerify = [bool]$SkipBaseVerify
    $results = $files | ForEach-Object -Parallel {
        $f = $_; $url = $using:baseUrl + $f.Path
        $dest = Join-Path $using:Root ($f.Path -replace '/', '\')
        $timeout = $using:timeout; $skipVerify = $using:skipVerify
        try {
            $dir = Split-Path -Parent $dest
            if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
            $status = 'downloaded'
            if (Test-Path $dest) {
                $md5 = [System.Security.Cryptography.MD5CryptoServiceProvider]::new()
                try {
                    $fs = [IO.File]::OpenRead($dest)
                    try { $cur = ([BitConverter]::ToString($md5.ComputeHash($fs)) -replace '-', '').ToLower() }
                    finally { $fs.Dispose() }
                } finally { $md5.Dispose() }
                if (-not $skipVerify -and $f.MD5 -and $cur -eq $f.MD5.ToLower()) { $status = 'cached' }
            }
            if ($status -eq 'downloaded') {
                $attempt = 0
                while ($true) {
                    $attempt++
                    try {
                        $response = Invoke-WebRequest -Uri $url -UseBasicParsing -TimeoutSec $timeout
                        if ($response.PSObject.Properties['RawContentStream'] -and $response.RawContentStream) {
                            [IO.File]::WriteAllBytes($dest, $response.RawContentStream.ToArray())
                        } else {
                            $bytes = $response.Content
                            if ($bytes -isnot [byte[]]) { $bytes = [Text.Encoding]::UTF8.GetBytes([string]$bytes) }
                            [IO.File]::WriteAllBytes($dest, $bytes)
                        }
                        break
                    } catch {
                        if ($attempt -ge 3) { throw }
                        Start-Sleep -Milliseconds 800
                    }
                }
                if (-not $skipVerify -and $f.MD5) {
                    $md5 = [System.Security.Cryptography.MD5CryptoServiceProvider]::new()
                    try {
                        $fs = [IO.File]::OpenRead($dest)
                        try { $got = ([BitConverter]::ToString($md5.ComputeHash($fs)) -replace '-', '').ToLower() }
                        finally { $fs.Dispose() }
                    } finally { $md5.Dispose() }
                    if ($got -ne $f.MD5.ToLower()) {
                        Remove-Item $dest -Force
                        throw "MD5 mismatch (expected $($f.MD5), got $got)"
                    }
                }
            }
            [pscustomobject]@{ Path = $f.Path; Status = $status }
        } catch {
            [pscustomobject]@{ Path = $f.Path; Status = "FAILED: $($_.Exception.Message)" }
        }
    } -ThrottleLimit 12
    foreach ($r in $results) {
        if ($r.Status -eq 'downloaded') { $downloaded++ }
        elseif ($r.Status -eq 'cached') { $cached++ }
        else { $failed++; Write-Warning "Failed: $($r.Path) - $($r.Status)" }
    }
    Write-Host "Baseline: $($files.Count) files, $downloaded downloaded, $cached cached, $failed failed"
    $report.Add([pscustomobject]@{ Stage = 'base'; Id = 'baseline'; Version = 'upstream index'; Status = "$(($files.Count - $failed))/$(($files.Count)) OK" })
}

function Apply-Upgrades {
    Write-Host '=== Stage 2: upstream upgrades ===' -ForegroundColor Cyan
    $sevenZip = Get-7zExe
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("uniextract-upgrade-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    try {
        foreach ($u in $manifest.upgrades) {
            if ($Only.Count -gt 0 -and ($Only -notcontains $u.id)) { continue }
            $targets = @()
            try {
                foreach ($a in $u.artifacts) {
                    $name = ($a.url -split '/')[-1]
                    $download = Join-Path $tmp $name
                    Write-Host "  [$($u.id)] fetch $($a.url)"
                    Save-File $a.url $download | Out-Null

                    if ($a.kind -eq 'copy') {
                        foreach ($to in $a.to) {
                            $dest = Join-Path $Root ($to -replace '/', '\')
                            $dir = Split-Path -Parent $dest
                            if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
                            Copy-Item $download $dest -Force
                            $targets += $to
                        }
                    } elseif ($a.kind -eq '7z') {
                        $extractDir = Join-Path $tmp ($name + '.x')
                        if (Test-Path $extractDir) { Remove-Item -Recurse -Force $extractDir }
                        & $sevenZip x -y "-o$extractDir" $download | Out-Null
                        if ($LASTEXITCODE -ne 0) { throw "7-Zip extraction failed for $name" }
                        $all = @(Get-ChildItem -Recurse -File $extractDir)
                        foreach ($m in $a.map) {
                            $hit = $all | Where-Object { $_.Name -ieq $m.match } | Select-Object -First 1
                            if (-not $hit) { throw "Archive $name does not contain '$($m.match)'" }
                            $dest = Join-Path $Root ($m.to -replace '/', '\')
                            $dir = Split-Path -Parent $dest
                            if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
                            Copy-Item $hit.FullName $dest -Force
                            $targets += $m.to
                        }
                    } elseif ($a.kind -eq 'inno') {
                        # Zip containing an Inno Setup installer: extract it, silently install into a temp dir,
                        # then copy the whole payload to the target directory
                        $extractDir = Join-Path $tmp ($name + '.x')
                        if (Test-Path $extractDir) { Remove-Item -Recurse -Force $extractDir }
                        & $sevenZip x -y "-o$extractDir" $download | Out-Null
                        if ($LASTEXITCODE -ne 0) { throw "7-Zip extraction failed for $name" }
                        $setupName = if ($a.setup) { $a.setup } else { $null }
                        if ($setupName) {
                            $setup = Get-ChildItem -Recurse -File $extractDir | Where-Object Name -ieq $setupName | Select-Object -First 1
                        } else {
                            $setup = Get-ChildItem $extractDir -File -Filter *.exe | Select-Object -First 1
                        }
                        if (-not $setup) { throw "No installer executable found in $name" }
                        $instDir = Join-Path $tmp ($name + '.inst')
                        if (Test-Path $instDir) { Remove-Item -Recurse -Force $instDir }
                        $dirArg = '/DIR=' + $instDir
                        $p = Start-Process -FilePath $setup.FullName -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', $dirArg) -Wait -PassThru
                        if ($p.ExitCode -ne 0) { throw "Inno installer exited with code $($p.ExitCode)" }
                        if (-not (Test-Path $instDir)) { throw "Inno installer did not create $instDir" }
                        $dest = Join-Path $Root ($a.to -replace '/', '\')
                        New-Item -ItemType Directory -Force -Path $dest | Out-Null
                        Copy-Item (Join-Path $instDir '*') $dest -Force -Recurse
                        $targets += $a.to
                    } else { throw "Unknown artifact kind: $($a.kind)" }
                }
                foreach ($t in $targets) {
                    $p = Join-Path $Root ($t -replace '/', '\')
                    if (Test-Path $p -PathType Container) { continue }
                    if ($t -notmatch '\.(exe|dll)$') { continue }
                    $b = [IO.File]::ReadAllBytes($p)
                    if ($b.Length -lt 2 -or [char]$b[0] -ne 'M' -or [char]$b[1] -ne 'Z') { throw "Not a valid PE file: $t" }
                }
                Write-Host "  [$($u.id)] OK: $($u.old) -> $($u.version)  ($(($targets | Select-Object -Unique) -join ', '))" -ForegroundColor Green
                $report.Add([pscustomobject]@{ Stage = 'upgrade'; Id = $u.id; Name = $u.name; Version = "$($u.old) -> $($u.version)"; Status = 'OK'; Files = ($targets | Select-Object -Unique) -join ', ' })
            } catch {
                Write-Warning "  [$($u.id)] FAILED: $($_.Exception.Message)"
                $report.Add([pscustomobject]@{ Stage = 'upgrade'; Id = $u.id; Name = $u.name; Version = "$($u.old) -> $($u.version)"; Status = "FAILED: $($_.Exception.Message)" })
            }
        }
    } finally {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
}

if ($Base) { Sync-Baseline }
if ($Upgrade) { Apply-Upgrades }

$md = @('# Helper update report', '', "Generated: $(Get-Date -Format 'yyyy-MM-dd HH:mm')", '', '| Stage | Id | Name | Version | Status |', '|---|---|---|---|---|')
foreach ($r in $report) {
    $md += "| $($r.Stage) | $($r.Id) | $($r.Name) | $($r.Version) | $($r.Status) |"
}
$md | Set-Content (Join-Path $PSScriptRoot 'UPDATE-REPORT.md') -Encoding UTF8
Write-Host "Report written to tools/UPDATE-REPORT.md"
