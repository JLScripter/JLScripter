[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$OutputPath
)
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}
if ([string]::IsNullOrWhiteSpace($OutputPath)) {
    $OutputPath = Join-Path $ProjectRoot 'dist\SBOM.cdx.json'
}

$root = (Resolve-Path -LiteralPath $ProjectRoot).Path
$version = Get-Content (Join-Path $root 'installer\version.json') -Raw | ConvertFrom-Json
$components = [System.Collections.Generic.List[object]]::new()
foreach ($item in @(
    @{ Name='sqlite'; Version='3.53.4'; License='blessing/public-domain'; Path='third_party\sqlite\sqlite-amalgamation-3530400\sqlite3.c' },
    @{ Name='stb'; Version='vendored'; License='MIT OR Unlicense'; Path='third_party\stb\stb_image.h' }
)) {
    $path = Join-Path $root $item.Path
    $components.Add([ordered]@{ type='library'; name=$item.Name; version=$item.Version; licenses=@(@{license=@{name=$item.License}}); hashes=@(@{alg='SHA-256';content=(Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant()}); properties=@(@{name='jlscript:source';value=$item.Path}) })
}
$build = Join-Path $root 'build'
if (Test-Path $build) {
    Get-ChildItem $build -Filter '*.dll' -File | Sort-Object Name | ForEach-Object {
        $fv = $_.VersionInfo.FileVersion
        $components.Add([ordered]@{ type='library'; name=$_.Name; version=($(if($fv){$fv}else{'unknown'})); hashes=@(@{alg='SHA-256';content=(Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}); properties=@(@{name='jlscript:distribution';value='windows-x64'}) })
    }
}

# package-lock.json is the installed dependency graph, so include every locked
# production, development, optional and peer package instead of documenting
# only the direct dependencies declared in package.json.
$lockFiles = @(Get-ChildItem $root -Filter 'package-lock.json' -File -Recurse | Where-Object {
    $_.FullName -notmatch '[\\/]node_modules[\\/]'
} | Sort-Object FullName)
if ($lockFiles.Count) {
    $reader = Join-Path $root 'scripts\sbom\read-package-locks.mjs'
    $npmJson = & node $reader @($lockFiles.FullName)
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao ler package-lock.json para o SBOM.' }
    # Do not wrap this result with @(...): Windows PowerShell 5.1 otherwise
    # nests the JSON array and the foreach sees it as one component.
    $npmPackages = ConvertFrom-Json -InputObject ($npmJson -join "`n")
    foreach ($package in $npmPackages) {
        $relativeLock = $package.lockFile.Substring($root.Length).TrimStart('\','/')
        $properties = @(
            @{name='jlscript:ecosystem';value='npm'},
            @{name='jlscript:lockfile';value=$relativeLock},
            @{name='jlscript:development';value=([bool]$package.development).ToString().ToLowerInvariant()},
            @{name='jlscript:optional';value=([bool]$package.optional).ToString().ToLowerInvariant()}
        )
        if (-not [string]::IsNullOrWhiteSpace([string]$package.resolved)) {
            $properties += @{name='jlscript:resolved';value=[string]$package.resolved}
        }
        $components.Add([ordered]@{
            type='library'
            group='npm'
            name=[string]$package.name
            version=[string]$package.version
            properties=$properties
        })
    }
}
$sbom = [ordered]@{
    bomFormat='CycloneDX'; specVersion='1.5'; serialNumber="urn:uuid:$([guid]::NewGuid())"; version=1
    metadata=[ordered]@{ timestamp=(Get-Date).ToUniversalTime().ToString('o'); component=[ordered]@{type='application';name='JLScript';version=[string]$version.version} }
    components=$components
}
$parent = Split-Path -Parent $OutputPath
New-Item -ItemType Directory -Path $parent -Force | Out-Null
($sbom | ConvertTo-Json -Depth 12) + "`n" | Set-Content -LiteralPath $OutputPath -Encoding utf8
Write-Host "[ok] CycloneDX SBOM: $OutputPath ($($components.Count) componentes)"
