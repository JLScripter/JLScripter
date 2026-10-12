param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Continue'
Push-Location -LiteralPath $ProjectRoot
try {
    $output = (& $Jls --no-color run tests/e2e/runtime/exceptions.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'EXCEPTIONS_E2E_OK') { throw "Excecoes E2E falharam: $output" }
    if ((Get-Content tests/build/exception-trace.txt -Raw -ErrorAction Stop) -ne 'ABCDEFGHIIJKL') { throw 'finally/controle de fluxo incorreto.' }
    $path = Join-Path $ProjectRoot 'tests/build/exception-finally-error.txt'
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
    $output = (& $Jls --no-color run tests/e2e/runtime/exception_unhandled.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -eq 0 -or $output -notmatch 'JL013' -or $output -notmatch 'json.parsear') { throw "Erro original nao propagou: $output" }
    if ((Get-Content -LiteralPath $path -Raw -ErrorAction Stop) -ne 'finally-real') { throw 'finally nao ocorreu antes do erro.' }
    $output = (& $Jls --no-color run tests/e2e/runtime/exception_mixed_language.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -eq 0 -or $output -notmatch 'JL003') { throw "Mistura de idiomas nao foi diagnosticada: $output" }
    Write-Output 'EXCEPTIONS_INTEGRATION_OK: erro real, PT/EN, finally, return, break, continue e propagacao.'
} finally { Pop-Location }
