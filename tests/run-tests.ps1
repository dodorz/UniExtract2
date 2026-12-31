#requires -Version 5.1
<#
.SYNOPSIS
    End-to-end extraction tests for the C/WinAPI port of UniExtract2.

.DESCRIPTION
    Generates small test fixtures with the bundled helper binaries (7-Zip,
    makecab, sqlite3, arc, zpaq, lzip, lzop, lconvert, ...) and synthetic
    files for formats that have no generator (ISO 9660, PDF, GNU .mo, uuencode),
    then runs UniExtract.exe in silent mode and verifies the extracted files.

    The tests are run automatically by the GitHub Actions workflows on every
    build / release / nightly update.

.PARAMETER Exe
    Path to the UniExtract.exe to test. Defaults to build\x86\UniExtract.exe.

.PARAMETER WorkDir
    Working directory for fixtures and output. A temporary directory is used
    by default and removed afterwards unless -KeepWork is specified.

.PARAMETER Filter
    Only run test cases whose name matches this wildcard pattern.
#>
param(
    [string]$Exe = '',
    [string]$RepoRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$WorkDir = '',
    [string]$Filter = '*',
    [switch]$KeepWork,
    [int]$TimeoutSec = 120
)

$ErrorActionPreference = 'Stop'

if (-not $Exe) { $Exe = Join-Path $RepoRoot 'build\x86\UniExtract.exe' }
if (-not (Test-Path $Exe)) { throw "UniExtract.exe not found: $Exe (build it first: ./build.ps1 -Arch x86)" }
$Exe = (Resolve-Path $Exe).Path

$bin = Join-Path $RepoRoot 'bin'
$z7 = Join-Path $bin 'x64\7z.exe'
if (-not (Test-Path $z7)) { $z7 = Join-Path $bin 'x86\7z.exe' }
if (-not (Test-Path $z7)) {
    throw "Helper binaries not found in $bin. Run ./tools/update-helpers.ps1 -Base -Upgrade first."
}
foreach ($f in @('English.ini', 'def\registry.ini', 'lang')) {
    if (-not (Test-Path (Join-Path $RepoRoot $f))) { throw "Missing deployment file: $f" }
}

