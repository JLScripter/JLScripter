[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$ArtifactDirectory,
    [switch]$RequireSignature
)
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}
$root = (Resolve-Path -LiteralPath $ProjectRoot).Path
$metadata = Get-Content (Join-Path $root 'installer\version.json') -Raw | ConvertFrom-Json
if (-not $ArtifactDirectory) { $ArtifactDirectory = Join-Path $root 'installer\output' }
$installerName = "JLScript-$($metadata.version)-windows-x64-setup.exe"
$installer = Join-Path $ArtifactDirectory $installerName
if (-not (Test-Path $installer)) { throw "Artefato esperado ausente: $installerName" }
$sumFile = Join-Path $ArtifactDirectory 'SHA256SUMS.txt'
if (-not (Test-Path $sumFile)) { throw 'SHA256SUMS.txt ausente.' }
$expectedLine = Get-Content $sumFile | Where-Object { $_ -match "  $([regex]::Escape($installerName))$" } | Select-Object -First 1
if (-not $expectedLine) { throw "Hash de $installerName ausente." }
$expected = ($expectedLine -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash $installer -Algorithm SHA256).Hash.ToLowerInvariant()
if ($actual -ne $expected) { throw 'SHA-256 do instalador diverge.' }
$fileVersion = (Get-Item $installer).VersionInfo.ProductVersion
if ($fileVersion -and -not $fileVersion.StartsWith([string]$metadata.version)) { throw "Versao PE divergente: $fileVersion" }
$signature = Get-AuthenticodeSignature $installer
if ($RequireSignature -and $signature.Status -ne 'Valid') { throw "Authenticode obrigatorio: $($signature.Status)" }
Write-Host "[ok] nome: $installerName"
Write-Host "[ok] SHA-256: $actual"
Write-Host "[ok] Authenticode: $($signature.Status)"
Write-Host "[ok] versao: $($metadata.version)"
