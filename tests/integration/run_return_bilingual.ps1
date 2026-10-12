param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$ErrorActionPreference = 'Stop'
$Jls = (Resolve-Path -LiteralPath $Jls).Path
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
Push-Location -LiteralPath $ProjectRoot
try {
    $runtime = (& $Jls --no-color run 'tests/e2e/runtime/functions/function_return_bilingual_test.jls' 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or -not $runtime.Contains('FUNCTION_RETURN_BILINGUAL_E2E_OK')) {
        throw "Retorno PT/EN no runtime falhou:`n$runtime"
    }
    Write-Output $runtime.Trim()

    $fixture = 'tests/e2e/compiler/function_return_bilingual_test.jls'
    $interpreted = (& $Jls --no-color run $fixture 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "Fixture de compilacao falhou no interpreter:`n$interpreted" }
    $expected = @('10', '42', '3', '-1') -join "`n"
    if ($interpreted.Replace("`r`n", "`n") -ne $expected) {
        throw "Saida interpretada inesperada:`n$interpreted"
    }

    $executable = Join-Path $ProjectRoot 'tests/build/functions/function_return_bilingual_test.exe'
    $build = (& $Jls --no-color build $fixture --release --output $executable 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "Build nativa de retorno PT/EN falhou:`n$build"
    }
    $compiled = (& $executable 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $compiled.Replace("`r`n", "`n") -ne $expected) {
        throw "Saida compilada divergiu do interpreter:`n$compiled"
    }
    Write-Output $build.Trim()
    Write-Output $compiled
    Write-Output 'RETURN_BILINGUAL_INTEGRATION_OK: PT/EN, tres formas de funcao, closures, valores falsy, finally e executavel C++ real.'
}
finally { Pop-Location }
