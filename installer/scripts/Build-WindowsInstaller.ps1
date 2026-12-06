[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$BuildDirectory,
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
if ([string]::IsNullOrWhiteSpace($BuildDirectory)) {
    $BuildDirectory = Join-Path $projectRoot 'build'
} elseif (-not [IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory = Join-Path $projectRoot $BuildDirectory
}
if (-not (Test-Path -LiteralPath $BuildDirectory -PathType Container)) {
    throw "Diretorio de compilacao nao encontrado: $BuildDirectory"
}
$BuildDirectory = (Resolve-Path -LiteralPath $BuildDirectory).Path
$buildExecutable = Join-Path $BuildDirectory 'jls.exe'

if (-not (Test-Path -LiteralPath $buildExecutable)) {
    throw "Executavel da CLI nao encontrado: $buildExecutable. Compile o runtime antes do instalador."
}
$versionMetadata = Get-Content -LiteralPath (Join-Path $installerRoot 'version.json') -Raw | ConvertFrom-Json
$runtimeVersion = & $buildExecutable --version
if ($LASTEXITCODE -ne 0 -or ($runtimeVersion -join "`n").Trim() -ne "JLScript $($versionMetadata.version)") {
    throw 'O runtime compilado diverge de installer/version.json. Recompile antes de empacotar.'
}
$runtimeDlls = Get-Content -LiteralPath (Join-Path $installerRoot 'windows/runtime-dlls.txt')
foreach ($runtimeDll in $runtimeDlls) {
    $runtimePath = Join-Path $BuildDirectory $runtimeDll
    if (-not (Test-Path -LiteralPath $runtimePath)) {
        throw "Dependencia nativa ausente em ${BuildDirectory}: $runtimeDll"
    }
}

# Packaging nunca altera a versao/build depois que o binario foi compilado.
& (Join-Path $PSScriptRoot 'Sync-ReleaseMetadata.ps1') -InstallerRoot $installerRoot -PrepareOnly

if ($RequireSignature -and -not $CertificateThumbprint) { throw 'Certificado obrigatorio para release oficial.' }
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
    & $IsccPath "/DJlsBuildDir=$BuildDirectory" (Join-Path $installerRoot 'installer.iss')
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
$setup = Join-Path $installerRoot "output\JLScript-$($versionMetadata.version)-windows-x64-setup.exe"
if ($CertificateThumbprint -or $RequireSignature) {
    foreach ($signedFile in @($buildExecutable, $setup)) {
        $signature = Get-AuthenticodeSignature -LiteralPath $signedFile
        if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Thumbprint -ne ($CertificateThumbprint -replace '\s','')) {
            throw "Assinatura invalida ou certificado divergente: $signedFile"
        }
    }
}
& (Join-Path $PSScriptRoot 'Sync-ReleaseMetadata.ps1') -InstallerRoot $installerRoot -RequireWindowsInstaller
Write-Host '[ok] Instalador Windows, manifesto e checksums gerados com sucesso.'
