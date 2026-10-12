param([string]$Code = 'code', [string]$ProjectRoot = (Split-Path -Parent $PSScriptRoot), [string]$DevelopmentPath = $ProjectRoot)
$ErrorActionPreference = 'Stop'
$jlsExtensionRoot = [IO.Path]::GetFullPath($ProjectRoot)
$jlsArtifacts = Join-Path $jlsExtensionRoot 'tests\artifacts'
$jlsProfile = Join-Path $jlsArtifacts ('host-profile-' + [Guid]::NewGuid().ToString('N'))
$jlsExtensions = Join-Path $jlsProfile 'isolated-extensions'
New-Item -ItemType Directory -Path $jlsArtifacts -Force | Out-Null
New-Item -ItemType Directory -Path $jlsExtensions -Force | Out-Null
$jlsReport = Join-Path $jlsArtifacts ('extension-host-' + [Guid]::NewGuid().ToString('N') + '.json')
$jlsLog = Join-Path $jlsArtifacts 'extension-host.log'
$jlsPreviousReport = $env:JLS_EXTENSION_TEST_REPORT
try {
    $env:JLS_EXTENSION_TEST_REPORT = $jlsReport
    # Use an explicit CommonJS entrypoint and a separate extensions directory.
    # --verbose keeps the CLI attached and captures early host-load failures.
    & $Code --new-window --disable-extensions --disable-workspace-trust --skip-welcome --skip-release-notes --verbose "--user-data-dir=$jlsProfile" "--extensions-dir=$jlsExtensions" "--extensionDevelopmentPath=$DevelopmentPath" "--extensionTestsPath=$(Join-Path $PSScriptRoot 'host\index.js')" (Join-Path $PSScriptRoot 'host\workspace') *>&1 | Tee-Object -FilePath $jlsLog | Out-Null
} finally {
    $env:JLS_EXTENSION_TEST_REPORT = $jlsPreviousReport
}
if ($LASTEXITCODE -ne 0) { throw "Extension Host falhou com exit $LASTEXITCODE; confira $jlsReport e $jlsLog" }
# code.cmd dispatches a GUI process and may return before the test runner exits.
$jlsDeadline = [DateTime]::UtcNow.AddSeconds(60)
while (-not (Test-Path -LiteralPath $jlsReport) -and [DateTime]::UtcNow -lt $jlsDeadline) { Start-Sleep -Milliseconds 200 }
if (-not (Test-Path -LiteralPath $jlsReport)) { throw 'Extension Host nao produziu o relatorio.' }
$jlsResult = Get-Content -LiteralPath $jlsReport -Raw | ConvertFrom-Json
if ($jlsResult.status -ne 'PASS') { throw $jlsResult.error }
Copy-Item -LiteralPath $jlsReport -Destination (Join-Path $jlsArtifacts 'extension-host.json') -Force
Write-Host "Extension Host real: $($jlsResult.tests.Count) cenarios PASS; VS Code $($jlsResult.vscode); JLScript $($jlsResult.extension)"
