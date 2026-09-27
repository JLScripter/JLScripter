param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class JlsUiV3Native {
 [StructLayout(LayoutKind.Sequential,CharSet=System.Runtime.InteropServices.CharSet.Unicode)] public struct LogFont { public int Height,Width,Escapement,Orientation,Weight; public byte Italic,Underline,StrikeOut,CharacterSet,OutPrecision,ClipPrecision,Quality,PitchAndFamily; [MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)] public string FaceName; }
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h,uint relation);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder t,int n);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("gdi32.dll",CharSet=CharSet.Unicode)] public static extern int GetObject(IntPtr h,int size,out LogFont value);
}
'@
$start=[Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments="--no-color run `"$Fixture`""
$start.WorkingDirectory=Split-Path (Split-Path $Fixture -Parent) -Parent
$start.UseShellExecute=$false;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
$p=[Diagnostics.Process]::Start($start)
try {
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero -and -not $p.HasExited;$i++){Start-Sleep -Milliseconds 100;$p.Refresh();$h=[IntPtr]$p.MainWindowHandle}
 if($null -eq $h -or $h -eq [IntPtr]::Zero){throw "Components window did not open: $($p.StandardError.ReadToEnd())"}
 $items=@();$child=[JlsUiV3Native]::GetWindow($h,5)
 while($child -ne [IntPtr]::Zero){$c=[Text.StringBuilder]::new(80);$t=[Text.StringBuilder]::new(200);[JlsUiV3Native]::GetClassName($child,$c,80)|Out-Null;[JlsUiV3Native]::GetWindowText($child,$t,200)|Out-Null;$r=[JlsUiV3Native+Rect]::new();[JlsUiV3Native]::GetWindowRect($child,[ref]$r)|Out-Null;$items += [pscustomobject]@{Handle=$child;Class=$c.ToString();Text=$t.ToString();Left=$r.Left;Top=$r.Top;Right=$r.Right;Bottom=$r.Bottom;Height=$r.Bottom-$r.Top};$child=[JlsUiV3Native]::GetWindow($child,2)}
 $progress=$items|Where-Object Class -eq 'msctls_progress32'|Select-Object -First 1
 if(-not $progress -or [JlsUiV3Native]::SendMessage($progress.Handle,1032,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -ne 70){throw "Native progress value is not 70"}
 $switch=$items|Where-Object {$_.Class -eq 'Button' -and $_.Text -eq 'ATIVADO'}|Select-Object -First 1
 if(-not $switch -or [JlsUiV3Native]::SendMessage($switch.Handle,240,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -ne 1){throw "Native switch is not checked"}
 if(-not($items|Where-Object {$_.Class -eq 'ComboBox'})){throw "Native select/optgroup was not created"}
 foreach($text in @('IMPORTANTE','ENFASE','va ativo = true','ESTILIZADO','DOCUMENTACAO','RESUMO_FECHADO','RESUMO_ABERTO','CONTEUDO_VISIVEL','DIALOGO_ABERTO')){if(-not($items|Where-Object Text -eq $text)){throw "Missing component text: $text"}}
 foreach($text in @('CONTEUDO_OCULTO','DIALOGO_FECHADO')){if($items|Where-Object Text -eq $text){throw "Closed component leaked text: $text"}}
 $strong=$items|Where-Object Text -eq 'IMPORTANTE'|Select-Object -First 1;$font=[JlsUiV3Native]::SendMessage($strong.Handle,49,[IntPtr]::Zero,[IntPtr]::Zero);$lf=[JlsUiV3Native+LogFont]::new();[JlsUiV3Native]::GetObject($font,[Runtime.InteropServices.Marshal]::SizeOf($lf),[ref]$lf)|Out-Null
 if($lf.Weight -lt 700){throw "strong did not use a bold native font"}
 $styled=$items|Where-Object Text -eq 'ESTILIZADO'|Select-Object -First 1;$styledFont=[JlsUiV3Native]::SendMessage($styled.Handle,49,[IntPtr]::Zero,[IntPtr]::Zero);$styledLf=[JlsUiV3Native+LogFont]::new();[JlsUiV3Native]::GetObject($styledFont,[Runtime.InteropServices.Marshal]::SizeOf($styledLf),[ref]$styledLf)|Out-Null
 if($styledLf.Italic -eq 0 -or $styledLf.Underline -eq 0 -or $styled.Height -lt 48){throw "fontStyle/textDecoration/lineHeight were not applied by the native renderer"}
 $accept=$items|Where-Object Text -eq 'ACEITAR'|Select-Object -First 1;$cancel=$items|Where-Object Text -eq 'CANCELAR'|Select-Object -First 1
 if(-not $accept -or -not $cancel -or $accept.Top -ne $cancel.Top -or $cancel.Left -le $accept.Right -or ($cancel.Left-$accept.Right) -lt 10){throw "row did not arrange actions horizontally with gap"}
 [JlsUiV3Native]::PostMessage($h,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 if(-not $p.WaitForExit(5000)){throw "Components process did not close"}
 $out=$p.StandardOutput.ReadToEnd();if($p.ExitCode -ne 0 -or $out -notmatch 'UI_V3_CLOSED'){throw "Components output invalid: $out $($p.StandardError.ReadToEnd())"}
 Write-Output "UI V3 OK: semantic text, native typography, progress, switch, optgroup, details, dialog and row gap are native"
} finally {if(-not $p.HasExited){$p.Kill();$p.WaitForExit()};$p.Dispose()}
