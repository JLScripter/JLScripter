[CmdletBinding()]
param(
    [string]$InstallerRoot
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($InstallerRoot)) {
    $InstallerRoot = Split-Path -Parent $PSScriptRoot
}
$outputDir = Join-Path $InstallerRoot 'output'
if (-not (Test-Path -LiteralPath $outputDir)) { return }

$version = Get-Content (Join-Path $InstallerRoot 'version.json') -Raw | ConvertFrom-Json
$keep = @(
    "$($version.windows.assetPrefix)-$($version.version)-windows-x64-setup.exe",
    "$($version.windows.assetPrefix)-$($version.version)-windows-x64.zip",
    'SBOM.cdx.json',
    'release-assets.json',
    'SHA256SUMS.txt',
    'SHA512SUMS.txt'
)

Get-ChildItem -LiteralPath $outputDir -File | Where-Object {
    $keep -notcontains $_.Name
} | Remove-Item -Force

Write-Host '[ok] Artefatos antigos removidos de installer/output.'
