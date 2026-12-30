<#
.SYNOPSIS
    Generates the update-site tree for the dodorz/UniExtract2 fork (replaces the
    upstream update.bioruebe.com file distribution + geturl.php redirect service).

.DESCRIPTION
    Walks the assembled program tree and writes an "index" file into every
    directory, byte-compatible with what UniExtract's CheckUpdate()/_UpdateGetIndex()
    expect:
        file line:     <path relative to site root>,<size>,<md5>
        directory line:<path relative to site root>/,<size>
    Directory sizes are computed with the SAME exclusion rules the client applies
    in _UpdateGetSize() (plugins/ffmpeg which are not shipped inside the tree),
    otherwise every update check would report the bin directory as outdated.

    Additionally generates (when -FfmpegSource is given):
        data root:   ffmpeg, ffmpeg-32, ffmpeg-xp          (version text files queried by _UpdateFFmpeg)
        geturl/:     ffmpeg64, ffmpeg32, ffmpegxp32, ffmpegxp64   (text files containing the download URL
                                                              the updater resolves via _INetGetSource)
        geturl/:     ffmpeg-x64.7z, ffmpeg-x86.7z          (archives containing only ffmpeg.exe)
        geturl/:     <plugin>.html                          (static redirect pages for the plugin download
                                                              buttons; OpenURL must append ".html")

    Line endings are LF without CR (the client parses the md5 field verbatim and
    a trailing CR would break the hash comparison).

.EXAMPLE
    .\tools\make-index.ps1 -TreeDir .\site\data
    .\tools\make-index.ps1 -TreeDir .\site\data -GetUrlDir .\site\geturl -FfmpegSource -SiteBaseUrl https://dodorz.github.io/UniExtract2
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$TreeDir,
    [string]$GetUrlDir,
    [string]$SiteBaseUrl = 'https://dodorz.github.io/UniExtract2',
    [switch]$FfmpegSource,
    [string]$SevenZip = "$PSScriptRoot\..\bin\x64\7z.exe"
)

$ErrorActionPreference = 'Stop'
$TreeDir = (Resolve-Path $TreeDir).Path

# Mirrors UniExtract.au3 _UpdateGetSize(): files the client subtracts from local
# directory sizes because they are installed from the main package, not the server.
$script:BinDirExclusions = @(
    'x86\ffmpeg.exe', 'x64\ffmpeg.exe', 'arc_conv.exe', 'Extractor.exe', 'iscab.exe', 'ISTools.dll',
    'umodel.exe', 'SDL2.dll', 'dcp_unpacker.exe', 'ci-extractor.exe', 'gea.dll', 'gentee.dll',
    'dgcac.exe', 'bootimg.exe', 'I5comp.exe', 'ZD50149.DLL', 'ZD51145.DLL'
)

