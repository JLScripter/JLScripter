param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$database = Join-Path ([System.IO.Path]::GetFullPath($ProjectRoot)) "tests/build/database-module-test.db"
if (Test-Path -LiteralPath $database) { Remove-Item -LiteralPath $database -Force }
try {
    Push-Location $ProjectRoot
    try {
        $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "#database falhou:`n$output" }
        if ($output -notmatch "Lucas" -or $output -notmatch "21") { throw "Resultado SQLite incorreto:`n$output" }
        Write-Output $output.TrimEnd()
    }
    finally { Pop-Location }
}
finally {
    if (Test-Path -LiteralPath $database) { Remove-Item -LiteralPath $database -Force }
}
