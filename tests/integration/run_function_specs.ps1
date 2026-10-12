param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Continue'
Push-Location -LiteralPath $ProjectRoot
try {
    $output = (& $Jls --no-color run tests/e2e/runtime/function_specs.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'FUNCTION_SPEC_E2E_OK') { throw "E2E falhou: $output" }
    $path = Join-Path $ProjectRoot 'tests/build/function-spec-real.txt'
    if ((Get-Content -LiteralPath $path -Raw -ErrorAction Stop) -ne 'JLScript contrato real') { throw 'Efeito real de arquivo incorreto.' }
    $cases = @(
        @{ File = 'function_spec_type_error.jls'; Expected = @('JL013', 'json.parsear', 'STRING', 'NUMBER') },
        @{ File = 'function_spec_missing_error.jls'; Expected = @('JL013', 'file.ler', 'path', 'MISSING') },
        @{ File = 'function_spec_port_error.jls'; Expected = @('JL013', 'api.servidor', 'port', 'NUMBER', 'STRING') },
        @{ File = 'function_spec_encoding_error.jls'; Expected = @('JL013', 'encoding', 'utf-8') }
    )
    foreach ($case in $cases) {
        $output = (& $Jls --no-color run (Join-Path 'tests/e2e/runtime' $case.File) 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "Erro esperado nao aconteceu: $($case.File)" }
        foreach ($expected in $case.Expected) {
            if ($output -notmatch [regex]::Escape($expected)) { throw "Campo $expected ausente em $($case.File): $output" }
        }
    }
    Write-Output 'FUNCTION_SPEC_INTEGRATION_OK: aliases, defaults, tipos, config, erro estruturado e arquivo real.'
} finally { Pop-Location }
