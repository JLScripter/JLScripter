[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}
$root = (Resolve-Path $ProjectRoot).Path
$version = Get-Content (Join-Path $root 'installer\version.json') -Raw | ConvertFrom-Json
$runtime = Join-Path $root 'build\jls.exe'
if (-not (Test-Path -LiteralPath $runtime)) { throw "Runtime compilado ausente: $runtime" }
$runtimeVersion = & $runtime --version
if ($LASTEXITCODE -ne 0 -or ($runtimeVersion -join "`n").Trim() -ne "JLScript $($version.version)") {
    throw 'Runtime do pacote portatil diverge de installer/version.json. Recompile antes de empacotar.'
}
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $root 'installer\output' }
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$stage = Join-Path $tempRoot ('jls-portable-' + [guid]::NewGuid().ToString('N'))
if (-not ([IO.Path]::GetFullPath($stage)).StartsWith($tempRoot, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Diretorio temporario do pacote saiu da raiz temporaria permitida.'
}
try {
    foreach ($dir in @('bin','lib','tools\JLS_AI','docs','licenses')) { New-Item (Join-Path $stage $dir) -ItemType Directory -Force | Out-Null }
    Copy-Item (Join-Path $root 'build\jls.exe') (Join-Path $stage 'bin')
    Copy-Item (Join-Path $root 'build\*.dll') (Join-Path $stage 'bin')
    Copy-Item (Join-Path $root 'libs\*') (Join-Path $stage 'lib') -Recurse
    Copy-Item (Join-Path $root 'JLS_AI\*') (Join-Path $stage 'tools\JLS_AI') -Recurse -Exclude '*.pyc','.pytest_cache','__pycache__','tests'
    Copy-Item (Join-Path $root 'README.md') (Join-Path $stage 'docs')
    Copy-Item (Join-Path $root 'LICENSE') (Join-Path $stage 'licenses')
    Copy-Item (Join-Path $root 'installer\version.json') (Join-Path $stage 'VERSION.json')
    New-Item $OutputDirectory -ItemType Directory -Force | Out-Null
    $zip = Join-Path $OutputDirectory "JLScript-$($version.version)-windows-x64.zip"
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal
    Write-Host "[ok] Pacote portatil: $zip"
} finally { Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue }
