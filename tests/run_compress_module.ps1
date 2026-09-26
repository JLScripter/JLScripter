param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$MaliciousFixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/compress-module"))
$safeOutput = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/compress-module-safe"))
$maliciousZip = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/compress-module-malicious.zip"))
$escapedFile = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/escape.txt"))
foreach ($path in @($temporary, $safeOutput, $maliciousZip, $escapedFile)) {
    if (-not $path.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Caminho temporário fora do projeto: $path"
    }
}

foreach ($path in @($temporary, $safeOutput, $maliciousZip, $escapedFile)) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
}

try {
    Push-Location $root
    try {
        $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "#compress falhou:`n$output" }
        foreach ($expected in @("2", "arquivo-a", "arquivo-b", "true")) {
            if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
        }

        Add-Type -AssemblyName System.IO.Compression
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $stream = [System.IO.File]::Open($maliciousZip, [System.IO.FileMode]::CreateNew)
        try {
            $archive = [System.IO.Compression.ZipArchive]::new($stream, [System.IO.Compression.ZipArchiveMode]::Create, $false)
            try {
                $entry = $archive.CreateEntry("../escape.txt")
                $writer = [System.IO.StreamWriter]::new($entry.Open())
                try { $writer.Write("nao deve escapar") } finally { $writer.Dispose() }
            }
            finally { $archive.Dispose() }
        }
        finally { $stream.Dispose() }

        $blocked = (& $Jls --no-color run $MaliciousFixture 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "Zip Slip não foi bloqueado:`n$blocked" }
        if ($blocked -notmatch "caminho inseguro|Zip Slip") { throw "Diagnóstico Zip Slip ausente:`n$blocked" }
        if (Test-Path -LiteralPath $escapedFile) { throw "Arquivo escapou do diretório de extração." }

        Remove-Item -LiteralPath $maliciousZip -Force
        $stream = [System.IO.File]::Open($maliciousZip, [System.IO.FileMode]::CreateNew)
        try {
            $archive = [System.IO.Compression.ZipArchive]::new($stream, [System.IO.Compression.ZipArchiveMode]::Create, $false)
            try {
                $entry = $archive.CreateEntry("link-inseguro")
                $entry.ExternalAttributes = [int][uint32]0xA1FF0000
                $writer = [System.IO.StreamWriter]::new($entry.Open())
                try { $writer.Write("../../escape.txt") } finally { $writer.Dispose() }
            }
            finally { $archive.Dispose() }
        }
        finally { $stream.Dispose() }
        $blockedLink = (& $Jls --no-color run $MaliciousFixture 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "Link simbólico de ZIP não foi bloqueado:`n$blockedLink" }
        if ($blockedLink -notmatch "link|tipo de entrada inseguro") { throw "Diagnóstico de link inseguro ausente:`n$blockedLink" }
        Write-Output $output.TrimEnd()
        Write-Output "zip-slip-bloqueado"
        Write-Output "zip-link-bloqueado"
    }
    finally { Pop-Location }
}
finally {
    foreach ($path in @($temporary, $safeOutput, $maliciousZip, $escapedFile)) {
        if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
    }
}
