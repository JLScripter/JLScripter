[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$ArtifactDirectory,
    [switch]$RequireSignature
)
$ErrorActionPreference = 'Stop'

function Read-ReleaseJson {
    param([Parameter(Mandatory)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Metadados ausentes: $Path"
    }
    try {
        Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json -ErrorAction Stop
    } catch {
        throw "JSON de release invalido em ${Path}: $($_.Exception.Message)"
    }
}

function Assert-ReleaseMetadata {
    param([Parameter(Mandatory)]$Document, [Parameter(Mandatory)][string]$Label)
    foreach ($field in @('version', 'releaseTag', 'build')) {
        if ($null -eq $Document.$field) { throw "Campo $field ausente em $Label." }
        if ([string]$Document.$field -cne [string]$metadata.$field) {
            throw "Metadados divergentes em ${Label}: $field=$($Document.$field); esperado $($metadata.$field)."
        }
    }
}

function Resolve-ReleaseAsset {
    param([Parameter(Mandatory)][string]$Name)
    # Only filenames are accepted from manifests: no URLs, drive letters,
    # rooted paths, alternate streams or traversal into another directory.
    if ($Name -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]*$') {
        throw "Nome de artefato inseguro no manifesto: $Name"
    }
    if ($Name -like 'JLScript-*-windows-x64-setup.exe' -and $Name -cne "JLScript-$($metadata.version)-windows-x64-setup.exe") {
        throw "Nome de instalador diverge da versao central: $Name"
    }
    if ($Name -like 'JLScript-*-windows-x64.zip' -and $Name -cne "JLScript-$($metadata.version)-windows-x64.zip") {
        throw "Nome de ZIP portatil diverge da versao central: $Name"
    }
    $path = [IO.Path]::GetFullPath((Join-Path $artifactRoot $Name))
    $allowedRoot = $artifactRoot.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    if (-not $path.StartsWith($allowedRoot, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Artefato fora do diretorio permitido: $Name"
    }
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Artefato indexado ausente: $Name"
    }
    $item = Get-Item -LiteralPath $path
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "Artefato de release nao pode ser um link/reparse point: $Name"
    }
    $path
}

function Read-ReleaseChecksums {
    param([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][int]$HashLength)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Arquivo de checksums ausente: $Path"
    }
    $entries = @{}
    foreach ($line in Get-Content -LiteralPath $Path) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        if ($line -notmatch "^([a-fA-F0-9]{$HashLength})[ `t]{2}([A-Za-z0-9][A-Za-z0-9._-]*)$") {
            throw "Linha de checksum invalida em ${Path}: $line"
        }
        $hash = $Matches[1].ToLowerInvariant()
        $name = $Matches[2]
        if ($entries.ContainsKey($name)) { throw "Checksum duplicado em ${Path}: $name" }
        $entries[$name] = $hash
    }
    $entries
}

function Add-IndexedAsset {
    param([Parameter(Mandatory)]$Entry, [Parameter(Mandatory)][string]$Label, [switch]$PlatformEntry)
    $name = if ($PlatformEntry) { [string]$Entry.installer } else { [string]$Entry.name }
    $bytes = if ($PlatformEntry) { $Entry.size } else { $Entry.bytes }
    $path = Resolve-ReleaseAsset -Name $name
    foreach ($algorithm in @('sha256', 'sha512')) {
        $length = if ($algorithm -eq 'sha256') { 64 } else { 128 }
        if ([string]$Entry.$algorithm -notmatch "^[a-fA-F0-9]{$length}$") {
            throw "Hash $algorithm invalido para $name em $Label."
        }
    }
    if ($null -eq $bytes -or [string]$bytes -notmatch '^\d+$' -or [long]$bytes -ne (Get-Item -LiteralPath $path).Length) {
        throw "Tamanho divergente para $name em $Label."
    }
    if ($PlatformEntry) {
        foreach ($field in @('version', 'build')) {
            if ([string]$Entry.$field -cne [string]$metadata.$field) {
                throw "Metadados de plataforma divergentes para ${name}: $field."
            }
        }
        $expectedUrl = "https://github.com/$($metadata.repository)/releases/download/$($metadata.releaseTag)/$name"
        if ([string]$Entry.url -cne $expectedUrl) { throw "URL de release divergente para $name em $Label." }
    }
    $record = [pscustomobject]@{
        Name = $name; Path = $path; Bytes = [long]$bytes
        Sha256 = ([string]$Entry.sha256).ToLowerInvariant()
        Sha512 = ([string]$Entry.sha512).ToLowerInvariant()
    }
    if ($indexedAssets.ContainsKey($name)) {
        $previous = $indexedAssets[$name]
        if ($previous.Sha256 -cne $record.Sha256 -or $previous.Sha512 -cne $record.Sha512 -or $previous.Bytes -ne $record.Bytes) {
            throw "Manifestos discordam dos hashes/tamanho de $name em $Label."
        }
    } else {
        $indexedAssets[$name] = $record
    }
}

