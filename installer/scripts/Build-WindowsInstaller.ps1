[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$IsccPath,
    [string]$CertificateThumbprint,
    [switch]$RequireSignature
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
}
$projectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$installerRoot = Join-Path $projectRoot 'installer'
$buildExecutable = Join-Path $projectRoot 'build\jls.exe'

if (-not (Test-Path -LiteralPath $buildExecutable)) {
    throw "Executavel da CLI nao encontrado: $buildExecutable. Execute o build CMake antes do instalador."
}
$versionMetadata = Get-Content -LiteralPath (Join-Path $installerRoot 'version.json') -Raw | ConvertFrom-Json
$runtimeVersion = & $buildExecutable --version
if ($LASTEXITCODE -ne 0 -or ($runtimeVersion -join "`n").Trim() -ne "JLScript $($versionMetadata.version)") {
    throw 'O runtime compilado diverge de installer/version.json. Recompile antes de empacotar.'
}
$runtimeDlls = @(
    'libgcc_s_seh-1.dll','libwinpthread-1.dll','libstdc++-6.dll','libarchive-13.dll',
    'libcrypto-3-x64.dll','libcurl-4.dll','libb2-1.dll','libbz2-1.dll','libexpat-1.dll',
    'libiconv-2.dll','liblz4.dll','liblzma-5.dll','zlib1.dll','libzstd.dll',
    'libbrotlidec.dll','libbrotlicommon.dll','libidn2-0.dll','libintl-8.dll',
    'libnghttp2-14.dll','libnghttp3-9.dll','libngtcp2-16.dll',
    'libngtcp2_crypto_ossl-0.dll','libpsl-5.dll','libssh2-1.dll','libssl-3-x64.dll','libunistring-5.dll'
)
foreach ($runtimeDll in $runtimeDlls) {
    $runtimePath = Join-Path $projectRoot ("build\{0}" -f $runtimeDll)
    if (-not (Test-Path -LiteralPath $runtimePath)) {
        throw "Dependencia nativa nao foi empacotada pelo CMake: $runtimeDll"
    }
}

# Packaging nunca altera a versao/build depois que o binario foi compilado.
& (Join-Path $PSScriptRoot 'Sync-ReleaseMetadata.ps1') -InstallerRoot $installerRoot

if ($CertificateThumbprint) {
    & (Join-Path $projectRoot 'scripts\Sign-WindowsRelease.ps1') -Path $buildExecutable -CertificateThumbprint $CertificateThumbprint
} elseif ($RequireSignature) {
    throw 'Release oficial exige -CertificateThumbprint; nenhum segredo/certificado e armazenado no repositorio.'
}

if ([string]::IsNullOrWhiteSpace($IsccPath)) {
    $candidates = @(
        "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 7\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe"
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_) }
    $IsccPath = $candidates | Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($IsccPath) -or -not (Test-Path -LiteralPath $IsccPath)) {
    throw 'ISCC.exe nao foi encontrado. Instale o Inno Setup 7 ou informe -IsccPath.'
}

Push-Location $projectRoot
try {
    & $IsccPath (Join-Path $installerRoot 'installer.iss')
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup terminou com codigo $LASTEXITCODE." }
}
finally {
    Pop-Location
}

if ($CertificateThumbprint) {
    $version = Get-Content (Join-Path $installerRoot 'version.json') -Raw | ConvertFrom-Json
    $setup = Join-Path $installerRoot "output\JLScript-$($version.version)-windows-x64-setup.exe"
    & (Join-Path $projectRoot 'scripts\Sign-WindowsRelease.ps1') -Path $setup -CertificateThumbprint $CertificateThumbprint
}
& (Join-Path $PSScriptRoot 'Sync-ReleaseMetadata.ps1') -InstallerRoot $installerRoot -RequireWindowsInstaller
Write-Host '[ok] Instalador Windows, manifesto e checksums gerados com sucesso.'
