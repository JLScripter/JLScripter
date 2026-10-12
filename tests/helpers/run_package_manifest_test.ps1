param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$WorkDir
)

$root = [System.IO.Path]::GetFullPath($WorkDir)
$project = [System.IO.Path]::GetFullPath((Join-Path $root "CleanupPackage"))
if (-not $project.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Diretório de teste fora da pasta permitida."
}

New-Item -ItemType Directory -Path $root -Force | Out-Null
if (Test-Path -LiteralPath $project) {
    Remove-Item -LiteralPath $project -Recurse -Force
}

Push-Location $root
try {
    & $Jls new pacote CleanupPackage | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "jls new pacote falhou." }
    if (-not (Test-Path -LiteralPath (Join-Path $project "jls.json"))) {
        throw "jls.json não foi criado."
    }
    $source = Get-Content -LiteralPath (Join-Path $project "cleanuppackage.jls") -Raw
    if ($source -match "info\s*\{|class\s+Pack") {
        throw "O pacote novo ainda contém a DSL removida."
    }
    & $Jls CleanupPackage update | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Atualização do pacote falhou." }
    $metadata = Get-Content -LiteralPath (Join-Path $project "pacote.json") -Raw | ConvertFrom-Json
    if ($metadata.nome -ne "CleanupPackage") { throw "Nome incorreto no pacote.json." }
}
finally {
    Pop-Location
}
