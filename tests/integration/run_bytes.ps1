param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Continue'
Push-Location -LiteralPath $ProjectRoot
try {
    $output = (& $Jls --no-color run tests/e2e/runtime/bytes.jls 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'BYTES_E2E_OK') { throw "BYTES E2E falhou: $output" }
    $original = Get-FileHash -LiteralPath 'tests/assets/jlscript-vscode-real.png' -Algorithm SHA256 -ErrorAction Stop
    foreach ($copy in @('copia.png', 'sqlite.png')) {
        $actual = Get-FileHash -LiteralPath (Join-Path 'tests/build/bytes-real' $copy) -Algorithm SHA256 -ErrorAction Stop
        if ($actual.Hash -ne $original.Hash) { throw "PNG binario alterado: $copy" }
    }
    if ($output -notmatch ('PNG_SHA256=' + $original.Hash.ToLowerInvariant())) { throw 'Hash OpenSSL diverge do hash externo.' }
    Add-Type -AssemblyName System.Drawing
    $image = [System.Drawing.Image]::FromFile((Join-Path $ProjectRoot 'tests/build/bytes-real/sqlite.png'))
    try { if ($image.Width -le 0 -or $image.Height -le 0) { throw 'PNG recuperado nao abre como imagem.' } }
    finally { $image.Dispose() }
    $resized = [System.Drawing.Image]::FromFile((Join-Path $ProjectRoot 'tests/build/bytes-real/resized.png'))
    try { if ($resized.Width -ne 32 -or $resized.Height -ne 24) { throw 'Resize PNG BYTES incorreto.' } }
    finally { $resized.Dispose() }
    $wav = [System.IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/build/bytes-real/audio.wav'))
    if ([Text.Encoding]::ASCII.GetString($wav, 0, 4) -ne 'RIFF' -or [BitConverter]::ToUInt32($wav, 4) + 8 -ne $wav.Length) { throw 'WAV BYTES invalido.' }
    $gzipFile = [System.IO.File]::OpenRead((Join-Path $ProjectRoot 'tests/build/bytes-real/imagem.png.gz'))
    $gzip = [System.IO.Compression.GZipStream]::new($gzipFile, [System.IO.Compression.CompressionMode]::Decompress)
    $unpacked = [System.IO.MemoryStream]::new()
    try {
        $gzip.CopyTo($unpacked)
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try { $actualHash = [BitConverter]::ToString($sha.ComputeHash($unpacked.ToArray())).Replace('-', '') }
        finally { $sha.Dispose() }
        if ($actualHash -ne $original.Hash) { throw 'Gzip BYTES diverge no decoder externo.' }
    } finally { $gzip.Dispose(); $gzipFile.Dispose(); $unpacked.Dispose() }
    $binary = [System.IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/build/bytes-real/arbitrario.bin'))
    if ([BitConverter]::ToString($binary) -ne '00-FF-80-41-00-FF-80-41') { throw 'Bytes NUL/non-UTF8 alterados.' }
    $db = [System.IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/build/bytes-real/binary.db'))
    if ([System.Text.Encoding]::ASCII.GetString($db, 0, 15) -ne 'SQLite format 3') { throw 'Banco SQLite fisico invalido.' }
    $cases = @(
        @{ File = 'bytes_type_error.jls'; Fields = @('JL013', 'BYTES', 'STRING') },
        @{ File = 'bytes_missing_file.jls'; Fields = @('JL005', 'file.readBytes') },
        @{ File = 'bytes_concat_error.jls'; Fields = @('JL004', 'BYTES', 'operator+') },
        @{ File = 'bytes_json_error.jls'; Fields = @('JL004', 'BYTES', 'json.stringify') },
        @{ File = 'bytes_encoding_error.jls'; Fields = @('JL004', 'encoding', 'utf-8') },
        @{ File = 'bytes_base64_error.jls'; Fields = @('JL013', 'Base64') },
        @{ File = 'bytes_gzip_limit.jls'; Fields = @('JL013', 'maxBytes') },
        @{ File = 'bytes_image_error.jls'; Fields = @('JL013', 'image.fromBytes') },
        @{ File = 'bytes_audio_error.jls'; Fields = @('JL850', 'WAV') }
    )
    foreach ($case in $cases) {
        $errorOutput = (& $Jls --no-color run (Join-Path 'tests/e2e/runtime' $case.File) 2>&1 | Out-String)
        if ($LASTEXITCODE -eq 0) { throw "Erro esperado ausente: $($case.File)" }
        foreach ($field in $case.Fields) {
            if ($errorOutput -notmatch [regex]::Escape($field)) { throw "Campo $field ausente: $errorOutput" }
        }
    }
    Write-Output $output.TrimEnd()
    Write-Output 'BYTES_INTEGRATION_OK: PNG decodificado, SHA256 externo, BLOB persistido, NUL/FF, negativos.'
} finally { Pop-Location }
