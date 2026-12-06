[CmdletBinding()]
param(
    [string]$InstallerRoot,
    [string]$AssetDirectory,
    [switch]$RequireWindowsInstaller,
    [switch]$IncrementBuild,
    [switch]$PrepareOnly
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($InstallerRoot)) {
    $InstallerRoot = Split-Path -Parent $PSScriptRoot
}

function Get-HashValue {
    param([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][string]$Algorithm)
    # .NET also works when a parent process mixes PowerShell 7/5 module paths.
    $hasher = [Security.Cryptography.HashAlgorithm]::Create($Algorithm)
    $stream = [IO.File]::OpenRead([IO.Path]::GetFullPath($Path))
    try {
        [BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
    } finally {
        $stream.Dispose()
        $hasher.Dispose()
    }
}

function Read-VersionMetadata {
    param([Parameter(Mandatory)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Arquivo de versao nao encontrado: $Path"
    }
    $raw = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
    $name = if ($raw.name) { $raw.name } elseif ($raw.product) { $raw.product } else { 'JLScript' }
    foreach ($field in @('version', 'releaseTag', 'repository')) {
        if ([string]::IsNullOrWhiteSpace([string]$raw.$field)) {
            throw "Campo obrigatorio ausente em version.json: $field"
        }
    }
    if ([string]$raw.version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
        throw 'version.json exige uma versao estavel MAJOR.MINOR.PATCH.'
    }
    if ([string]$raw.repository -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') { throw 'Repositorio invalido.' }
    if ([string]$raw.releaseTag -ne "v$($raw.version)") {
        throw 'releaseTag diverge de version.json: deve ser v<version>.'
    }
    if ($null -ne $raw.build -and ([string]$raw.build -notmatch '^\d+$' -or [long]$raw.build -gt 65535)) {
        throw 'Build deve ser inteiro em 0..65535 para os recursos Windows.'
    }
    if (-not $raw.publisher) { $raw | Add-Member -NotePropertyName publisher -NotePropertyValue $name -Force }
    if (-not $raw.website) { $raw | Add-Member -NotePropertyName website -NotePropertyValue "https://github.com/$($raw.repository)" -Force }
    if (-not $raw.build) { $raw | Add-Member -NotePropertyName build -NotePropertyValue 1 -Force }
    if (-not $raw.channel) { $raw | Add-Member -NotePropertyName channel -NotePropertyValue 'stable' -Force }
    if (-not $raw.releaseDate) { $raw | Add-Member -NotePropertyName releaseDate -NotePropertyValue (Get-Date -Format 'yyyy-MM-dd') -Force }
    if (-not $raw.product) { $raw | Add-Member -NotePropertyName product -NotePropertyValue $name -Force }
    return [pscustomobject]@{
        Raw = $raw
        Name = $name
        Version = [string]$raw.version
        Build = [int]$raw.build
        Channel = [string]$raw.channel
        ReleaseDate = [string]$raw.releaseDate
        ReleaseTag = [string]$raw.releaseTag
        Publisher = [string]$raw.publisher
        Repository = [string]$raw.repository
        Website = [string]$raw.website
        AssetPrefix = [string]$raw.windows.assetPrefix
    }
}

function Write-VersionMetadata {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)]$Metadata
    )
    $payload = [ordered]@{
        name = $Metadata.Name
        product = $Metadata.Name
        version = $Metadata.Version
        build = $Metadata.Build
        channel = $Metadata.Channel
        releaseDate = $Metadata.ReleaseDate
        releaseTag = $Metadata.ReleaseTag
        publisher = $Metadata.Publisher
        repository = $Metadata.Repository
        website = $Metadata.Website
        documentation = $Metadata.Raw.documentation
        updateManifest = $Metadata.Raw.updateManifest
        windows = $Metadata.Raw.windows
    }
    if ($Metadata.Raw.platforms) { $payload.platforms = $Metadata.Raw.platforms }
    if ($Metadata.Raw.distribution) { $payload.distribution = $Metadata.Raw.distribution }
    ($payload | ConvertTo-Json -Depth 8) + "`n" | Set-Content -LiteralPath $Path -Encoding UTF8
}

function Update-VersionHistory {
    param(
        [Parameter(Mandatory)][string]$InstallerRoot,
        [Parameter(Mandatory)]$Metadata
    )
    $historyPath = Join-Path $InstallerRoot 'versions/history.json'
    if (-not (Test-Path -LiteralPath $historyPath)) {
        New-Item -ItemType Directory -Path (Split-Path -Parent $historyPath) -Force | Out-Null
        @{ entries = @() } | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $historyPath -Encoding UTF8
    }
    $history = Get-Content -LiteralPath $historyPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if (-not $history.entries) { $history | Add-Member -NotePropertyName entries -NotePropertyValue @() -Force }
    $existing = @($history.entries | Where-Object { $_.version -eq $Metadata.Version -and [int]$_.build -eq $Metadata.Build })
    if ($existing.Count -eq 0) {
        $history.entries = @($history.entries) + [pscustomobject]@{
            version = $Metadata.Version
            build = $Metadata.Build
            channel = $Metadata.Channel
            releaseDate = $Metadata.ReleaseDate
            releaseTag = $Metadata.ReleaseTag
            notes = "Release sincronizada automaticamente."
        }
        $history | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $historyPath -Encoding UTF8
    }
}

