param(
    [Parameter(Mandatory=$true)][string]$Jls,
    [Parameter(Mandatory=$true)][string]$Fixture,
    [Parameter(Mandatory=$true)][string]$Output
)

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class JlsUiCaptureNative {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr wparam, IntPtr lparam);
}
'@

$Jls = (Resolve-Path -LiteralPath $Jls).Path
$Fixture = (Resolve-Path -LiteralPath $Fixture).Path
$Output = [IO.Path]::GetFullPath($Output)
$start = [Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments = "--no-color run `"$Fixture`""
$start.WorkingDirectory = Split-Path (Split-Path $Fixture -Parent) -Parent
$start.UseShellExecute = $false
$process = [Diagnostics.Process]::Start($start)
try {
    $handle = [IntPtr]::Zero
    for ($attempt = 0; $attempt -lt 80 -and $handle -eq [IntPtr]::Zero -and -not $process.HasExited; $attempt++) {
        Start-Sleep -Milliseconds 100
        $process.Refresh()
        $handle = $process.MainWindowHandle
    }
    if ($handle -eq [IntPtr]::Zero) { throw "A janela JLScript não abriu para captura." }
    Start-Sleep -Milliseconds 250
    $rect = [JlsUiCaptureNative+Rect]::new()
    if (-not [JlsUiCaptureNative]::GetWindowRect($handle, [ref]$rect)) { throw "Não foi possível medir a janela JLScript." }
    $width = $rect.Right - $rect.Left
    $height = $rect.Bottom - $rect.Top
    $bitmap = [Drawing.Bitmap]::new($width, $height)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, [Drawing.Size]::new($width, $height))
        $directory = Split-Path $Output -Parent
        if ($directory -and -not (Test-Path -LiteralPath $directory)) { New-Item -ItemType Directory -Path $directory | Out-Null }
        $bitmap.Save($Output, [Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $graphics.Dispose()
        $bitmap.Dispose()
    }
    [JlsUiCaptureNative]::PostMessage($handle, 16, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    if (-not $process.WaitForExit(5000)) { throw "A janela JLScript não fechou após a captura." }
    Write-Output $Output
}
finally {
    if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $process.Dispose()
}
