[CmdletBinding()]
param([string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
if (-not $ProjectRoot) { $ProjectRoot = Split-Path -Parent $PSScriptRoot }
$vendor = Join-Path $ProjectRoot 'third_party/webview2'
$manifest = Get-Content -LiteralPath (Join-Path $vendor 'sdk-manifest.json') -Raw | ConvertFrom-Json
if (-not $manifest.url.StartsWith('https://api.nuget.org/')) { throw 'Origem do SDK nao permitida.' }
$package = Join-Path ([IO.Path]::GetTempPath()) ('jls-webview2-' + [guid]::NewGuid().ToString('N') + '.nupkg')
try {
    Invoke-WebRequest -Uri $manifest.url -OutFile $package
    if ((Get-FileHash -LiteralPath $package -Algorithm SHA512).Hash.ToLowerInvariant() -ne $manifest.sha512) { throw 'SHA-512 do SDK WebView2 invalido.' }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($package)
    try {
        foreach ($entry in $manifest.files.PSObject.Properties) {
            if ($entry.Name.Contains('..') -or -not $entry.Name.StartsWith('build/native/')) { throw 'Caminho do manifesto SDK invalido.' }
            $source = $archive.GetEntry($entry.Name)
            if (-not $source) { throw "SDK incompleto: $($entry.Name)" }
            $destination = Join-Path $vendor $entry.Name
            New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($source,$destination,$true)
            if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.Value) { throw 'Arquivo do SDK diverge do manifesto.' }
        }
    } finally { $archive.Dispose() }
    Write-Output 'SDK WebView2 oficial restaurado com hashes verificados.'
} finally { Remove-Item -LiteralPath $package -Force -ErrorAction SilentlyContinue }
