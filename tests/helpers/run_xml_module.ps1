param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$UnsafeFixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/xml-module"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Diretório temporário fora do projeto."
}
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    Push-Location $root
    try {
        $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "#xml falhou:`n$output" }
        foreach ($expected in @("Lucas & Joicy", "editor", "<usuario>", "true")) {
            if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
        }
        $blocked = (& $Jls --no-color run $UnsafeFixture 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "DTD/XXE não foi bloqueado:`n$blocked" }
        if ($blocked -notmatch "DTD/entidade externa") { throw "Diagnóstico XXE ausente:`n$blocked" }
        Write-Output $output.TrimEnd()
        Write-Output "xxe-bloqueado"
    }
    finally { Pop-Location }
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
