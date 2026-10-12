param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/phase1-modules"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Diretório temporário fora do projeto."
}

if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    Push-Location $root
    try {
        $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "Fase 1 falhou:`n$output" }
        foreach ($expected in @("Nova linha", "dados.txt", "123", "Lucas, Silva", "Servidor iniciado")) {
            if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
        }
        Write-Output $output.TrimEnd()
    }
    finally { Pop-Location }
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
