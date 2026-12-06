param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class JlsPreviewNative {
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent,IntPtr after,string type,string title);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc f, IntPtr l);
 public delegate bool EnumWindowsProc(IntPtr h, IntPtr l);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 public static IntPtr FindHost(int targetPid) {
     IntPtr found = IntPtr.Zero;
     EnumWindows((h, l) => {
         uint pid;
         GetWindowThreadProcessId(h, out pid);
         if (pid == (uint)targetPid) {
             StringBuilder c = new StringBuilder(128);
             GetClassName(h, c, 128);
             if (c.ToString() == "JLScriptNativeUIWindowV1") {
                 StringBuilder t = new StringBuilder(256);
                 GetWindowText(h, t, 256);
                 if (t.ToString().Contains("Android Preview")) {
                     found = h;
                     return false;
                 }
             }
         }
         return true;
     }, IntPtr.Zero);
     return found;
 }
}
'@
$start=[Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments="--no-color preview `"$Fixture`" --device mobile --platform android --orientation portrait"
$start.UseShellExecute=$false;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
$process=[Diagnostics.Process]::Start($start)
try {
 $handle=[IntPtr]::Zero
 for($i=0;$i -lt 80 -and $handle -eq [IntPtr]::Zero -and -not $process.HasExited;$i++){
  Start-Sleep -Milliseconds 100
  $c = [JlsPreviewNative]::FindHost($process.Id)
  if($c -ne [IntPtr]::Zero){$handle=$c;break}
 }
 if($handle -eq [IntPtr]::Zero){throw "Preview did not open: $($process.StandardError.ReadToEnd())"}
 $client=[JlsPreviewNative+Rect]::new();[JlsPreviewNative]::GetClientRect($handle,[ref]$client)|Out-Null
 $document=[JlsPreviewNative]::FindWindowEx($handle,[IntPtr]::Zero,'JLScriptNativeUIWindowV1','JLScript Document')
 if($document -eq [IntPtr]::Zero){throw 'Preview document surface missing'}
 $page=[JlsPreviewNative+Rect]::new();[JlsPreviewNative]::GetClientRect($document,[ref]$page)|Out-Null
 if($page.Right -gt $client.Right -or $page.Bottom -gt $client.Bottom){throw 'Fit preview exceeds host'}
 if([Math]::Abs(($page.Right/[double]$page.Bottom)-(390.0/844)) -gt 0.005){throw 'Mobile preview lost aspect ratio'}
 $hostBounds=[JlsPreviewNative+Rect]::new();$pageBounds=[JlsPreviewNative+Rect]::new()
 [JlsPreviewNative]::GetWindowRect($handle,[ref]$hostBounds)|Out-Null
 [JlsPreviewNative]::GetWindowRect($document,[ref]$pageBounds)|Out-Null
 # Outer window adds non-client title/borders; its horizontal center equals the client center.
 if([Math]::Abs(($pageBounds.Left+$pageBounds.Right)-($hostBounds.Left+$hostBounds.Right)) -gt 4){throw 'Preview document not horizontally centered'}
 $title=[Text.StringBuilder]::new(256);[JlsPreviewNative]::GetWindowText($handle,$title,256)|Out-Null
 if($title.ToString() -notmatch 'JL Preview Test.*Android Preview'){throw "Preview title invalid: $title"}
 [JlsPreviewNative]::PostMessage($handle,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 if(-not $process.WaitForExit(5000)){throw "Preview did not close"}
 $output=$process.StandardOutput.ReadToEnd()
 if($process.ExitCode -ne 0 -or $output -notmatch 'Device: Mobile' -or $output -notmatch 'Viewport: 390x844' -or $output -notmatch 'UI_PREVIEW_CLOSED'){throw "Preview output invalid: $output $($process.StandardError.ReadToEnd())"}
 Write-Output 'UI_PREVIEW_REAL_OK'
} finally {if(-not $process.HasExited){$process.Kill();$process.WaitForExit()};$process.Dispose()}
