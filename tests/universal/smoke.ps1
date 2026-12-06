param([string]$Exe = ".\build\jls.exe")
$ErrorActionPreference = "Stop"
$exePath = (Resolve-Path $Exe).Path
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$cases = @(
    @("icons", "play"), @("wind", "bg-purple"), @("css-properties", "grid"),
    @("html-elements", "sidebar"), @("fonts"), @("wind-css", "p-4 hover:bg-purple-500"),
    @("run", (Join-Path $root "universal-examples\smoke.jls"))
)
foreach ($case in $cases) {
    $output = & $exePath @case 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Falhou: $($case -join ' ')`n$output" }
    $output | Write-Host
}
$dir = Join-Path ([IO.Path]::GetTempPath()) ("jls-universal-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $dir | Out-Null
Push-Location $dir
try {
    & $exePath dist (Join-Path $root "universal-examples\site.jls")
    if ($LASTEXITCODE -ne 0) { throw "Falha DIST" }
    $html = Get-Content .\dist\index.html -Raw
    if ($html -notmatch "Universal Engine" -or $html -match "chrome.webview") { throw "HTML invalido" }
    Write-Host "PASS: exportacao estatica"
} finally { Pop-Location; Remove-Item -LiteralPath $dir -Recurse -Force }
