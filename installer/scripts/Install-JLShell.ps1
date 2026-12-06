[CmdletBinding()]
param(
    [ValidateSet('Install', 'Uninstall')][string]$Action = 'Install',
    [string]$InstallDirectory = (Join-Path $env:LOCALAPPDATA 'Programs\JLShell'),
    [switch]$AddToPath
)

$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($InstallDirectory)
if ($root -eq [IO.Path]::GetPathRoot($root)) { throw 'Escolha um diretorio especifico para o JLShell.' }
$bin = Join-Path $root 'bin'
$exe = Join-Path $bin 'jlshell.exe'
$state = Join-Path $root 'jlshell-install.json'
foreach ($item in @($root, $bin, $exe, $state)) {
    $entry = Get-Item -LiteralPath $item -Force -ErrorAction SilentlyContinue
    if ($entry -and ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw ('Caminho redirecionado: ' + $item)
    }
}
$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
$directories = @($userPath -split ';' | Where-Object { $_ })
$stateData = $null
if (Test-Path -LiteralPath $state -PathType Leaf) {
    $stateData = Get-Content -LiteralPath $state -Raw | ConvertFrom-Json
    if ($stateData.product -ne 'JLShell' -or $stateData.path -ne $bin -or $stateData.sha256 -notmatch '^[a-fA-F0-9]{64}$') {
        throw 'Registro de instalacao invalido.'
    }
}
if (Test-Path -LiteralPath $exe) {
    if (!$stateData -or (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ne $stateData.sha256) {
        throw 'O executavel existente nao corresponde a esta instalacao.'
    }
}

if ($Action -eq 'Uninstall') {
    if (!$stateData) { throw 'Instalacao do JLShell nao identificada.' }
    if (Test-Path -LiteralPath $exe) { Remove-Item -LiteralPath $exe }
    if ($stateData.pathAdded) {
        $kept = $directories | Where-Object { $_.TrimEnd('\') -ne $bin.TrimEnd('\') }
        [Environment]::SetEnvironmentVariable('Path', ($kept -join ';'), 'User')
    }
    Remove-Item -LiteralPath $state
    Write-Output 'JLShell removido. Historico e perfis do usuario foram preservados.'
    return
}

$source = Join-Path $PSScriptRoot 'jlshell.exe'
$expected = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'jlshell.sha256') -Raw).Trim()
if ($expected -notmatch '^[a-fA-F0-9]{64}$' -or (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $expected) {
    throw 'A soma SHA-256 do executavel nao confere.'
}

$null = New-Item -ItemType Directory -Path $bin -Force
$stage = Join-Path $bin ([guid]::NewGuid().ToString('N') + '.stage.exe')
$backup = Join-Path $bin ([guid]::NewGuid().ToString('N') + '.backup.exe')
$rollback = Join-Path $bin ([guid]::NewGuid().ToString('N') + '.rollback.exe')
$stateStage = Join-Path $root ([guid]::NewGuid().ToString('N') + '.stage.json')
$stateBackup = Join-Path $root ([guid]::NewGuid().ToString('N') + '.backup.json')
$installed = $false
$pathChanged = $false
$preserveBackup = $false
$add = $AddToPath -and !($directories | Where-Object { $_.TrimEnd('\') -eq $bin.TrimEnd('\') })
try {
    Copy-Item -LiteralPath $source -Destination $stage
    if ((Get-FileHash -LiteralPath $stage -Algorithm SHA256).Hash -ne $expected) { throw 'Falha ao copiar o executavel.' }
    if (Test-Path -LiteralPath $exe) {
        [IO.File]::Replace($stage, $exe, $backup)
    } else {
        [IO.File]::Move($stage, $exe)
    }
    $installed = $true
    if ($add) {
        [Environment]::SetEnvironmentVariable('Path', (($directories + $bin) -join ';'), 'User')
        $pathChanged = $true
    }
    @{
        product = 'JLShell'
        path = $bin
        sha256 = $expected
        pathAdded = [bool]($add -or $stateData.pathAdded)
    } | ConvertTo-Json -Compress | Set-Content -LiteralPath $stateStage -Encoding UTF8
    if (Test-Path -LiteralPath $state) { [IO.File]::Replace($stateStage, $state, $stateBackup) }
    else { [IO.File]::Move($stateStage, $state) }
} catch {
    if ($pathChanged) { [Environment]::SetEnvironmentVariable('Path', $userPath, 'User') }
    if ($installed) {
        if (Test-Path -LiteralPath $backup) {
            $preserveBackup = $true
            [IO.File]::Replace($backup, $exe, $rollback)
            $preserveBackup = $false
        }
        else { Remove-Item -LiteralPath $exe }
    }
    throw
} finally {
    foreach ($temporary in @($stage, $rollback, $stateStage, $stateBackup)) {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
    }
    if (!$preserveBackup -and (Test-Path -LiteralPath $backup)) { Remove-Item -LiteralPath $backup }
}
Write-Output ('JLShell instalado em ' + $exe)