if (-not $WorkDir) {
    $WorkDir = Join-Path ([IO.Path]::GetTempPath()) ('uniextract-tests-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
}
$WorkDir = [IO.Path]::GetFullPath($WorkDir)
$fxDir = Join-Path $WorkDir 'fixtures'
$sampleDir = Join-Path $PSScriptRoot 'samples'
$outRoot = Join-Path $WorkDir 'out'
$settingsDir = Join-Path $WorkDir 'settings'
Remove-Item $WorkDir -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $fxDir, $outRoot, $settingsDir | Out-Null

# The executable resolves bin/, def/, lang/ and English.ini relative to its
# own directory, so stage it inside the repository root under a test name.
$stagedExe = Join-Path $RepoRoot 'UniExtract.test.exe'
Copy-Item $Exe $stagedExe -Force

$oldSettingsEnv = $env:UNIEXTRACT_SETTINGS_DIR
$env:UNIEXTRACT_SETTINGS_DIR = $settingsDir

# ---------------------------------------------------------------------------
# Native helper for synthetic fixtures (no external tools needed)
# ---------------------------------------------------------------------------
Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Text;

public static class UniTestFx
{
    // GNU gettext .mo file with one message (Hello -> Hallo)
    public static void MakeMo(string path)
    {
        using (var ms = new MemoryStream())
        using (var bw = new BinaryWriter(ms))
        {
            bw.Write(unchecked((int)0x950412de));      // magic (little endian)
            bw.Write((uint)0);              // revision
            bw.Write((uint)1);              // number of strings
            bw.Write((uint)28);             // offset of original table
            bw.Write((uint)36);             // offset of translation table
            bw.Write((uint)0);              // hash table size
            bw.Write((uint)0);              // hash table offset
            bw.Write((uint)5);              // length of "Hello" (without NUL)
            bw.Write((uint)44);             // offset of original string
            bw.Write((uint)5);              // length of "Hallo"
            bw.Write((uint)50);             // offset of translation string
            bw.Write(Encoding.ASCII.GetBytes("Hello\0"));
            bw.Write(Encoding.ASCII.GetBytes("Hallo\0"));
            bw.Flush();
            File.WriteAllBytes(path, ms.ToArray());
        }
    }

    static char Enc6(int v) { return (char)(v == 0 ? 96 : v + 32); }

    // uuencoded file containing one text file
    public static void MakeUu(string path, string fileName, string content)
    {
        byte[] data = Encoding.ASCII.GetBytes(content);
        var sb = new StringBuilder();
        // uudeview only recognises uuencoded blocks after a mail header
        sb.Append("From: uniextract@example.com\r\n\r\n");
        sb.Append("begin 644 ").Append(fileName).Append("\r\n");
        for (int i = 0; i < data.Length; i += 45)
        {
            int n = Math.Min(45, data.Length - i);
            sb.Append(Enc6(n));
            for (int j = 0; j < n; j += 3)
            {
                int b0 = data[i + j];
                int b1 = j + 1 < n ? data[i + j + 1] : 0;
                int b2 = j + 2 < n ? data[i + j + 2] : 0;
                int v = (b0 << 16) | (b1 << 8) | b2;
                sb.Append(Enc6((v >> 18) & 0x3F));
                sb.Append(Enc6((v >> 12) & 0x3F));
                sb.Append(Enc6((v >> 6) & 0x3F));
                sb.Append(Enc6(v & 0x3F));
            }
            sb.Append("\r\n");
        }
        sb.Append("`\r\nend\r\n");
        File.WriteAllText(path, sb.ToString(), Encoding.ASCII);
    }

    // Minimal single-page PDF with one text string
    public static void MakePdf(string path, string text)
    {
        string[] objs = new string[]
        {
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 200] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
            "<< /Length 62 >>\nstream\nBT /F1 12 Tf 20 100 Td (" + text + ") Tj ET\nendstream",
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"
        };
        var sb = new StringBuilder();
        sb.Append("%PDF-1.4\n");
        var offsets = new System.Collections.Generic.List<int>();
        for (int i = 0; i < objs.Length; i++)
        {
            offsets.Add(sb.Length);
            sb.Append(i + 1).Append(" 0 obj\n").Append(objs[i]).Append("\nendobj\n");
        }
        int xref = sb.Length;
        sb.Append("xref\n0 ").Append(objs.Length + 1).Append("\n");
        sb.Append("0000000000 65535 f \n");
        foreach (int off in offsets) sb.Append(off.ToString("D10")).Append(" 00000 n \n");
        sb.Append("trailer\n<< /Size ").Append(objs.Length + 1).Append(" /Root 1 0 R >>\nstartxref\n").Append(xref).Append("\n%%EOF\n");
        File.WriteAllText(path, sb.ToString(), Encoding.ASCII);
    }

    // Minimal ISO 9660 image containing one file HELLO.TXT
    public static void MakeIso(string path, string content)
    {
        int sector = 2048;
        byte[] data = Encoding.ASCII.GetBytes(content);
        int fileSectors = (data.Length + sector - 1) / sector;
        if (fileSectors < 1) fileSectors = 1;
        int rootLba = 20, fileLba = 21, total = fileLba + fileSectors;
        byte[] img = new byte[total * sector];

        // Primary Volume Descriptor (sector 16)
        int p = 16 * sector;
        img[p] = 1;
        Encoding.ASCII.GetBytes("CD001").CopyTo(img, p + 1);
        img[p + 6] = 1;
        for (int i = 0; i < 32; i++) img[p + 8 + i] = (byte)' ';
        Encoding.ASCII.GetBytes("UETEST").CopyTo(img, p + 40);
        Both32(img, p + 80, (uint)total);
        Both16(img, p + 120, 1);
        Both16(img, p + 124, 1);
        Both16(img, p + 128, (ushort)sector);
        Both32(img, p + 132, 10);
        img[p + 140] = 18;                       // L path table location
        img[p + 151] = 19;                       // M path table location (big endian)
        PutDirRec(img, p + 156, new byte[] { 0 }, (uint)rootLba, (uint)sector, 2);
        for (int i = 190; i < 318; i++) img[p + i] = (byte)' ';   // volume set id
        for (int i = 318; i < 446; i++) img[p + i] = (byte)' ';   // publisher
        for (int i = 446; i < 574; i++) img[p + i] = (byte)' ';   // data preparer
        for (int i = 574; i < 702; i++) img[p + i] = (byte)' ';
        Encoding.ASCII.GetBytes("UNIEXTRACT").CopyTo(img, p + 574);
        for (int i = 702; i < 813; i++) img[p + i] = (byte)' ';
        string date = "2026010100000000";
        Encoding.ASCII.GetBytes(date).CopyTo(img, p + 813);
        Encoding.ASCII.GetBytes(date).CopyTo(img, p + 830);
        for (int i = 0; i < 17; i++) img[p + 847 + i] = (byte)'0';
        Encoding.ASCII.GetBytes(date).CopyTo(img, p + 864);
        img[p + 881] = 1;                        // file structure version

        // Volume Descriptor Set Terminator (sector 17)
        int t = 17 * sector;
        img[t] = 255;
        Encoding.ASCII.GetBytes("CD001").CopyTo(img, t + 1);
        img[t + 6] = 1;

        // Path tables (sectors 18/19)
        int pt = 18 * sector;
        img[pt] = 1; img[pt + 2] = (byte)rootLba; img[pt + 6] = 1;
        int pm = 19 * sector;
        img[pm] = 1; img[pm + 4] = (byte)(rootLba >> 8); img[pm + 5] = (byte)rootLba; img[pm + 7] = 1;

        // Root directory (sector 20)
        int r = 20 * sector, off = 0;
        PutDirRec(img, r + off, new byte[] { 0 }, (uint)rootLba, (uint)sector, 2); off += 34;
        PutDirRec(img, r + off, new byte[] { 1 }, (uint)rootLba, (uint)sector, 2); off += 34;
        PutDirRec(img, r + off, Encoding.ASCII.GetBytes("HELLO.TXT;1"), (uint)fileLba, (uint)data.Length, 0);

        Array.Copy(data, 0, img, fileLba * sector, data.Length);
        File.WriteAllBytes(path, img);
    }

    static void Both16(byte[] b, int o, ushort v)
    {
        b[o] = (byte)v; b[o + 1] = (byte)(v >> 8);
        b[o + 2] = (byte)(v >> 8); b[o + 3] = (byte)v;
    }
    static void Both32(byte[] b, int o, uint v)
    {
        b[o] = (byte)v; b[o + 1] = (byte)(v >> 8); b[o + 2] = (byte)(v >> 16); b[o + 3] = (byte)(v >> 24);
        b[o + 4] = (byte)(v >> 24); b[o + 5] = (byte)(v >> 16); b[o + 6] = (byte)(v >> 8); b[o + 7] = (byte)v;
    }
    static void PutDirRec(byte[] sec, int off, byte[] name, uint lba, uint size, byte flags)
    {
        int recLen = 33 + name.Length;
        if ((recLen & 1) != 0) recLen++;
        sec[off] = (byte)recLen;
        Both32(sec, off + 2, lba);
        Both32(sec, off + 10, size);
        sec[off + 18] = 126; sec[off + 19] = 1; sec[off + 20] = 1;
        sec[off + 25] = flags;
        Both16(sec, off + 28, 1);
        sec[off + 32] = (byte)name.Length;
        Array.Copy(name, 0, sec, off + 33, name.Length);
    }
}
'@

