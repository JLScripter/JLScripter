[CmdletBinding()]
param([string]$ProjectRoot, [string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
if (-not $ProjectRoot) { $ProjectRoot = Split-Path -Parent $PSScriptRoot }
$root = (Resolve-Path -LiteralPath $ProjectRoot).Path
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $root 'installer/output' }
$python = Get-Command python -ErrorAction Stop
& $python.Source (Join-Path $root 'scripts/package_runtime.py') --binary (Join-Path $root 'build/jls.exe') --output $OutputDirectory --platform windows-x64
if ($LASTEXITCODE -ne 0) { throw 'Falha no empacotamento e verificacao do runtime.' }