$installerRoot = (Resolve-Path -LiteralPath $InstallerRoot).Path
$versionFile = Join-Path $installerRoot 'version.json'
$metadata = Read-VersionMetadata -Path $versionFile

if ($IncrementBuild) {
    $metadata.Build += 1
    $metadata.Raw.build = $metadata.Build
    Write-VersionMetadata -Path $versionFile -Metadata $metadata
}

$windowsAssetName = "JLScript-$($metadata.Version)-windows-x64-setup.exe"
$includePath = Join-Path $installerRoot 'generated-version.iss'
$include = @"
; Arquivo gerado por scripts/Sync-ReleaseMetadata.ps1 a partir de version.json.
; Nao edite manualmente.
#define AppName "$($metadata.Name)"
#define AppVersion "$($metadata.Version)"
#define AppBuild "$($metadata.Build)"
#define AppPublisher "$($metadata.Publisher)"
#define AppURL "$($metadata.Website)"
#define AppExeName "jls.exe"
#define SetupOutputBase "JLScript-$($metadata.Version)-windows-x64-setup"
#define SetupAssetName "$windowsAssetName"
"@
Set-Content -LiteralPath $includePath -Value $include -Encoding UTF8

$runtimeList = Join-Path $installerRoot 'windows/runtime-dlls.txt'
if (Test-Path -LiteralPath $runtimeList -PathType Leaf) {
    $runtimeFiles = foreach ($dll in (Get-Content -LiteralPath $runtimeList)) {
        if ($dll -notmatch '^[A-Za-z0-9_+.-]+\.dll$') {
            throw "Nome invalido na lista de DLLs do runtime: $dll"
        }
        'Source: "{{#JlsBuildDir}}\{0}"; DestDir: "{{app}}\bin"; Flags: ignoreversion' -f $dll
    }
    if (-not $runtimeFiles) { throw 'Lista de DLLs do runtime vazia.' }
    $runtimeFiles += 'Source: "{#JlsBuildDir}\WebView2Loader.dll"; DestDir: "{app}\bin"; Flags: ignoreversion skipifsourcedoesntexist'
    Set-Content -LiteralPath (Join-Path $installerRoot 'generated-runtime-files.iss') -Value $runtimeFiles -Encoding UTF8
}

if ($PrepareOnly) { return }

if ([string]::IsNullOrWhiteSpace($AssetDirectory)) {
    $AssetDirectory = Join-Path $installerRoot 'output'
}
if (-not (Test-Path -LiteralPath $AssetDirectory)) {
    if ($RequireWindowsInstaller) { throw "Diretorio de artefatos nao encontrado: $AssetDirectory" }
    New-Item -ItemType Directory -Path $AssetDirectory -Force | Out-Null
}
$assetDirectory = (Resolve-Path -LiteralPath $AssetDirectory).Path

$allowedAssets = @(
    $windowsAssetName,
    "JLScript-$($metadata.Version)-windows-x64.zip",
    'SBOM.cdx.json',
    'jls-linux-x64.tar.gz',
    'jls-linux-arm64.tar.gz',
    'jls-macos-x64.tar.gz',
    'jls-macos-arm64.tar.gz',
    'jls-termux-arm64.tar.gz',
    'install_runtime.py',
    'install.sh',
    'install-termux.sh',
    'install-windows.ps1'
)
$files = Get-ChildItem -LiteralPath $assetDirectory -File | Where-Object {
    $allowedAssets -contains $_.Name
} | Sort-Object Name

$windowsInstaller = Join-Path $assetDirectory $windowsAssetName
if ($RequireWindowsInstaller -and -not (Test-Path -LiteralPath $windowsInstaller)) {
    throw "Instalador esperado nao foi gerado: $windowsInstaller"
}

$assetEntries = @()
foreach ($file in $files) {
    # A fixed filename is not proof that a metadata artifact belongs to the
    # current release. Never relabel an old SBOM by indexing its old hash.
    if ($file.Name -eq 'SBOM.cdx.json') {
        $sbom = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
        if ([string]$sbom.metadata.component.version -ne $metadata.Version) {
            Write-Warning "SBOM de outra versao ignorado: $($sbom.metadata.component.version). Gere um SBOM $($metadata.Version)."
            continue
        }
    }
    $assetEntries += [ordered]@{
        name = $file.Name
        bytes = $file.Length
        sha256 = Get-HashValue -Path $file.FullName -Algorithm SHA256
        sha512 = Get-HashValue -Path $file.FullName -Algorithm SHA512
    }
}