# ---------------------------------------------------------------------------
# Fixture generation
# ---------------------------------------------------------------------------
$HELLO = "hello uniextract`n"

function New-FixtureFile {
    param([string]$Name, [string]$Content = $HELLO)
    $path = Join-Path $fxDir $Name
    [IO.File]::WriteAllText($path, $Content, [Text.Encoding]::ASCII)
    return $path
}

function Get-Sample {
    param([string]$Name)
    $src = Join-Path $sampleDir $Name
    if (-not (Test-Path $src)) { return $null }
    if ($Name -like '*.gz') {
        $outName = $Name.Substring(0, $Name.Length - 3)
        $dest = Join-Path $fxDir $outName
        $in = [IO.File]::OpenRead($src)
        try {
            $out = [IO.File]::Create($dest)
            try {
                $gz = New-Object System.IO.Compression.GZipStream($in, [System.IO.Compression.CompressionMode]::Decompress)
                try { $gz.CopyTo($out) } finally { $gz.Dispose() }
            } finally { $out.Dispose() }
        } finally { $in.Dispose() }
        return $dest
    }
    $dest = Join-Path $fxDir $Name
    Copy-Item $src $dest -Force
    return $dest
}

function Invoke-Tool {
    param([string]$FilePath, [string[]]$ArgumentList)
    try {
        $quoted = ($ArgumentList | ForEach-Object { if ($_ -match '[\s"]') { '"' + $_ + '"' } else { $_ } }) -join ' '
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $FilePath
        $psi.Arguments = $quoted
        $psi.UseShellExecute = $false
        $psi.CreateNoWindow = $true
        $psi.WorkingDirectory = (Get-Location).Path
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $p = [System.Diagnostics.Process]::Start($psi)
        $null = $p.StandardOutput.ReadToEnd()
        $null = $p.StandardError.ReadToEnd()
        $p.WaitForExit()
        return $p.ExitCode
    } catch {
        return -1
    }
}

$helloPath = New-FixtureFile 'hello.txt'
$tarPath = Join-Path $fxDir 'sample.tar'
$fixtures = [ordered]@{}
$skippedFixtures = @()

function Add-Fixture {
    param([string]$Key, [scriptblock]$Builder)
    $path = & $Builder
    if ($path -and (Test-Path $path)) { $fixtures[$Key] = $path }
    else { $skippedFixtures += $Key }
}

