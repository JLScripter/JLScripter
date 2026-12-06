param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Fixture, [string]$Expected = 'UI_CLOSED', [uint32]$ExpectedBackground = 0x101010)
$ErrorActionPreference = 'Stop'

$native = @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class JlsUiTestNative {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out Rect r);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder text, int size);
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint relation);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string type, string title);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int command);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
    [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr dc);
    [DllImport("gdi32.dll")] public static extern uint GetPixel(IntPtr dc, int x, int y);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleBitmap(IntPtr dc, int width, int height);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr value);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr value);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    public static uint ReadBackground(IntPtr h) {
        IntPtr dc=GetDC(h), memory=CreateCompatibleDC(dc), bitmap=CreateCompatibleBitmap(dc,10,10);
        IntPtr old=SelectObject(memory,bitmap);
        try { return PrintWindow(h,memory,1) ? GetPixel(memory,5,5) : 0xffffffff; }
        finally { SelectObject(memory,old); DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(h,dc); }
    }
}
'@
Add-Type $native

for ($round = 1; $round -le 2; $round++) {
    $start = [Diagnostics.ProcessStartInfo]::new($Jls)
    $start.Arguments = "--no-color run `"$Fixture`""
    $start.WorkingDirectory = Split-Path -Parent $PSScriptRoot
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($start)
    try {
        $handle = [IntPtr]::Zero
        for ($attempt = 0; $attempt -lt 80 -and $handle -eq [IntPtr]::Zero -and -not $process.HasExited; $attempt++) {
            Start-Sleep -Milliseconds 100
            $candidate = [JlsUiTestNative]::FindWindowEx([IntPtr]::Zero, [IntPtr]::Zero, 'JLScriptNativeUIWindowV1', 'JLScript UI Test')
            if ($candidate -ne [IntPtr]::Zero) {
                $handle = $candidate
                break
            }
            $process.Refresh()
            $candidate = $process.MainWindowHandle
            if ($candidate -ne [IntPtr]::Zero) {
                $c = [Text.StringBuilder]::new(128)
                [JlsUiTestNative]::GetClassName($candidate, $c, 128) | Out-Null
                if ($c.ToString() -eq 'JLScriptNativeUIWindowV1') {
                    $handle = $candidate
                    break
                }
            }
        }
        if ($handle -eq [IntPtr]::Zero) { throw "UI não abriu. $($process.StandardError.ReadToEnd())" }
        $title = [Text.StringBuilder]::new(128)
        $class = [Text.StringBuilder]::new(128)
        [JlsUiTestNative]::GetWindowText($handle, $title, 128) | Out-Null
        [JlsUiTestNative]::GetClassName($handle, $class, 128) | Out-Null
        if ($class.ToString() -ne 'JLScriptNativeUIWindowV1' -or $title.ToString() -ne 'JLScript UI Test') { throw "Janela/título inválido: $class / $title" }
        $rect = [JlsUiTestNative+Rect]::new()
        [JlsUiTestNative]::GetClientRect($handle, [ref]$rect) | Out-Null
        if ($rect.Right -ne 800 -or $rect.Bottom -ne 600) { throw "Tamanho inválido: $($rect.Right)x$($rect.Bottom)" }
        # Finding the window does not mean its children have finished mounting.
        # Poll the same required controls; retain the assertion and deadline.
        $children = @()
        for ($controlAttempt = 0; $controlAttempt -lt 80; $controlAttempt++) {
            $children = @()
            $document = [JlsUiTestNative]::FindWindowEx($handle, [IntPtr]::Zero, 'JLScriptNativeUIWindowV1', 'JLScript Document')
            if ($document -ne [IntPtr]::Zero) {
                $child = [JlsUiTestNative]::GetWindow($document, 5)
                while ($child -ne [IntPtr]::Zero) {
                    $childClass = [Text.StringBuilder]::new(128)
                    $childText = [Text.StringBuilder]::new(128)
                    [JlsUiTestNative]::GetClassName($child, $childClass, 128) | Out-Null
                    [JlsUiTestNative]::GetWindowText($child, $childText, 128) | Out-Null
                    $children += "$($childClass):$($childText)"
                    $child = [JlsUiTestNative]::GetWindow($child, 2)
                }
            }
            if (($children | Where-Object { $_ -like 'Static:*mundo' }) -and
                ($children | Where-Object { $_ -eq 'Button:Clique aqui' })) { break }
            if ($process.HasExited) { break }
            Start-Sleep -Milliseconds 50
        }
        if (-not ($children | Where-Object { $_ -like 'Static:*mundo' }) -or
            -not ($children | Where-Object { $_ -eq 'Button:Clique aqui' })) { throw "Native controls invalid: $($children -join ', ')" }
        $pixel = 0
        for ($paintAttempt = 0; $paintAttempt -lt 30; $paintAttempt++) {
            # Read an offscreen render of the actual window; GetPixel on its
            # screen DC fails when another application obscures the test window.
            $pixel = [JlsUiTestNative]::ReadBackground($document)
            if ($pixel -eq $ExpectedBackground) { break }
            Start-Sleep -Milliseconds 50
        }
        if ($pixel -ne $ExpectedBackground) { throw "Fundo inválido: $pixel" }
        [JlsUiTestNative]::ShowWindow($handle, 6) | Out-Null
        if (-not [JlsUiTestNative]::IsIconic($handle)) { throw 'Minimizar falhou.' }
        [JlsUiTestNative]::ShowWindow($handle, 3) | Out-Null
        if (-not [JlsUiTestNative]::IsZoomed($handle)) { throw 'Maximizar falhou.' }
        [JlsUiTestNative]::PostMessage($handle, 16, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        if (-not $process.WaitForExit(5000)) { throw 'Processo não terminou após fechar.' }
        if ($process.ExitCode -ne 0 -or $process.StandardOutput.ReadToEnd() -notmatch $Expected) { throw "Saída inválida: $($process.ExitCode)" }
        Write-Output "UI round $round OK: native window, controls, color, sizing, min/max, close"
    } finally {
        if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
    }
}
