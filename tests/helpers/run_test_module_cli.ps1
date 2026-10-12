param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$PassFixture,
    [Parameter(Mandatory = $true)][string]$FailFixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/test-cli-project"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { throw "Diretório temporário fora do projeto." }
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    $tests = New-Item -ItemType Directory -Path (Join-Path $temporary "tests") -Force
    Copy-Item -LiteralPath $PassFixture -Destination (Join-Path $tests.FullName "soma.test.jls")
    Push-Location $temporary
    try {
        $pass = (& $Jls --no-color test 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "jls test deveria passar:`n$pass" }
        if ($pass -notmatch "1 teste passou" -or $pass -notmatch "0 falharam") { throw "Resumo de sucesso incorreto:`n$pass" }

        Copy-Item -LiteralPath $FailFixture -Destination (Join-Path $tests.FullName "falha.test.jls")
        $fail = (& $Jls --no-color test 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "jls test deveria retornar código diferente de zero:`n$fail" }
        foreach ($expected in @("Esperado: 4", "Recebido: 5", "1 falhou")) {
            if ($fail -notmatch [regex]::Escape($expected)) { throw "Saída de falha ausente: $expected`n$fail" }
        }
        Write-Output $pass.TrimEnd()
        Write-Output $fail.TrimEnd()
    }
    finally { Pop-Location }
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
