$ErrorActionPreference = 'Continue'
$t = $args[0]
[Environment]::CurrentDirectory = $t
$wav = 'C:\Windows\Media\Alarm01.wav'
$src = @'
using System;
using System.Runtime.InteropServices;
public static class MITest32 {
  [DllImport("MediaInfo_under_test.dll", CharSet=CharSet.Unicode)] public static extern IntPtr MediaInfo_New();
  [DllImport("MediaInfo_under_test.dll", CharSet=CharSet.Unicode)] public static extern int MediaInfo_Open(IntPtr h, string f);
  [DllImport("MediaInfo_under_test.dll", CharSet=CharSet.Ansi)] public static extern IntPtr MediaInfo_Get(IntPtr h, int sk, int sn, string param, int ik, int inOpt);
  [DllImport("MediaInfo_under_test.dll", CharSet=CharSet.Ansi)] public static extern IntPtr MediaInfo_Inform(IntPtr h, int r);
  [DllImport("MediaInfo_under_test.dll")] public static extern void MediaInfo_Delete(IntPtr h);
}
'@
Add-Type -TypeDefinition $src
$h = [MITest32]::MediaInfo_New()
if ($h -eq [IntPtr]::Zero) { "FAILED to create handle"; exit 1 }
$o = [MITest32]::MediaInfo_Open($h, $wav)
$fmt = [Runtime.InteropServices.Marshal]::PtrToStringAnsi([MITest32]::MediaInfo_Get($h, 0, 0, "Format", 0, 0))
$info = [Runtime.InteropServices.Marshal]::PtrToStringAnsi([MITest32]::MediaInfo_Inform($h, 0))
[MITest32]::MediaInfo_Delete($h)
"open: $o  format: '$fmt'  infoLen: $($info.Length)"
($info -split "`n" | Where-Object { $_ -match 'Format|Duration|File size' } | Select-Object -First 6)
