param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
$native = @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class JlsUiV2Native {
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [StructLayout(LayoutKind.Sequential)] public struct Point { public int X,Y; }
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h,uint relation);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent,IntPtr after,string type,string title);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h,ref Point p);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
'@
Add-Type $native
$start=[Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments="--no-color run `"$Fixture`""
$start.WorkingDirectory=Split-Path -Parent $PSScriptRoot
$start.UseShellExecute=$false;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
$p=[Diagnostics.Process]::Start($start)
try {
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 80 -and $h -eq [IntPtr]::Zero -and -not $p.HasExited;$i++){Start-Sleep -Milliseconds 100;$c=[JlsUiV2Native]::FindWindowEx([IntPtr]::Zero,[IntPtr]::Zero,'JLScriptNativeUIWindowV1','JLScript UI V2');if($c -ne [IntPtr]::Zero){$h=$c;break};$p.Refresh();$c=$p.MainWindowHandle;if($c -ne [IntPtr]::Zero){$sb=[Text.StringBuilder]::new(128);[JlsUiV2Native]::GetClassName($c,$sb,128)|Out-Null;if($sb.ToString() -eq 'JLScriptNativeUIWindowV1'){$h=$c;break}}}
 if($h -eq [IntPtr]::Zero){throw "V2 window did not open: $($p.StandardError.ReadToEnd())"}
 $client=[JlsUiV2Native+Rect]::new();[JlsUiV2Native]::GetClientRect($h,[ref]$client)|Out-Null
 if($client.Right -ne 800 -or $client.Bottom -ne 600){throw "V2 size invalid: $($client.Right)x$($client.Bottom)"}
 $document=[JlsUiV2Native]::FindWindowEx($h,[IntPtr]::Zero,'JLScriptNativeUIWindowV1','JLScript Document')
 if($document -eq [IntPtr]::Zero){throw 'Document surface missing'}
 [JlsUiV2Native]::GetClientRect($document,[ref]$client)|Out-Null
 # MainWindowHandle can become observable while native child creation/layout
 # is still completing. Wait for the same final state asserted below, not a
 # fixed delay; retain all existing checks and report the last real snapshot.
 $ready=$false;$initialization=[Diagnostics.Stopwatch]::StartNew()
 do {
 $items=@();$child=[JlsUiV2Native]::GetWindow($document,5)
 while($child -ne [IntPtr]::Zero){$c=[Text.StringBuilder]::new(80);$t=[Text.StringBuilder]::new(160);[JlsUiV2Native]::GetClassName($child,$c,80)|Out-Null;[JlsUiV2Native]::GetWindowText($child,$t,160)|Out-Null;$r=[JlsUiV2Native+Rect]::new();[JlsUiV2Native]::GetWindowRect($child,[ref]$r)|Out-Null;$items += [pscustomobject]@{Handle=$child;Class=$c.ToString();Text=$t.ToString();Width=$r.Right-$r.Left;Height=$r.Bottom-$r.Top;Enabled=[JlsUiV2Native]::IsWindowEnabled($child)};$child=[JlsUiV2Native]::GetWindow($child,2)}
  $ready=$true
  foreach($required in @('Bem-vindo','Entre na sua conta','Email','Senha')) {
   if(-not($items|Where-Object Text -eq $required)){$ready=$false}
  }
  $ready=$ready -and (($items|Where-Object Class -eq 'Edit').Count -eq 2)
  $styledButton=$items|Where-Object {$_.Class -eq 'Button' -and $_.Text -eq 'Entrar'}|Select-Object -First 1
  $fixedBadge=$items|Where-Object {$_.Class -eq 'Button' -and $_.Text -eq 'FIXED_BADGE'}|Select-Object -First 1
  $ready=$ready -and $styledButton -and (-not $styledButton.Enabled) -and ($styledButton.Height -eq 48)
  $ready=$ready -and $fixedBadge -and ($fixedBadge.Width -eq 120) -and ($fixedBadge.Height -eq 32)
  $ready=$ready -and [bool]($items|Where-Object {$_.Class -eq 'Static' -and $_.Width -eq 400})
  if(-not $ready){Start-Sleep -Milliseconds 50}
 } while(-not $ready -and $initialization.ElapsedMilliseconds -lt 5000 -and -not $p.HasExited)
 if(-not $ready){throw "V2 initialization incomplete: $($items|ConvertTo-Json -Compress)"}
 [JlsUiV2Native]::GetClientRect($document,[ref]$client)|Out-Null
 foreach($text in @('Bem-vindo','Entre na sua conta','Email','Senha')){if(-not($items|Where-Object Text -eq $text)){throw "Missing V2 text: $text"}}
 if(($items|Where-Object Class -eq 'Edit').Count -ne 2){throw "Expected two native Edit controls"}
 $button=$items|Where-Object {$_.Class -eq 'Button' -and $_.Text -eq 'Entrar'}|Select-Object -First 1
 if(-not $button -or $button.Enabled -or $button.Height -ne 48){throw "Disabled styled button invalid: $($button|ConvertTo-Json -Compress) ALL=$($items|ConvertTo-Json -Compress)"}
 if(-not($items|Where-Object {$_.Class -eq 'Static' -and $_.Width -eq 400})){throw "Class style width=400 was not applied"}
 if($items|Where-Object Text -eq 'NAO_DEVE_APARECER'){throw "display:none did not remove the hidden subtree"}
 $badge=$items|Where-Object {$_.Class -eq 'Button' -and $_.Text -eq 'FIXED_BADGE'}|Select-Object -First 1
 if(-not $badge -or $badge.Width -ne 120 -or $badge.Height -ne 32){throw "Fixed badge dimensions invalid: $($badge|ConvertTo-Json -Compress)"}
 $origin=[JlsUiV2Native+Point]::new();[JlsUiV2Native]::ClientToScreen($document,[ref]$origin)|Out-Null
 $badgeRect=[JlsUiV2Native+Rect]::new();[JlsUiV2Native]::GetWindowRect($badge.Handle,[ref]$badgeRect)|Out-Null
 if(($origin.X+$client.Right-$badgeRect.Right) -ne 16 -or ($origin.Y+$client.Bottom-$badgeRect.Bottom) -ne 16){throw "Fixed right/bottom offsets invalid"}
 [JlsUiV2Native]::PostMessage($h,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 if(-not $p.WaitForExit(5000)){throw "V2 process did not close"}
 $out=$p.StandardOutput.ReadToEnd();if($p.ExitCode -ne 0 -or $out -notmatch 'UI_V2_CLOSED'){throw "V2 output invalid: $out $($p.StandardError.ReadToEnd())"}
 Write-Output "UI V2 OK: declarative tree, class/id/type cascade, native inputs, disabled button, layout and close"
} finally {if(-not $p.HasExited){$p.Kill();$p.WaitForExit()};$p.Dispose()}