# --- 7-Zip generated formats ---
Add-Fixture '7z' {
    $p = Join-Path $fxDir 'sample.7z'
    if ((Invoke-Tool $z7 @('a', '-y', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'zip' {
    $p = Join-Path $fxDir 'sample.zip'
    if ((Invoke-Tool $z7 @('a', '-y', '-tzip', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'tar' {
    if ((Invoke-Tool $z7 @('a', '-y', '-ttar', $tarPath, $helloPath)) -ne 0 -or -not (Test-Path $tarPath)) { return $null }
    $tarPath
}
Add-Fixture 'tar.gz' {
    if (-not (Test-Path $tarPath)) { return $null }
    $p = Join-Path $fxDir 'sample.tar.gz'
    if ((Invoke-Tool $z7 @('a', '-y', '-tgzip', $p, $tarPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'tar.bz2' {
    if (-not (Test-Path $tarPath)) { return $null }
    $p = Join-Path $fxDir 'sample.tar.bz2'
    if ((Invoke-Tool $z7 @('a', '-y', '-tbzip2', $p, $tarPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'tar.xz' {
    if (-not (Test-Path $tarPath)) { return $null }
    $p = Join-Path $fxDir 'sample.tar.xz'
    if ((Invoke-Tool $z7 @('a', '-y', '-txz', $p, $tarPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'gzip' {
    $p = Join-Path $fxDir 'single.gz'
    if ((Invoke-Tool $z7 @('a', '-y', '-tgzip', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'bzip2' {
    $p = Join-Path $fxDir 'single.bz2'
    if ((Invoke-Tool $z7 @('a', '-y', '-tbzip2', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'xz' {
    $p = Join-Path $fxDir 'single.xz'
    if ((Invoke-Tool $z7 @('a', '-y', '-txz', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'wim' {
    $p = Join-Path $fxDir 'sample.wim'
    if ((Invoke-Tool $z7 @('a', '-y', '-twim', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}

Add-Fixture 'binhex' {
    $p = Join-Path $fxDir 'sample.hqx'
    if ((Invoke-Tool $z7 @('a', '-y', '-tbinhex', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}
Add-Fixture 'asar' {
    $p = Join-Path $fxDir 'sample.asar'
    if ((Invoke-Tool $z7 @('a', '-y', '-tasar', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}

# --- Windows makecab ---
Add-Fixture 'cab' {
    $makecab = Join-Path $env:SystemRoot 'System32\makecab.exe'
    if (-not (Test-Path $makecab)) { return $null }
    $p = Join-Path $fxDir 'sample.cab'
    if ((Invoke-Tool $makecab @('/D', 'CompressionType=LZX', $helloPath, $p)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}

# --- synthetic fixtures ---
Add-Fixture 'iso' {
    $p = Join-Path $fxDir 'sample.iso'
    [UniTestFx]::MakeIso($p, $HELLO)
    $p
}
Add-Fixture 'pdf' {
    $p = Join-Path $fxDir 'sample.pdf'
    [UniTestFx]::MakePdf($p, 'Hello UniExtract')
    $p
}
Add-Fixture 'mo' {
    $p = Join-Path $fxDir 'sample.mo'
    [UniTestFx]::MakeMo($p)
    $p
}
Add-Fixture 'uu' {
    $p = Join-Path $fxDir 'sample.uu'
    [UniTestFx]::MakeUu($p, 'hello.txt', $HELLO)
    $p
}

# --- sqlite3 ---
Add-Fixture 'sqlite' {
    $exe = Join-Path $bin 'sqlite3.exe'
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.sqlite'
    if ((Invoke-Tool $exe @($p, "CREATE TABLE t(x TEXT); INSERT INTO t VALUES('hello uniextract');")) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}

# --- Qt translation (.qm) ---
Add-Fixture 'qm' {
    $lconvert = Join-Path $bin 'lconvert.exe'
    if (-not (Test-Path $lconvert)) { return $null }
    $ts = Join-Path $fxDir 'sample.ts'
    $qm = Join-Path $fxDir 'sample.qm'
    @'
<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en_US">
<context><name>Test</name><message><source>Hello</source><translation>Hallo</translation></message></context>
</TS>
'@ | Set-Content -Path $ts -Encoding UTF8
    if ((Invoke-Tool $lconvert @('-i', $ts, '-o', $qm)) -ne 0 -or -not (Test-Path $qm)) { return $null }
    $qm
}

# --- FreeArc (.arc) ---
Add-Fixture 'arc' {
    $exe = Join-Path $bin 'arc.exe'
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.arc'
    if ((Invoke-Tool $exe @('a', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}

# --- ZPAQ ---
Add-Fixture 'zpaq' {
    $exe = Join-Path $bin 'x64\zpaq.exe'
    if (-not (Test-Path $exe)) { $exe = Join-Path $bin 'x86\zpaq.exe' }
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.zpaq'
    Push-Location $fxDir
    try {
        if ((Invoke-Tool $exe @('a', $p, 'hello.txt')) -ne 0 -or -not (Test-Path $p)) { return $null }
    } finally { Pop-Location }
    $p
}

# --- lzip (.lz) ---
Add-Fixture 'lzip' {
    $exe = Join-Path $bin 'lzip.exe'
    if (-not (Test-Path $exe)) { return $null }
    $in = Join-Path $fxDir 'lzinput.txt'
    Copy-Item $helloPath $in -Force
    if ((Invoke-Tool $exe @('-k', $in)) -ne 0) { return $null }
    $p = "$in.lz"
    if (-not (Test-Path $p)) { return $null }
    $p
}

# --- lzop (.lzo) ---
Add-Fixture 'lzop' {
    $exe = Join-Path $bin 'lzop.exe'
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.lzo'
    if ((Invoke-Tool $exe @('-k', '-o', $p, $helloPath)) -ne 0 -or -not (Test-Path $p)) { return $null }
    $p
}


# --- committed sample files (see tests/samples/README.md for sources/licenses) ---
Add-Fixture 'rar'  { Get-Sample 'sample.rar' }
Add-Fixture 'lzh'  { Get-Sample 'sample.lzh' }
Add-Fixture 'cpio' { Get-Sample 'sample.cpio' }
Add-Fixture 'ar'   { Get-Sample 'sample.ar' }
Add-Fixture 'rpm'  { Get-Sample 'sample.rpm' }
Add-Fixture 'tarz' { Get-Sample 'sample.tar.Z' }
Add-Fixture 'ace'  { Get-Sample 'sample.ace' }
Add-Fixture 'zoo'  { Get-Sample 'sample.zoo' }
Add-Fixture 'chm'  { Get-Sample 'sample.chm' }
Add-Fixture 'sit'  { Get-Sample 'sample.sit' }
Add-Fixture 'msi'  { Get-Sample 'sample.msi.gz' }
Add-Fixture 'msp'  { Get-Sample 'sample.msp' }
Add-Fixture 'nsis' { Get-Sample 'sample_nsis.exe' }

# --- archives generated by the bundled ARJ / UHARC compressors ---
Add-Fixture 'arj' {
    $exe = Join-Path $bin 'arj.exe'
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.arj'
    Push-Location $fxDir
    try {
        if ((Invoke-Tool $exe @('a', 'sample.arj', 'hello.txt')) -ne 0 -or -not (Test-Path $p)) { return $null }
    } finally { Pop-Location }
    $p
}
Add-Fixture 'uha' {
    $exe = Join-Path $bin 'UHARC04.EXE'
    if (-not (Test-Path $exe)) { return $null }
    $p = Join-Path $fxDir 'sample.uha'
    Push-Location $fxDir
    try {
        if ((Invoke-Tool $exe @('a', "-t$fxDir", 'sample.uha', 'hello.txt')) -ne 0 -or -not (Test-Path $p)) { return $null }
    } finally { Pop-Location }
    $p
}

# ---------------------------------------------------------------------------
# Test cases
$cases = New-Object System.Collections.Generic.List[object]

function Add-Case {
    param(
        [string]$Name,
        [string]$FixtureKey,
        [string]$ExpectFile,
        [string]$ExpectContent = '',
        [string]$ExtraArgs = '',
        [int]$ExpectExit = 0
    )
    $cases.Add([pscustomobject]@{
        Name = $Name; FixtureKey = $FixtureKey; ExpectFile = $ExpectFile
        ExpectContent = $ExpectContent; ExtraArgs = $ExtraArgs; ExpectExit = $ExpectExit
    })
}

Add-Case '7z'           '7z'       'hello.txt' 'hello uniextract'
Add-Case 'zip'          'zip'      'hello.txt' 'hello uniextract'
Add-Case 'tar'          'tar'      'hello.txt' 'hello uniextract'
Add-Case 'tar.gz'       'tar.gz'   'hello.txt' 'hello uniextract'
Add-Case 'tar.bz2'      'tar.bz2'  'hello.txt' 'hello uniextract'
Add-Case 'tar.xz'       'tar.xz'   'hello.txt' 'hello uniextract'
Add-Case 'gzip'         'gzip'     'hello.txt' 'hello uniextract'
Add-Case 'bzip2'        'bzip2'    'single'    'hello uniextract'
Add-Case 'xz'           'xz'       'single'    'hello uniextract'
Add-Case 'wim'          'wim'      'hello.txt' 'hello uniextract'
Add-Case 'binhex'       'binhex'   'hello.txt' 'hello uniextract'
Add-Case 'asar'         'asar'     'hello.txt' 'hello uniextract'
Add-Case 'cab'          'cab'      'hello.txt' 'hello uniextract'
Add-Case 'iso'          'iso'      'hello.txt' 'hello uniextract'
Add-Case 'pdf'          'pdf'      'sample.txt' 'Hello UniExtract'
Add-Case 'sqlite'       'sqlite'   'sample.sql' 'hello uniextract'
Add-Case 'mo'           'mo'       'sample.po'  'Hello'
Add-Case 'uu'           'uu'       'hello.txt'  'hello uniextract' '/type=uu'
Add-Case 'qm'           'qm'       'sample.ts'  'Hello'
Add-Case 'arc'          'arc'      'hello.txt' 'hello uniextract'
Add-Case 'arc-plugin'   'arc'      'hello.txt' 'hello uniextract' '/type=arc'
Add-Case 'zpaq'         'zpaq'     'hello.txt' 'hello uniextract'
Add-Case 'lzip'         'lzip'     'lzinput.txt' 'hello uniextract'
Add-Case 'lzop'         'lzop'     'hello.txt' 'hello uniextract'
Add-Case 'rar'          'rar'      'helloworld.txt' 'hello libarchive test suite!'
Add-Case 'lzh'          'lzh'      'file1' 'file 1 contents'
Add-Case 'cpio'         'cpio'     'foo1' 'foo'
Add-Case 'ar'           'ar'       'gghh.o' '3333'
Add-Case 'rpm'          'rpm'      'rpmsample-1.0.0-1.noarch.cpio'
Add-Case 'tar.Z'        'tarz'     'file'
Add-Case 'ace'          'ace'      'caf*.txt' 'ACE filename code-page test.'
Add-Case 'zoo'          'zoo'      'readme'
Add-Case 'chm'          'chm'      'main.hhc'
Add-Case 'sit'          'sit'      'testfile.txt' 'Testing 123'
Add-Case 'msi'          'msi'      'Ivi.Counter.dll'
Add-Case 'msp'          'msp'      '!_Tables'
Add-Case 'nsis'         'nsis'     'hello.txt' 'hello uniextract'
Add-Case 'arj'          'arj'      'hello.txt' 'hello uniextract'
Add-Case 'uha'          'uha'      'hello.txt' 'hello uniextract'

# ---------------------------------------------------------------------------
# Runner
# ---------------------------------------------------------------------------
$results = New-Object System.Collections.Generic.List[object]

$script:debugLog = Join-Path ([IO.Path]::GetTempPath()) 'ue_debug.log'

function Get-DebugTail {
    param([int]$Lines = 20)
    if (-not (Test-Path $script:debugLog)) { return @() }
    try { return @(Get-Content $script:debugLog -Encoding Unicode -ErrorAction SilentlyContinue | Select-Object -Last $Lines) }
    catch { return @() }
}

function Invoke-UniExtract {
    param([string[]]$ArgumentList, [int]$Timeout = $TimeoutSec)
    $quoted = ($ArgumentList | ForEach-Object {
        if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
    }) -join ' '
    # capture the application's debug log for this run (printed on failures)
    Remove-Item $script:debugLog -Force -ErrorAction SilentlyContinue
    $env:UE_DEBUG = '1'
    $p = Start-Process -FilePath $stagedExe -ArgumentList $quoted -PassThru
    if (-not $p.WaitForExit($Timeout * 1000)) {
        try { Stop-Process -Id $p.Id -Force } catch { }
        return [pscustomobject]@{ ExitCode = -999; TimedOut = $true; DebugLog = (Get-DebugTail) }
    }
    return [pscustomobject]@{ ExitCode = $p.ExitCode; TimedOut = $false; DebugLog = (Get-DebugTail) }
}

function Add-Result {
    param([string]$Name, [string]$Status, [string]$Detail = '')
    $results.Add([pscustomobject]@{ Name = $Name; Status = $Status; Detail = $Detail })
    $color = switch ($Status) { 'PASS' { 'Green' } 'FAIL' { 'Red' } default { 'Yellow' } }
    Write-Host ("[{0}] {1}{2}" -f $Status, $Name, $(if ($Detail) { " - $Detail" } else { '' })) -ForegroundColor $color
}

function Find-Extracted {
    param([string]$Dir, [string]$Name)
    if (-not (Test-Path $Dir)) { return $null }
    return Get-ChildItem -Path $Dir -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -like $Name } | Select-Object -First 1
}

foreach ($case in $cases) {
    if ($case.Name -notlike $Filter) { continue }
    if (-not $fixtures.Contains($case.FixtureKey)) {
        Add-Result $case.Name 'SKIP' "fixture '$($case.FixtureKey)' could not be generated (missing tool?)"
        continue
    }
    $fixture = $fixtures[$case.FixtureKey]
    $outdir = Join-Path $outRoot $case.Name
    Remove-Item $outdir -Recurse -Force -ErrorAction SilentlyContinue

    $runArgs = @($fixture, $outdir)
    if ($case.ExtraArgs) { $runArgs += $case.ExtraArgs }
    $runArgs += '/silent'

    $run = Invoke-UniExtract -ArgumentList $runArgs
    if ($run.TimedOut) {
        Add-Result $case.Name 'FAIL' 'timeout'
        foreach ($l in $run.DebugLog) { Write-Host ("    | " + $l) -ForegroundColor DarkGray }
        continue
    }
    if ($run.ExitCode -ne $case.ExpectExit) {
        Add-Result $case.Name 'FAIL' "exit code $($run.ExitCode), expected $($case.ExpectExit)"
        foreach ($l in $run.DebugLog) { Write-Host ("    | " + $l) -ForegroundColor DarkGray }
        continue
    }
    $found = Find-Extracted -Dir $outdir -Name $case.ExpectFile
    if (-not $found) {
        $files = @(Get-ChildItem $outdir -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) -join ', '
        Add-Result $case.Name 'FAIL' "expected '$($case.ExpectFile)' not found (got: $files)"
        continue
    }
    if ($case.ExpectContent) {
        $text = Get-Content -Path $found.FullName -Raw -ErrorAction SilentlyContinue
        if (-not $text -or ($text -notmatch [regex]::Escape($case.ExpectContent))) {
            Add-Result $case.Name 'FAIL' "content of '$($found.Name)' does not contain '$($case.ExpectContent)'"
            continue
        }
    }
    Add-Result $case.Name 'PASS'
}

# ---------------------------------------------------------------------------
# Additional CLI / behaviour tests
# ---------------------------------------------------------------------------
if ('scan-zip' -like $Filter -and $fixtures.Contains('zip')) {
    $scanLog = Join-Path $settingsDir 'log\filescan.txt'
    Remove-Item $scanLog -Force -ErrorAction SilentlyContinue
    $run = Invoke-UniExtract -ArgumentList @($fixtures['zip'], '/scan', '/silent')
    if ($run.TimedOut) { Add-Result 'scan-zip' 'FAIL' 'timeout' }
    elseif ($run.ExitCode -ne 0) { Add-Result 'scan-zip' 'FAIL' "exit code $($run.ExitCode)" }
    elseif (-not (Test-Path $scanLog)) { Add-Result 'scan-zip' 'FAIL' 'filescan.txt not written' }
    else {
        $text = Get-Content $scanLog -Raw -Encoding Unicode -ErrorAction SilentlyContinue
        if ($text -match 'ZIP') { Add-Result 'scan-zip' 'PASS' }
        else { Add-Result 'scan-zip' 'FAIL' 'filescan.txt does not mention ZIP' }
    }
}

if ('type-override' -like $Filter -and $fixtures.Contains('zip')) {
    $outdir = Join-Path $outRoot 'type-override'
    Remove-Item $outdir -Recurse -Force -ErrorAction SilentlyContinue
    $run = Invoke-UniExtract -ArgumentList @($fixtures['zip'], $outdir, '/type=7z', '/silent')
    if ($run.TimedOut) { Add-Result 'type-override' 'FAIL' 'timeout' }
    elseif ($run.ExitCode -ne 0) { Add-Result 'type-override' 'FAIL' "exit code $($run.ExitCode)" }
    elseif (Find-Extracted -Dir $outdir -Name 'hello.txt') { Add-Result 'type-override' 'PASS' }
    else { Add-Result 'type-override' 'FAIL' 'hello.txt not extracted' }
}

if ('single-file-default-outdir' -like $Filter -and $fixtures.Contains('zip')) {
    $tmpDir = Join-Path $WorkDir 'singlefile'
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
    $copy = Join-Path $tmpDir 'single.zip'
    Copy-Item $fixtures['zip'] $copy -Force
    $expectedDir = Join-Path $tmpDir 'single'
    Remove-Item $expectedDir -Recurse -Force -ErrorAction SilentlyContinue
    $run = Invoke-UniExtract -ArgumentList @($copy, '/silent')
    if ($run.TimedOut) { Add-Result 'single-file-default-outdir' 'FAIL' 'timeout' }
    elseif ($run.ExitCode -ne 0) { Add-Result 'single-file-default-outdir' 'FAIL' "exit code $($run.ExitCode)" }
    elseif (Find-Extracted -Dir $expectedDir -Name 'hello.txt') { Add-Result 'single-file-default-outdir' 'PASS' }
    else { Add-Result 'single-file-default-outdir' 'FAIL' 'default subdirectory not created/extracted' }
}

if ('help-silent' -like $Filter) {
    $run = Invoke-UniExtract -ArgumentList @('/help', '/silent')
    if ($run.TimedOut) { Add-Result 'help-silent' 'FAIL' 'timeout' }
    elseif ($run.ExitCode -eq 0) { Add-Result 'help-silent' 'PASS' }
    else { Add-Result 'help-silent' 'FAIL' "exit code $($run.ExitCode)" }
}

if ('invalid-file' -like $Filter) {
    $missing = Join-Path $WorkDir 'does-not-exist.zip'
    $run = Invoke-UniExtract -ArgumentList @($missing, '/silent')
    if ($run.TimedOut) { Add-Result 'invalid-file' 'FAIL' 'timeout' }
    elseif ($run.ExitCode -eq 5) { Add-Result 'invalid-file' 'PASS' }
    else { Add-Result 'invalid-file' 'FAIL' "exit code $($run.ExitCode), expected 5" }
}

if ('batch-add-clear' -like $Filter -and $fixtures.Contains('zip')) {
    $queue = Join-Path $settingsDir 'batch.queue'
    Remove-Item $queue -Force -ErrorAction SilentlyContinue
    $r1 = Invoke-UniExtract -ArgumentList @($fixtures['zip'], '/sub', '/batch', '/silent')
    $okAdd = ($r1.ExitCode -eq 0) -and (Test-Path $queue)
    if ($okAdd) {
        $qtext = Get-Content $queue -Raw -Encoding Unicode -ErrorAction SilentlyContinue
        $okAdd = $qtext -and ($qtext -match 'sample\.zip')
    }
    $r2 = Invoke-UniExtract -ArgumentList @('/batchclear', '/silent')
    $okClear = ($r2.ExitCode -eq 0) -and (-not (Test-Path $queue))
    if ($okAdd -and $okClear) { Add-Result 'batch-add-clear' 'PASS' }
    else { Add-Result 'batch-add-clear' 'FAIL' "add=$okAdd clear=$okClear" }
}

if ('encrypted-zip' -like $Filter) {
    $enc = Join-Path $fxDir 'encrypted.zip'
    Remove-Item $enc -Force -ErrorAction SilentlyContinue
    if ((Invoke-Tool $z7 @('a', '-y', '-tzip', '-psecret', $enc, $helloPath)) -eq 0 -and (Test-Path $enc)) {
        $pwFile = Join-Path $settingsDir 'passwords.txt'
        [IO.File]::WriteAllText($pwFile, "wrong`nsecret`n", [Text.Encoding]::ASCII)
        $outdir = Join-Path $outRoot 'encrypted-zip'
        Remove-Item $outdir -Recurse -Force -ErrorAction SilentlyContinue
        $run = Invoke-UniExtract -ArgumentList @($enc, $outdir, '/silent')
        Remove-Item $pwFile -Force -ErrorAction SilentlyContinue
        if ($run.TimedOut) { Add-Result 'encrypted-zip' 'FAIL' 'timeout' }
        elseif ($run.ExitCode -ne 0) { Add-Result 'encrypted-zip' 'FAIL' "exit code $($run.ExitCode)" }
        elseif (Find-Extracted -Dir $outdir -Name 'hello.txt') { Add-Result 'encrypted-zip' 'PASS' }
        else { Add-Result 'encrypted-zip' 'FAIL' 'hello.txt not extracted' }
    } else {
        Add-Result 'encrypted-zip' 'SKIP' 'could not create encrypted zip fixture'
    }
}

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
Write-Host ''
Write-Host '================ UniExtract2 test summary ================'
$pass = @($results | Where-Object { $_.Status -eq 'PASS' }).Count
$fail = @($results | Where-Object { $_.Status -eq 'FAIL' }).Count
$skip = @($results | Where-Object { $_.Status -eq 'SKIP' }).Count
Write-Host ("PASS: {0}  FAIL: {1}  SKIP: {2}" -f $pass, $fail, $skip)
if ($skippedFixtures.Count -gt 0) {
    Write-Host ("Skipped fixtures (generator unavailable): {0}" -f ($skippedFixtures -join ', '))
}
Write-Host '=========================================================='

if (-not $KeepWork) {
    if ($oldSettingsEnv) { $env:UNIEXTRACT_SETTINGS_DIR = $oldSettingsEnv } else { Remove-Item Env:\UNIEXTRACT_SETTINGS_DIR -ErrorAction SilentlyContinue }
    Remove-Item $stagedExe -Force -ErrorAction SilentlyContinue
    Remove-Item $WorkDir -Recurse -Force -ErrorAction SilentlyContinue
} else {
    Write-Host "Work directory kept: $WorkDir"
}

if ($fail -gt 0) { exit 1 }
exit 0