function Assert-PeVersion {
    param([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][string]$Label)
    $info = (Get-Item -LiteralPath $Path).VersionInfo
    # Inno Setup pads its fixed-size version resource strings with spaces.
    # Normalize that padding, then compare the complete version (not a prefix).
    $productVersion = ([string]$info.ProductVersion).Trim()
    $fileVersion = ([string]$info.FileVersion).Trim()
    if ($productVersion -cne [string]$metadata.version) {
        throw "Versao PE de produto divergente em ${Label}: '$($info.ProductVersion)'; esperado '$($metadata.version)'."
    }
    $expectedFileVersion = "$($metadata.version).$($metadata.build)"
    if ($fileVersion -cne $expectedFileVersion) {
        throw "Versao PE de arquivo divergente em ${Label}: '$($info.FileVersion)'; esperado '$expectedFileVersion'."
    }
}

function Assert-PortableVersion {
    param([Parameter(Mandatory)][string]$Path)
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $versionEntries = @($archive.Entries | Where-Object { $_.FullName.Replace('\', '/') -ceq 'VERSION.json' })
        if ($versionEntries.Count -ne 1 -or $versionEntries[0].Length -gt 131072) {
            throw 'O ZIP portatil deve ter exatamente um VERSION.json na raiz (maximo 128 KiB).'
        }
        $reader = [IO.StreamReader]::new($versionEntries[0].Open(), [Text.Encoding]::UTF8, $true)
        try {
            $portableMetadata = $reader.ReadToEnd() | ConvertFrom-Json -ErrorAction Stop
        } finally { $reader.Dispose() }
        Assert-ReleaseMetadata -Document $portableMetadata -Label 'VERSION.json do ZIP portatil'

        # Reading the entry never extracts or executes an untrusted archive.
        # Matching it against the tested build prevents a stale runtime from
        # being relabeled just by replacing VERSION.json.
        $runtimeEntries = @($archive.Entries | Where-Object { $_.FullName.Replace('\', '/') -ceq 'bin/jls.exe' })
        if ($runtimeEntries.Count -ne 1) { throw 'O ZIP portatil deve ter exatamente um bin/jls.exe.' }
        if ($runtimeEntries[0].Length -ne (Get-Item -LiteralPath $runtime).Length) {
            throw 'O tamanho do jls.exe no ZIP portatil difere do build verificado.'
        }
        $stream = $runtimeEntries[0].Open()
        $sha = [Security.Cryptography.SHA256]::Create()
        try {
            $portableRuntimeHash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
        } finally { $sha.Dispose(); $stream.Dispose() }
        if ($portableRuntimeHash -cne $runtimeHash) { throw 'O jls.exe do ZIP portatil difere do build verificado.' }
    } finally { $archive.Dispose() }
}

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}
$root = (Resolve-Path -LiteralPath $ProjectRoot).Path
$metadata = Read-ReleaseJson -Path (Join-Path $root 'installer\version.json')
if ([string]$metadata.version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
    throw "Versao stable invalida: $($metadata.version)"
}
if ([string]$metadata.build -notmatch '^\d+$' -or [long]$metadata.build -gt 65535) {
    throw "Build invalido; esperado inteiro 0..65535: $($metadata.build)"
}
if ([string]$metadata.releaseTag -cne "v$($metadata.version)") { throw 'releaseTag diverge da versao central.' }
if (-not $ArtifactDirectory) { $ArtifactDirectory = Join-Path $root 'installer\output' }
$artifactRoot = (Resolve-Path -LiteralPath $ArtifactDirectory).Path
$installerName = "JLScript-$($metadata.version)-windows-x64-setup.exe"
$installer = Resolve-ReleaseAsset -Name $installerName
$sums256 = Read-ReleaseChecksums -Path (Join-Path $artifactRoot 'SHA256SUMS.txt') -HashLength 64
$sums512 = Read-ReleaseChecksums -Path (Join-Path $artifactRoot 'SHA512SUMS.txt') -HashLength 128
$indexedAssets = @{}

$manifestPaths = @(
    (Join-Path $root 'installer\release-assets.json'),
    (Join-Path $root 'installer\manifest\manifest.json'),
    (Join-Path $artifactRoot 'manifest.json'),
    (Join-Path $artifactRoot 'release-assets.json')
) | Select-Object -Unique
foreach ($manifestPath in $manifestPaths) {
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { continue }
    $manifest = Read-ReleaseJson -Path $manifestPath
    Assert-ReleaseMetadata -Document $manifest -Label $manifestPath
    foreach ($asset in @($manifest.assets)) {
        if ($null -ne $asset) { Add-IndexedAsset -Entry $asset -Label $manifestPath }
    }
    foreach ($platform in @($manifest.platforms)) {
        if ($null -ne $platform) { Add-IndexedAsset -Entry $platform -Label $manifestPath -PlatformEntry }
    }
}

# The installer remains mandatory even when manifests are not available.
if (-not $indexedAssets.ContainsKey($installerName)) {
    $indexedAssets[$installerName] = [pscustomobject]@{
        Name = $installerName; Path = $installer; Bytes = (Get-Item -LiteralPath $installer).Length
        Sha256 = $sums256[$installerName]; Sha512 = $sums512[$installerName]
    }
}
foreach ($asset in $indexedAssets.Values | Sort-Object Name) {
    foreach ($algorithm in @('SHA256', 'SHA512')) {
        $sums = if ($algorithm -eq 'SHA256') { $sums256 } else { $sums512 }
        $expected = if ($algorithm -eq 'SHA256') { $asset.Sha256 } else { $asset.Sha512 }
        if (-not $sums.ContainsKey($asset.Name)) { throw "Hash $algorithm de $($asset.Name) ausente nos checksums." }
        if ($expected -cne $sums[$asset.Name]) { throw "Hash $algorithm do manifesto diverge dos checksums para $($asset.Name)." }
        $actual = (Get-FileHash -LiteralPath $asset.Path -Algorithm $algorithm).Hash.ToLowerInvariant()
        if ($actual -cne $expected) { throw "Hash $algorithm do artefato diverge: $($asset.Name)." }
    }
    Write-Host "[ok] integridade SHA-256/SHA-512: $($asset.Name)"
}

$runtime = Join-Path $root 'build\jls.exe'
if (-not (Test-Path -LiteralPath $runtime -PathType Leaf)) { throw "Build jls.exe ausente: $runtime" }
Assert-PeVersion -Path $runtime -Label 'build/jls.exe'
Assert-PeVersion -Path $installer -Label $installerName
$runtimeHash = (Get-FileHash -LiteralPath $runtime -Algorithm SHA256).Hash.ToLowerInvariant()
$runtimeOutput = @(& $runtime --version 2>&1)
if ($LASTEXITCODE -ne 0 -or ($runtimeOutput -join "`n").Trim() -cne "JLScript $($metadata.version)") {
    throw "jls --version diverge da versao central: $($runtimeOutput -join ' | ')"
}

foreach ($asset in $indexedAssets.Values) {
    if ($asset.Name -ceq "JLScript-$($metadata.version)-windows-x64.zip") {
        Assert-PortableVersion -Path $asset.Path
        Write-Host '[ok] ZIP: VERSION.json e jls.exe correspondem ao build.'
    }
    if ($asset.Name -ceq 'SBOM.cdx.json') {
        $sbom = Read-ReleaseJson -Path $asset.Path
        if ([string]$sbom.bomFormat -cne 'CycloneDX' -or [string]$sbom.metadata.component.name -cne 'JLScript') {
            throw 'SBOM deve ser CycloneDX e identificar o componente JLScript.'
        }
        if ([string]$sbom.metadata.component.version -cne [string]$metadata.version) {
            throw "SBOM descreve outra versao: $($sbom.metadata.component.version)."
        }
        Write-Host '[ok] SBOM: versao do componente JLScript conferida.'
    }
}

$signature = Get-AuthenticodeSignature $installer
$runtimeSignature = Get-AuthenticodeSignature $runtime
if ($RequireSignature) {
    if ($signature.Status -ne 'Valid') { throw "Authenticode obrigatorio no instalador: $($signature.Status)" }
    if ($runtimeSignature.Status -ne 'Valid') { throw "Authenticode obrigatorio no runtime: $($runtimeSignature.Status)" }
}
Write-Host "[ok] nome: $installerName"
Write-Host "[ok] Authenticode instalador/runtime: $($signature.Status)/$($runtimeSignature.Status)"
Write-Host "[ok] versao: $($metadata.version) (build $($metadata.build))"
Write-Host '[pendente] A verificacao de artefatos nao substitui instalacao/desinstalacao em Windows limpo.'
