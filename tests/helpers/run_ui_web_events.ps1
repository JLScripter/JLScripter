param(
    [Parameter(Mandatory=$true)][string]$Jls,
    [string]$Fixture = '',
    [string]$ExamplesDirectory = '',
    [switch]$CancelCallback,
    [switch]$PreviewStudio,
    [string]$EvidenceDirectory = ''
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
if (-not ('JlsUiWebNative' -as [type])) {
Add-Type @'
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
public static class JlsUiWebNative {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    delegate bool EnumWindow(IntPtr handle, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumWindow callback, IntPtr data);
    [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr handle, uint command);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr handle);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr handle, int id);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr handle, uint message, IntPtr wparam, IntPtr lparam);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr handle, out Rect bounds);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr handle, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr handle);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr handle, out uint processId);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr handle, StringBuilder text, int count);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr handle, StringBuilder text, int count);
    [DllImport("user32.dll", SetLastError=true)] static extern IntPtr SendMessageTimeout(IntPtr handle, uint message, IntPtr wparam, IntPtr lparam, uint flags, uint timeout, out UIntPtr result);
    public static bool Responds(IntPtr handle) {
        UIntPtr result;
        return SendMessageTimeout(handle, 0, IntPtr.Zero, IntPtr.Zero, 3, 200, out result) != IntPtr.Zero;
    }
    public static IntPtr FindPanel(IntPtr host) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((handle, data) => {
            if (GetWindow(handle, 4) != host || !IsWindowVisible(handle)) return true;
            var name = new StringBuilder(128);
            GetClassName(handle, name, name.Capacity);
            if (name.ToString() != "JLScriptPreviewPanel") return true;
            found = handle;
            return false;
        }, IntPtr.Zero);
        return found;
    }
}
public sealed class JlsUiWebCapture : IDisposable {
    readonly Process process;
    readonly StringBuilder output = new StringBuilder(), error = new StringBuilder();
    readonly object gate = new object();
    public JlsUiWebCapture(Process value) {
        process = value;
        process.OutputDataReceived += OnOutput;
        process.ErrorDataReceived += OnError;
        process.BeginOutputReadLine(); process.BeginErrorReadLine();
    }
    void OnOutput(object sender, DataReceivedEventArgs e) { if(e.Data != null) lock(gate) output.AppendLine(e.Data); }
    void OnError(object sender, DataReceivedEventArgs e) { if(e.Data != null) lock(gate) error.AppendLine(e.Data); }
    public string Output { get { lock(gate) return output.ToString(); } }
    public string Error { get { lock(gate) return error.ToString(); } }
    public void Dispose() {
        process.OutputDataReceived -= OnOutput; process.ErrorDataReceived -= OnError;
    }
}
'@
}

function Find-Control($Root, [string]$Name, $Type = $null, [int]$TimeoutMs = 5000, [IntPtr]$StartingWindow = [IntPtr]::Zero) {
    $nameCondition = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty, $Name)
    $condition = $nameCondition
    if ($null -ne $Type) {
        $typeCondition = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty, $Type)
        $condition = [Windows.Automation.AndCondition]::new($nameCondition, $typeCondition)
    }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        try {
            # Scope is strictly the host belonging to the launched process.
            # Chromium's child accessibility provider has its own process ID.
            if ($StartingWindow -ne [IntPtr]::Zero) {
                if (-not [JlsUiWebNative]::IsWindow($StartingWindow)) {
                    throw "WebView window closed before rendering: $Name"
                }
                $Root = [Windows.Automation.AutomationElement]::FromHandle($StartingWindow)
            }
            if ($null -ne $Root) {
                $result = $Root.FindFirst([Windows.Automation.TreeScope]::Descendants, $condition)
                if ($null -ne $result) { return $result }
            }
        } catch [Windows.Automation.ElementNotAvailableException] {}
        Start-Sleep -Milliseconds 40
    } while ($timer.ElapsedMilliseconds -lt $TimeoutMs)
    throw "UI Automation control unavailable: $Name"
}
function Wait-Output([string]$Text, [int]$TimeoutMs = 5000) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($capture.Output.IndexOf($Text, [StringComparison]::Ordinal) -lt 0) {
        if ($process.HasExited) { throw "Runtime exited waiting for '$Text': $($capture.Output) $($capture.Error)" }
        if ($timer.ElapsedMilliseconds -gt $TimeoutMs) { throw "Missing event output '$Text': $($capture.Output) $($capture.Error)" }
        Start-Sleep -Milliseconds 20
    }
}
function Invoke-Button([string]$Name, [switch]$Startup) {
    $type = [Windows.Automation.ControlType]::Button
    $button = if ($Startup) { Find-Control $null $Name $type 30000 $handle }
              else { Find-Control $root $Name $type }
    $pattern = $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern)
    ([Windows.Automation.InvokePattern]$pattern).Invoke()
}

