param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'

# Use the .NET implementation so the check also runs under Windows PowerShell
# when CTest inherits a PowerShell 7 module search path.
function Get-TestSha256([string]$Path) {
    $stream = [IO.File]::OpenRead((Join-Path $ProjectRoot $Path))
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $sha.Dispose() }
    } finally { $stream.Dispose() }
}

function Invoke-TestJls([string]$Script) {
    # Windows PowerShell wraps native stderr as error records during redirection.
    $ErrorActionPreference = 'Continue'
    & $Jls --no-color run $Script 2>&1
}
Push-Location -LiteralPath $ProjectRoot
try {
    $output = (Invoke-TestJls tests/e2e/runtime/bytes.jls | Out-String)
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'BYTES_E2E_OK') { throw "BYTES E2E falhou: $output" }
    $original = Get-TestSha256 'tests/assets/jlscript-vscode-real.png'
    foreach ($copy in @('copia.png', 'sqlite.png')) {
        $actual = Get-TestSha256 (Join-Path 'tests/build/bytes-real' $copy)
        if ($actual -ne $original) { throw "PNG binario alterado: $copy" }
    }
    if ($output -notmatch ('PNG_SHA256=' + $original.ToLowerInvariant())) { throw 'Hash OpenSSL diverge do hash externo.' }
    Add-Type -AssemblyName System.Drawing
    $image = [System.Drawing.Image]::FromFile((Join-Path $ProjectRoot 'tests/build/bytes-real/sqlite.png'))
    try { if ($image.Width -le 0 -or $image.Height -le 0) { throw 'PNG recuperado nao abre como imagem.' } }
    finally { $image.Dispose() }
    $gzipFile = [System.IO.File]::OpenRead((Join-Path $ProjectRoot 'tests/build/bytes-real/imagem.png.gz'))
    $gzip = [System.IO.Compression.GZipStream]::new($gzipFile, [System.IO.Compression.CompressionMode]::Decompress)
    $unpacked = [System.IO.MemoryStream]::new()
    try {
        $gzip.CopyTo($unpacked)
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try { $actualHash = [BitConverter]::ToString($sha.ComputeHash($unpacked.ToArray())).Replace('-', '') }
        finally { $sha.Dispose() }
        if ($actualHash -ne $original) { throw 'Gzip BYTES diverge no decoder externo.' }
    } finally { $gzip.Dispose(); $gzipFile.Dispose(); $unpacked.Dispose() }
    $binary = [System.IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/build/bytes-real/arbitrario.bin'))
    if ([BitConverter]::ToString($binary) -ne '00-FF-80-41-00-FF-80-41') { throw 'Bytes NUL/non-UTF8 alterados.' }
    $db = [System.IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/build/bytes-real/binary.db'))
    if ([System.Text.Encoding]::ASCII.GetString($db, 0, 15) -ne 'SQLite format 3') { throw 'Banco SQLite fisico invalido.' }
    # A bad argument must not replace an existing file.
    $protected = Join-Path $ProjectRoot 'tests/build/bytes-real/rejected.bin'
    $sentinel = [byte[]](0, 128, 255)
    [IO.File]::WriteAllBytes($protected, $sentinel)
    $cases = @(
        @{ File = 'bytes_type_error.jls'; Fields = @('JL013', 'BYTES', 'STRING') },
        @{ File = 'bytes_missing_file.jls'; Fields = @('JL005', 'Funcao: fs.readBytes()') },
        @{ File = 'bytes_concat_error.jls'; Fields = @('JL004', 'BYTES', 'operator+') },
        @{ File = 'bytes_json_error.jls'; Fields = @('JL004', 'BYTES', 'json.stringify') },
        @{ File = 'bytes_encoding_error.jls'; Fields = @('JL004', 'encoding', 'utf-8') },
        @{ File = 'bytes_base64_error.jls'; Fields = @('JL013', 'Base64') },
        @{ File = 'bytes_gzip_limit.jls'; Fields = @('JL013', 'maxBytes') }
    )
    foreach ($case in $cases) {
        $errorOutput = (Invoke-TestJls (Join-Path 'tests/e2e/runtime' $case.File) | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "Erro esperado ausente: $($case.File)" }
        foreach ($field in $case.Fields) {
            if ($errorOutput -notmatch [regex]::Escape($field)) { throw "Campo $field ausente: $errorOutput" }
        }
    }
    if ([BitConverter]::ToString([IO.File]::ReadAllBytes($protected)) -ne '00-80-FF') {
        throw 'Escrita rejeitada alterou o arquivo existente.'
    }
    Write-Output $output.TrimEnd()
    Write-Output 'BYTES_INTEGRATION_OK: PNG decodificado, SHA256 externo, BLOB persistido, NUL/FF, negativos.'
} finally { Pop-Location }