$releaseBase = "https://github.com/$($metadata.Repository)/releases/download/$($metadata.ReleaseTag)"
$platformManifest = @()
foreach ($entry in $assetEntries) {
    $platform = switch -Regex ($entry.name) {
        '^SBOM\.cdx\.json$' { 'metadata'; break }
        '^install(?:_runtime\.py|\.sh|-termux\.sh|-windows\.ps1)$' { 'installer-client'; break }
        '^JLScript-.+-windows-x64\.zip$' { 'windows-x64-portable'; break }
        '^JLScript-.+-windows-x64-setup' { 'windows-x64'; break }
        '^JLScript-Setup-win-arm64' { 'windows-arm64'; break }
        '^jls-linux-x64' { 'linux-x64'; break }
        '^jls-linux-arm64' { 'linux-arm64'; break }
        '^jls-macos-x64' { 'macos-x64'; break }
        '^jls-macos-arm64' { 'macos-arm64'; break }
        '^jls-termux-arm64' { 'termux-arm64'; break }
        default { 'unknown' }
    }
    if ($platform -eq 'installer-client') { continue }
    $platformManifest += [ordered]@{
        installer = $entry.name
        platform = $platform
        runtime = 'cpp'
        size = $entry.bytes
        sha256 = $entry.sha256
        sha512 = $entry.sha512
        url = "$releaseBase/$($entry.name)"
        minWindows = if ($platform -like 'windows-*') { '10' } else { $null }
        channel = $metadata.Channel
        version = $metadata.Version
        build = $metadata.Build
    }
}

$siteManifest = [ordered]@{
    product = $metadata.Name
    version = $metadata.Version
    build = $metadata.Build
    channel = $metadata.Channel
    releaseDate = $metadata.ReleaseDate
    releaseTag = $metadata.ReleaseTag
    repository = $metadata.Repository
    access = 'private'
    generatedAt = (Get-Date).ToUniversalTime().ToString('o')
    platforms = $platformManifest
}
$manifestDir = Join-Path $installerRoot 'manifest'
New-Item -ItemType Directory -Path $manifestDir -Force | Out-Null
$siteManifestPath = Join-Path $manifestDir 'manifest.json'
$siteManifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $siteManifestPath -Encoding UTF8

$legacyManifest = [ordered]@{
    product = $metadata.Name
    version = $metadata.Version
    build = $metadata.Build
    releaseTag = $metadata.ReleaseTag
    repository = $metadata.Repository
    generatedAt = (Get-Date).ToUniversalTime().ToString('o')
    assets = $assetEntries
}
$legacyManifestPath = Join-Path $assetDirectory 'manifest.json'
$legacyManifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $legacyManifestPath -Encoding UTF8

$checksumDir = Join-Path $installerRoot 'checksums'
New-Item -ItemType Directory -Path $checksumDir -Force | Out-Null
$sha256 = foreach ($asset in $assetEntries) { "$($asset.sha256)  $($asset.name)" }
$sha512 = foreach ($asset in $assetEntries) { "$($asset.sha512)  $($asset.name)" }
foreach ($pair in @(
    @{ Name = 'SHA256SUMS.txt'; Lines = $sha256 },
    @{ Name = 'SHA512SUMS.txt'; Lines = $sha512 }
)) {
    Set-Content -LiteralPath (Join-Path $checksumDir $pair.Name) -Value $pair.Lines -Encoding ascii
    Set-Content -LiteralPath (Join-Path $assetDirectory $pair.Name) -Value $pair.Lines -Encoding ascii
}

$releaseAssets = [ordered]@{
    product = $metadata.Name
    version = $metadata.Version
    build = $metadata.Build
    channel = $metadata.Channel
    releaseDate = $metadata.ReleaseDate
    releaseTag = $metadata.ReleaseTag
    repository = $metadata.Repository
    access = 'private'
    authenticodeRequired = $true
    manifest = 'manifest.json'
    assets = $assetEntries
    platforms = $platformManifest
}
$releaseAssetsPath = Join-Path $installerRoot 'release-assets.json'
$releaseAssets | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $releaseAssetsPath -Encoding UTF8

Update-VersionHistory -InstallerRoot $installerRoot -Metadata $metadata
Write-Host "[ok] Metadados sincronizados para $($metadata.Name) $($metadata.Version) (build $($metadata.Build))."
Write-Host "[ok] Artefatos indexados: $($assetEntries.Count)."
Write-Host "[ok] Manifesto do site: $siteManifestPath"