function Wait-Studio([scriptblock]$Condition, [string]$Label, [int]$TimeoutMs = 15000) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        if ($process.HasExited -or $capture.Error.Contains('Fallback nativo')) {
            throw "Preview Studio failed while waiting for '$Label': $($capture.Error)"
        }
        $result = & $Condition
        if ($result) { return $result }
        Start-Sleep -Milliseconds 40
    } while ($timer.ElapsedMilliseconds -lt $TimeoutMs)
    throw "Missing Preview Studio event '$Label': $($capture.Error)"
}

function Invoke-StudioButton([IntPtr]$Panel, [string]$Name) {
    $element = Find-Control $null $Name ([Windows.Automation.ControlType]::Button) 5000 $Panel
    $pattern = [Windows.Automation.InvokePattern]$element.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern)
    $pattern.Invoke()
}

if ($ExamplesDirectory) {
    $headings = [ordered]@{
        'login.jls' = 'Bem-vindo ao JLScript'
        'dashboard.jls' = 'Visão geral'
        'formulario.jls' = 'Fale com a equipe'
        'menu_lateral.jls' = 'Início'
        'cards_responsivos.jls' = 'Construa em JLScript'
        'animacoes.jls' = 'Movimento com propósito'
        'eventos_estado.jls' = 'Estado é JLScript'
    }
    $results = foreach ($example in $headings.Keys) {
        $info = [Diagnostics.ProcessStartInfo]::new($Jls)
        $path = Join-Path $ExamplesDirectory $example
        $info.Arguments = "--no-color run `"$path`""
        $info.WorkingDirectory = Split-Path -Parent $ExamplesDirectory
        $info.UseShellExecute = $false
        $info.CreateNoWindow = $true
        $info.RedirectStandardOutput = $true
        $info.RedirectStandardError = $true
        $info.StandardOutputEncoding = [Text.UTF8Encoding]::new($false)
        $info.StandardErrorEncoding = [Text.UTF8Encoding]::new($false)
        $info.EnvironmentVariables['JLS_UI_RENDERER'] = 'web'
        $child = [Diagnostics.Process]::Start($info)
        $log = [JlsUiWebCapture]::new($child)
        try {
            $window = [IntPtr]::Zero
            $timer = [Diagnostics.Stopwatch]::StartNew()
            while (-not $child.HasExited -and $timer.ElapsedMilliseconds -lt 10000) {
                $child.Refresh()
                if ($child.MainWindowHandle -ne [IntPtr]::Zero) {
                    $window = $child.MainWindowHandle
                    break
                }
                Start-Sleep -Milliseconds 40
            }
            if ($window -eq [IntPtr]::Zero) { throw "Example $example did not open: $($log.Output) $($log.Error)" }
            $owner = [uint32]0
            [JlsUiWebNative]::GetWindowThreadProcessId($window, [ref]$owner) | Out-Null
            $class = [Text.StringBuilder]::new(256)
            [JlsUiWebNative]::GetClassName($window, $class, 256) | Out-Null
            if ($owner -ne $child.Id -or $class.ToString() -ne 'JLScriptWebUIWindowV3') { throw "Example $example used the wrong host" }
            # Native HWND creation precedes asynchronous WebView navigation.
            # Match the renderer's startup budget and refresh the UIA root.
            try { Find-Control $null $headings[$example] $null 30000 $window | Out-Null }
            catch { throw "Example $example did not render: $_ $($log.Output) $($log.Error)" }
            # Let asynchronous CSS validation reach the interpreter before closing.
            Start-Sleep -Milliseconds 200
            if ($child.HasExited) { throw "Example $example exited after rendering: $($log.Output) $($log.Error)" }
            if (-not $child.CloseMainWindow()) { throw "Cannot close owned example $example" }
            if (-not $child.WaitForExit(10000)) { throw "Example $example did not finish after WM_CLOSE" }
            $child.WaitForExit()
            if ($child.ExitCode -ne 0 -or $log.Error -match 'UIStyle|UIWebViewError|Erro no callback') { throw "Example $example failed: $($log.Output) $($log.Error)" }
            [pscustomobject]@{ file=$example; exitCode=$child.ExitCode; heading=$headings[$example]; backend=$class.ToString(); output=$log.Output; error=$log.Error }
        } finally {
            if (-not $child.HasExited) { $child.Kill(); $child.WaitForExit() }
            $log.Dispose()
            $child.Dispose()
        }
    }
    if ($EvidenceDirectory) {
        New-Item -ItemType Directory -Path $EvidenceDirectory -Force | Out-Null
        $results | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $EvidenceDirectory 'examples-runtime.json') -Encoding utf8
    }
    $results | Format-Table file,exitCode,backend
    Write-Output 'UI_WEB_EXAMPLES_OK: seven actual .jls applications rendered accessible content and closed cleanly.'
    exit 0
}
if (-not $Fixture) { throw 'Provide Fixture or ExamplesDirectory.' }

$studioFixture = $null
if ($PreviewStudio) {
    $studioFixture = Join-Path ([IO.Path]::GetTempPath()) ('jls-preview-studio-' + [guid]::NewGuid().ToString('N') + '.jls')
    Copy-Item -LiteralPath $Fixture -Destination $studioFixture
    $Fixture = $studioFixture
}
$start = [Diagnostics.ProcessStartInfo]::new($Jls)
$start.Arguments = "--no-color run `"$Fixture`""
$start.WorkingDirectory = Split-Path -Parent $PSScriptRoot
$start.UseShellExecute = $false
$start.CreateNoWindow = $true
$start.RedirectStandardOutput = $true
$start.RedirectStandardError = $true
$start.StandardOutputEncoding = [Text.UTF8Encoding]::new($false)
$start.StandardErrorEncoding = [Text.UTF8Encoding]::new($false)
$start.EnvironmentVariables['JLS_UI_RENDERER'] = 'web'
$process = [Diagnostics.Process]::Start($start)
$capture = [JlsUiWebCapture]::new($process)
try {
    $handle = [IntPtr]::Zero
    for ($attempt = 0; $attempt -lt 200 -and -not $process.HasExited; $attempt++) {
        $process.Refresh()
        $candidate = $process.MainWindowHandle
        if ($candidate -ne [IntPtr]::Zero) {
            $ownerId = [uint32]0
            [JlsUiWebNative]::GetWindowThreadProcessId($candidate, [ref]$ownerId) | Out-Null
            $title = [Text.StringBuilder]::new(256)
            [JlsUiWebNative]::GetWindowText($candidate, $title, 256) | Out-Null
            if ($ownerId -eq $process.Id -and $title.ToString() -eq 'JLScript UI V3 Events') {
                $handle = $candidate
                break
            }
        }
        Start-Sleep -Milliseconds 50
    }
    if ($handle -eq [IntPtr]::Zero) { throw "Owned WebView window unavailable: $($capture.Error)" }
    $class = [Text.StringBuilder]::new(256)
    [JlsUiWebNative]::GetClassName($handle, $class, 256) | Out-Null
    if ($class.ToString() -ne 'JLScriptWebUIWindowV3') { throw "Wrong rendering backend: $class" }
    $root = [Windows.Automation.AutomationElement]::FromHandle($handle)

    if ($PreviewStudio) {
        # Open immediately after obtaining the native HWND. Cold WebView initialization
        # must not commit the preview to the native fallback for this window.
        $button = [JlsUiWebNative]::GetDlgItem($handle, 0x7f00)
        if ($button -eq [IntPtr]::Zero -or ![JlsUiWebNative]::PostMessage($handle, 0x111, [IntPtr]0x7f00, $button)) {
            throw 'Cannot invoke the Preview Studio trigger.'
        }
        $panel = Wait-Studio {
            $window = [JlsUiWebNative]::FindPanel($handle)
            if ($window -ne [IntPtr]::Zero) { $window }
        } 'panel HWND'
        Wait-Studio { $capture.Error.Contains('WebView2 HTML pronto') } 'HTML ready' | Out-Null
        # Test launches may be behind the user's foreground app. Raise only this
        # test-owned popup, without stealing focus or changing production z-order.
        if (![JlsUiWebNative]::SetWindowPos($panel, [IntPtr](-1), 0, 0, 0, 0, 0x53)) {
            throw 'Cannot expose the test panel to UI Automation.'
        }
        Invoke-StudioButton $panel 'Celular'
        $times = [char]0x00d7
        Find-Control $null "390 $times 844" $null 5000 $panel | Out-Null
        $before = [JlsUiWebNative+Rect]::new()
        [JlsUiWebNative]::GetClientRect($panel, [ref]$before) | Out-Null
        if (![JlsUiWebNative]::SetWindowPos($handle, [IntPtr]::Zero, 0, 0, 640, 480, 0x4016)) {
            throw 'Cannot resize the WebView host.'
        }
        Wait-Studio {
            $after = [JlsUiWebNative+Rect]::new()
            [JlsUiWebNative]::GetClientRect($panel, [ref]$after) -and $after.Bottom -lt $before.Bottom
        } 'panel client bounds'
        Invoke-StudioButton $panel 'Paisagem'
        Find-Control $null "844 $times 390" $null 5000 $panel | Out-Null
        if (![JlsUiWebNative]::Responds($handle)) { throw 'Host stopped pumping messages.' }
        Invoke-StudioButton $panel 'Fechar'
        Wait-Studio { ![JlsUiWebNative]::IsWindowVisible($panel) } 'close from HTML' | Out-Null
        if (![JlsUiWebNative]::PostMessage($handle, 0x111, [IntPtr]0x7f00, $button)) {
            throw 'Cannot reopen the Preview Studio panel.'
        }
        Wait-Studio { [JlsUiWebNative]::FindPanel($handle) -eq $panel } 'reopen same panel' | Out-Null
        Find-Control $null "844 $times 390" $null 5000 $panel | Out-Null
        $changed = [IO.File]::ReadAllText($Fixture).Replace('JLScript UI V3 Events', 'JLScript UI V3 Events Updated')
        [IO.File]::WriteAllText($Fixture, $changed, [Text.UTF8Encoding]::new($false))
        Invoke-StudioButton $panel 'Atualizar'
        $newHandle = Wait-Studio {
            $process.Refresh()
            $candidate = $process.MainWindowHandle
            if ($candidate -ne [IntPtr]::Zero -and $candidate -ne $handle) {
                $newTitle = [Text.StringBuilder]::new(256)
                [JlsUiWebNative]::GetWindowText($candidate, $newTitle, 256) | Out-Null
                if ($newTitle.ToString() -eq 'JLScript UI V3 Events Updated') { $candidate }
            }
        } 'reload reads the saved source into a fresh host' 22000
        Find-Control $null 'Incrementar' ([Windows.Automation.ControlType]::Button) 10000 $newHandle | Out-Null
        if (![JlsUiWebNative]::PostMessage($newHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) -or
            !$process.WaitForExit(10000)) { throw 'Reloaded host did not close.' }
        $process.WaitForExit()
        if ($process.ExitCode -ne 0 -or $capture.Error.Contains('Fallback nativo') -or
            !$capture.Output.Contains('UI_V3_EVENTS_CLOSED')) { throw "Preview Studio shutdown: $($capture.Output) $($capture.Error)" }
        Write-Output 'UI_PREVIEW_STUDIO_WEB_OK: HTML handshake, bidirectional viewport updates, resize, close and reopen, saved-source reload, and clean shutdown.'
        exit 0
    }

    if ($CancelCallback) {
        Invoke-Button 'Loop cancelável' -Startup
        Wait-Output 'UI_V3_LOOP_START'
        if (-not [JlsUiWebNative]::Responds($handle)) { throw 'GUI stopped responding during JLScript loop.' }
        if (-not $process.CloseMainWindow()) { throw 'Cannot close window during callback.' }
        if (-not $process.WaitForExit(10000)) { throw 'Closing window did not cancel its running JLScript loop.' }
        $process.WaitForExit()
        if ($process.ExitCode -ne 0 -or -not $capture.Output.Contains('UI_V3_EVENTS_CLOSED')) { throw "Cancellation did not release interpreter: $($capture.Output) $($capture.Error)" }
        Write-Output 'UI_WEB_CANCEL_OK: native close cancelled an active JLScript loop and returned to the interpreter.'
        exit 0
    }

    Invoke-Button 'Incrementar' -Startup
    Wait-Output 'UI_V3_CLICK=1'
    Find-Control $root 'Contagem: 1' | Out-Null

    $entry = Find-Control $root 'Entry' ([Windows.Automation.ControlType]::Edit)
    $value = [Windows.Automation.ValuePattern]$entry.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern)
    $value.SetValue('Olá Unicode')
    Wait-Output 'UI_V3_INPUT=Olá Unicode'
    Find-Control $root 'Olá Unicode' | Out-Null

    $checkbox = Find-Control $root 'Aceito' ([Windows.Automation.ControlType]::CheckBox)
    $toggle = [Windows.Automation.TogglePattern]$checkbox.GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
    $toggle.Toggle()
    Wait-Output 'UI_V3_CHECKED=true'

    $selectionVerified = $false
    $combo = Find-Control $root 'Options' ([Windows.Automation.ControlType]::ComboBox)
    $expand = $null
    if ($combo.TryGetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$expand)) {
        ([Windows.Automation.ExpandCollapsePattern]$expand).Expand()
        try {
            $option = $null
            try { $option = Find-Control $root 'Segundo' $null 1000 }
            catch {
                # Some Chromium versions host the popup outside this owned subtree.
                # Never search the user's desktop or claim that the test selected it.
                Write-Output "UIA_SELECT_UNAVAILABLE: $($_.Exception.Message)"
            }
            if ($null -ne $option) {
                $selection = $null
                if ($option.TryGetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern, [ref]$selection)) {
                    ([Windows.Automation.SelectionItemPattern]$selection).Select()
                    # A present selection provider must actually dispatch its event.
                    # Do not downgrade a failed callback to an accessibility skip.
                    Wait-Output 'UI_V3_SELECTED=second'
                    $selectionVerified = $true
                } else { Write-Output 'UIA_SELECT_UNAVAILABLE: option has no SelectionItemPattern' }
            }
        } finally {
            try { ([Windows.Automation.ExpandCollapsePattern]$expand).Collapse() }
            catch { Write-Output "UIA_POPUP_CLOSE: $($_.Exception.Message)" }
        }
    }

    Invoke-Button 'Operação lenta'
    Wait-Output 'UI_V3_SLOW_START'
    if ($capture.Output.Contains('UI_V3_SLOW_END')) { throw 'Slow callback ended before responsiveness check; test did not observe the required interval.' }
    if (-not [JlsUiWebNative]::Responds($handle)) { throw 'GUI did not answer WM_NULL while interpreter callback was waiting.' }
    Wait-Output 'UI_V3_SLOW_END'
    Find-Control $root 'Concluído' | Out-Null

    Invoke-Button 'Erro controlado'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (($capture.Error + $capture.Output).IndexOf('variavelInexistenteParaTesteUI', [StringComparison]::Ordinal) -lt 0) {
        if ($process.HasExited -or $timer.ElapsedMilliseconds -gt 5000) { throw "Expected controlled callback diagnostic not observed: $($capture.Error)" }
        Start-Sleep -Milliseconds 20
    }
    if (-not [JlsUiWebNative]::IsWindow($handle) -or $process.HasExited) { throw 'Callback failure closed the window.' }
    Invoke-Button 'Incrementar'
    Wait-Output 'UI_V3_CLICK=2'
    Find-Control $root 'Contagem: 2' | Out-Null
    Invoke-Button 'Fechar'
    if (-not $process.WaitForExit(10000)) { throw 'Window did not close cleanly.' }
    $process.WaitForExit()
    if ($process.ExitCode -ne 0 -or -not $capture.Output.Contains('UI_V3_EVENTS_CLOSED')) {
        throw "Runtime failed after close: $($process.ExitCode) $($capture.Output) $($capture.Error)"
    }
    if ($EvidenceDirectory) {
        New-Item -ItemType Directory -Path $EvidenceDirectory -Force | Out-Null
        [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'events-stdout.log'), $capture.Output, [Text.UTF8Encoding]::new($false))
        [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'events-stderr.log'), $capture.Error, [Text.UTF8Encoding]::new($false))
    }
    Write-Output "UI_WEB_EVENTS_OK: HWND=$handle class=$class; click/input/checked/model update, responsive GUI during callback, nonfatal exception, clean close. UIA select=$selectionVerified"
} finally {
    if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $capture.Dispose()
    $process.Dispose()
    if ($studioFixture) { Remove-Item -LiteralPath $studioFixture -ErrorAction SilentlyContinue }
}
