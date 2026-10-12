param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture
)

$run = (& $Jls --no-color run $Fixture -- ola --nome Lucas --porta 4567 --debug 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0) { throw "#cli falhou:`n$run" }
foreach ($expected in @("Lucas", "4568", "true")) {
    if ($run -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$run" }
}
$help = (& $Jls --no-color run $Fixture -- --help 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $help -notmatch "Uso: meuapp" -or $help -notmatch "--nome") { throw "Ajuda automática falhou:`n$help" }
$version = (& $Jls --no-color run $Fixture -- --version 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $version -notmatch "1.2.3") { throw "Versão automática falhou:`n$version" }
Write-Output $run.TrimEnd()
Write-Output $help.TrimEnd()
Write-Output $version.TrimEnd()
