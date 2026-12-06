[CmdletBinding()]
param(
    [string]$Repository = 'JLScripter/JLScripter',
    [string]$Version = 'latest',
    [string]$InstallDirectory,
    [string]$ArchivePath,
    [string]$ChecksumPath,
    [switch]$NoPath
)
$ErrorActionPreference = 'Stop'
$python = $null
$pythonPrefix = @()
foreach ($candidate in @('python', 'python3', 'py')) {
    $command = Get-Command $candidate -ErrorAction SilentlyContinue
    if (-not $command) { continue }
    if ($command.Source -like '*\WindowsApps\*') { continue }
    $prefix = @()
    if ($candidate -eq 'py') { $prefix = @('-3') }
    & $command.Source @prefix -c 'import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)' 2>$null
    if ($LASTEXITCODE -eq 0) { $python = $command.Source; $pythonPrefix = $prefix; break }
}
if (-not $python) { throw 'Python 3.10+ nao encontrado. Instale Python ou use o instalador .exe das Releases privadas.' }
$helper = Join-Path $PSScriptRoot 'install_runtime.py'
$temporary = $null
try {
    if (-not (Test-Path -LiteralPath $helper)) {
        if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'Instale GitHub CLI e execute gh auth login para acessar as Releases privadas.' }
        $temporary = Join-Path ([IO.Path]::GetTempPath()) ('jls-bootstrap-' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $temporary | Out-Null
        $download = @('release','download','--repo',$Repository,'--dir',$temporary,'--pattern','install_runtime.py','--pattern','SHA256SUMS.txt')
        if ($Version -ne 'latest') { $download += ('v' + $Version.TrimStart('v')) }
        & gh @download
        if ($LASTEXITCODE -ne 0) { throw 'Falha ao baixar instalador privado. Confira login, permissao e assets da release.' }
        $helper = Join-Path $temporary 'install_runtime.py'
        $expected = @(Get-Content -LiteralPath (Join-Path $temporary 'SHA256SUMS.txt') | Where-Object { $_ -match '^([a-fA-F0-9]{64})\s+\*?install_runtime\.py$' } | ForEach-Object { ($_ -split '\s+')[0].ToLowerInvariant() })
        $hasher = [Security.Cryptography.SHA256]::Create()
        try { $actual = [BitConverter]::ToString($hasher.ComputeHash([IO.File]::ReadAllBytes($helper))).Replace('-', '').ToLowerInvariant() }
        finally { $hasher.Dispose() }
        if ($expected.Count -ne 1 -or $actual -ne $expected[0]) { throw 'SHA-256 do instalador privado invalido.' }
    }
    $arguments = @('--repository',$Repository,'--version',$Version)
    if ($InstallDirectory) { $arguments += @('--install-dir',$InstallDirectory) }
    if ($ArchivePath) { $arguments += @('--archive',$ArchivePath) }
    if ($ChecksumPath) { $arguments += @('--checksums',$ChecksumPath) }
    if ($NoPath) { $arguments += '--no-path' }
    & $python @pythonPrefix $helper @arguments
    if ($LASTEXITCODE -ne 0) { throw 'Instalacao nao concluida; veja a mensagem anterior.' }
    if (-not $NoPath) {
        $runtimeRoot = if ($InstallDirectory) { [IO.Path]::GetFullPath($InstallDirectory) } else { Join-Path $env:LOCALAPPDATA 'Programs\JLScript' }
        $runtimeBin = Join-Path $runtimeRoot 'bin'
        if ($runtimeBin -notin ($env:PATH -split ';')) { $env:PATH = $runtimeBin + ';' + $env:PATH }
    }
} finally {
    if ($temporary) {
        $resolvedTemporary = [IO.Path]::GetFullPath($temporary)
        $tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
        if ($resolvedTemporary.StartsWith($tempRoot,[StringComparison]::OrdinalIgnoreCase) -and ([IO.Path]::GetFileName($resolvedTemporary)).StartsWith('jls-bootstrap-')) {
            Remove-Item -LiteralPath $resolvedTemporary -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
