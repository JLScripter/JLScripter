param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class JlsPreviewNative {
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out Rect r);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
'@
$start=[Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments="--no-color preview `"$Fixture`" --device mobile --platform android --orientation portrait"
$start.UseShellExecute=$false;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
$process=[Diagnostics.Process]::Start($start)
try {
 $handle=[IntPtr]::Zero
 for($i=0;$i -lt 80 -and $handle -eq [IntPtr]::Zero -and -not $process.HasExited;$i++){Start-Sleep -Milliseconds 100;$process.Refresh();$handle=$process.MainWindowHandle}
 if($handle -eq [IntPtr]::Zero){throw "Preview did not open: $($process.StandardError.ReadToEnd())"}
 $client=[JlsPreviewNative+Rect]::new();[JlsPreviewNative]::GetClientRect($handle,[ref]$client)|Out-Null
 if($client.Right -ne 390 -or $client.Bottom -ne 844){throw "Mobile logical/physical preview expected 390x844, got $($client.Right)x$($client.Bottom)"}
 $title=[Text.StringBuilder]::new(256);[JlsPreviewNative]::GetWindowText($handle,$title,256)|Out-Null
 if($title.ToString() -notmatch 'JL Preview Test.*Android Preview'){throw "Preview title invalid: $title"}
 [JlsPreviewNative]::PostMessage($handle,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 if(-not $process.WaitForExit(5000)){throw "Preview did not close"}
 $output=$process.StandardOutput.ReadToEnd()
 if($process.ExitCode -ne 0 -or $output -notmatch 'Device: Mobile' -or $output -notmatch 'Viewport: 390x844' -or $output -notmatch 'UI_PREVIEW_CLOSED'){throw "Preview output invalid: $output $($process.StandardError.ReadToEnd())"}
 Write-Output 'UI_PREVIEW_REAL_OK'
} finally {if(-not $process.HasExited){$process.Kill();$process.WaitForExit()};$process.Dispose()}
