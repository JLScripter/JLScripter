param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Continue'
Push-Location -LiteralPath $ProjectRoot
try {
    $workerOutput = Join-Path $ProjectRoot 'tests/build/scope-shutdown-worker.txt'
    if (Test-Path -LiteralPath $workerOutput) { Remove-Item -LiteralPath $workerOutput -Force -ErrorAction Stop }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $output = (& $Jls --no-color run tests/e2e/runtime/scope_lifetime.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'SCOPE_LIFETIME_E2E_OK') { throw "Closures reais falharam: $output" }
    if ((Get-Content -LiteralPath tests/build/scope-lifetime-result.txt -Raw -ErrorAction Stop) -ne '84000|42') { throw 'Resultado real de closures/SQLite incorreto.' }
    if ((Get-Content -LiteralPath $workerOutput -Raw -ErrorAction Stop) -ne 'shutdown-worker-finished') { throw 'Worker retido pela closure nao terminou durante shutdown.' }
    if ($timer.Elapsed.TotalSeconds -gt 10) { throw 'Encerramento de closures ultrapassou limite.' }
    Write-Output 'SCOPE_LIFETIME_INTEGRATION_OK: closures mutaveis/ciclicas, 2000 iteracoes, SQLite e worker real terminado no shutdown.'
} finally { Pop-Location }