function Get-DirSizeForIndex([string]$Dir, [string]$Root) {
    $size = (Get-ChildItem -LiteralPath $Dir -Recurse -File | Measure-Object Length -Sum).Sum
    if (-not $size) { $size = 0 }

    # Same exclusions the client applies in _UpdateGetSize()
    $relative = $Dir.Substring($Root.Length).TrimStart('\')
    if ($relative -eq 'bin\x86' -or $relative -eq 'bin\x64') {
        $f = Join-Path $Dir 'ffmpeg.exe'
        if (Test-Path $f) { $size -= (Get-Item $f).Length }
    }
    elseif ($relative -eq 'bin') {
        foreach ($ex in $script:BinDirExclusions) {
            $f = Join-Path $Dir $ex
            if (Test-Path $f) { $size -= (Get-Item $f).Length }
        }
    }
    if ($size -lt 0) { $size = 0 }
    return $size
}

function Write-IndexFiles([string]$Root) {
    $count = 0
    $dirs = @(Get-ChildItem -LiteralPath $Root -Recurse -Directory) + $Root
    foreach ($dir in $dirs) {
        $lines = [System.Collections.Generic.List[string]]::new()
        # Subdirectories first (order does not matter for the client)
        foreach ($d in (Get-ChildItem -LiteralPath $dir -Directory)) {
            $rel = $d.FullName.Substring($Root.Length).TrimStart('\').Replace('\', '/')
            $lines.Add("$rel/," + (Get-DirSizeForIndex $d.FullName $Root))
        }
        foreach ($f in (Get-ChildItem -LiteralPath $dir -File)) {
            if ($f.Name -eq 'index') { continue }
            $rel = $f.FullName.Substring($Root.Length).TrimStart('\').Replace('\', '/')
            $md5 = (Get-FileHash -LiteralPath $f.FullName -Algorithm MD5).Hash.ToLower()
            $lines.Add("$rel,$($f.Length),$md5")
        }
        $idx = Join-Path $dir 'index'
        # LF line endings, UTF-8 without BOM
        [IO.File]::WriteAllText($idx, ($lines -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
        $count++
    }
    Write-Host "index files written: $count"
}

# ---------------------------------------------------------------------------
# ffmpeg: fetch latest BtbN builds, detect version, package ffmpeg.exe-only archives
# ---------------------------------------------------------------------------
function Update-Ffmpeg([string]$TreeDir, [string]$GetUrlDir, [string]$SiteBaseUrl) {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("ue-ffmpeg-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $tmp, $GetUrlDir | Out-Null
    try {
        $jobs = @(
            @{ arch = 'win64'; out = 'ffmpeg-x64.7z'; query = 'ffmpeg64' },
            @{ arch = 'win32'; out = 'ffmpeg-x86.7z'; query = 'ffmpeg32' }
        )
        $versions = @{}
        foreach ($j in $jobs) {
            try {
            $zip = Join-Path $tmp "ffmpeg-$($j.arch).7z"
            $url = "https://github.com/BtbN/FFmpeg-Builds/releases/latest/download/ffmpeg-master-latest-$($j.arch)-gpl-shared-7z.zip"
            Write-Host "  [ffmpeg/$($j.arch)] fetching $url"
            curl.exe -sSL --retry 5 --retry-all-errors -C - --connect-timeout 30 -o $zip $url
            if ($LASTEXITCODE -ne 0) { throw "curl failed for $url" }

            $x = Join-Path $tmp $j.arch
            & $SevenZip x -y "-o$x" $zip | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "7z extraction failed for $zip" }
            $exe = Get-ChildItem $x -Recurse -Filter ffmpeg.exe | Select-Object -First 1
            if (-not $exe) { throw "ffmpeg.exe not found in $zip" }

            # Detect version by running the binary (works on the windows CI runner)
            $out = & $exe.FullName -version 2>&1 | Select-Object -First 1
            if ("$out" -match 'ffmpeg version (\S+)') { $v = $Matches[1] } else { $v = 'N-unknown' }
            $versions[$j.arch] = $v
            Write-Host "  [ffmpeg/$($j.arch)] version: $v"

            # Package an archive containing only ffmpeg.exe (updater extracts via: 7z e -ir!ffmpeg.exe)
            $archive = Join-Path $GetUrlDir $j.out
            if (Test-Path $archive) { Remove-Item $archive -Force }
            & $SevenZip a -t7z -mx=9 $archive $exe.FullName | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "7z packaging failed for $archive" }
            }
            catch {
                # Degrade gracefully: a failed ffmpeg fetch must not block the whole build;
                # the affected lookup/version files are simply not written this run
                Write-Warning "  [ffmpeg/$($j.arch)] skipped: $($_.Exception.Message)"
            }
        }

        # geturl lookup files -> the updater reads these and downloads the URL they contain.
        # Only written for archives that were actually packaged this run.
        $dl = @{}
        if ($versions.ContainsKey('win64')) { $dl['ffmpeg64'] = "$SiteBaseUrl/geturl/ffmpeg-x64.7z" }
        if ($versions.ContainsKey('win32')) {
            $dl['ffmpeg32'] = "$SiteBaseUrl/geturl/ffmpeg-x86.7z"
            # no dedicated XP builds anymore; fall back to the 32-bit archive
            $dl['ffmpegxp32'] = "$SiteBaseUrl/geturl/ffmpeg-x86.7z"
            $dl['ffmpegxp64'] = "$SiteBaseUrl/geturl/ffmpeg-x86.7z"
        }
        foreach ($k in $dl.Keys) {
            [IO.File]::WriteAllText((Join-Path $GetUrlDir $k), $dl[$k] + "`n", [Text.UTF8Encoding]::new($false))
        }

        # Version text files queried by UniExtract's _UpdateFFmpeg(): $sUpdateURL & "ffmpeg" & suffix
        # Only written for architectures whose build was fetched successfully
        if ($versions.ContainsKey('win64')) { [IO.File]::WriteAllText((Join-Path $TreeDir 'ffmpeg'),    $versions['win64'] + "`n", [Text.UTF8Encoding]::new($false)) }
        if ($versions.ContainsKey('win32')) { [IO.File]::WriteAllText((Join-Path $TreeDir 'ffmpeg-32'), $versions['win32'] + "`n", [Text.UTF8Encoding]::new($false)) }
        [IO.File]::WriteAllText((Join-Path $TreeDir 'ffmpeg-xp'), "0`n", [Text.UTF8Encoding]::new($false)) ; # no XP-specific builds anymore, never prompt
        Write-Host "  [ffmpeg] version files + geturl lookups written"
    }
    finally { Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue }
}

# ---------------------------------------------------------------------------
# plugin download buttons: OpenURL($sUrlGetUrl & <plugin>) opens these static
# redirect pages (the upstream geturl.php no longer exists)
# ---------------------------------------------------------------------------
function Update-PluginRedirects([string]$GetUrlDir) {
    New-Item -ItemType Directory -Force -Path $GetUrlDir | Out-Null
    # known official pages first, search fallback for the rest
    $plugins = [ordered]@{
        'arc_conv'   = 'http://aluigi.altervista.org/papers.htm#arc_conv'
        'h4sh3m Virtual Apps Dependency Extractor' = $null
        'iscab'      = $null
        'Unreal Engine Resource Viewer' = 'https://www.gildor.org/en/projects/umodel'
        'WinterMute Engine Unpacker' = $null
        'CreateInstall Extractor'    = $null
        'DGCA'       = 'http://www.moon.gr.jp/~kana/dgca/'
        'bootimg'    = $null
        'is5comp'    = 'ftp://ftp.elf.stuba.sk/pub/pc/pack/'
        'WolfDec'    = 'https://github.com/search?q=wolfdec'
        'ExtSIS'     = 'https://sourceforge.net/projects/siscontents/'
        'Bitrock Unpacker' = $null
    }
    foreach ($name in $plugins.Keys) {
        $target = $plugins[$name]
        if (-not $target) { $target = 'https://duckduckgo.com/?q=' + [uri]::EscapeDataString($name + ' download') }
        $html = "<!DOCTYPE html><html><head><meta charset=`"utf-8`"><meta http-equiv=`"refresh`" content=`"0;url=$target`"><title>UniExtract2 plugin</title></head><body>Redirecting to <a href=`"$target`">$target</a></body></html>"
        $safeName = $name -replace '[^\w .-]', '_'
        [IO.File]::WriteAllText((Join-Path $GetUrlDir "$safeName.html"), $html, [Text.UTF8Encoding]::new($false))
    }
    Write-Host "plugin redirect pages written: $($plugins.Count)"
}

# ---------------------------------------------------------------------------
Write-IndexFiles $TreeDir
if ($FfmpegSource) {
    if (-not $GetUrlDir) { throw "-GetUrlDir is required with -FfmpegSource" }
    Update-Ffmpeg $TreeDir $GetUrlDir $SiteBaseUrl
    Update-PluginRedirects $GetUrlDir
}
