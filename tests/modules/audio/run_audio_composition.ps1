param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($ProjectRoot)
$work = [IO.Path]::GetFullPath((Join-Path $root 'tests/build/audio-composition'))
if (-not $work.StartsWith($root.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Pasta dos arquivos PCM fora do projeto.'
}
$null = New-Item -ItemType Directory -Path $work -Force

function Pcm-Bytes([int]$bits, [int]$channels, [int]$frames) {
    $stream = [IO.MemoryStream]::new()
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $minimum = -[Math]::Pow(2, $bits - 1)
        $maximum = [Math]::Pow(2, $bits - 1) - 1
        $pattern = if ($bits -eq 8) { @(0, 255, 128, 64, 192, 127, 129) }
                   else { @($minimum, $maximum, -1, 0, 1, ($minimum / 2), [Math]::Floor($maximum / 2)) }
        for ($sample = 0; $sample -lt $frames * $channels; $sample++) {
            [long]$value = $pattern[$sample % $pattern.Length]
            for ($byte = 0; $byte -lt $bits / 8; $byte++) {
                $writer.Write([byte](($value -shr (8 * $byte)) -band 255))
            }
        }
        $writer.Flush()
        return ,$stream.ToArray()
    } finally { $writer.Dispose(); $stream.Dispose() }
}

function Write-Wav([string]$path, [int]$bits, [int]$channels, [int]$sampleRate, [byte[]]$pcm, [bool]$reorder = $false) {
    $stream = [IO.File]::Create($path)
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $writer.Write([Text.Encoding]::ASCII.GetBytes('RIFF'))
        $writer.Write([uint32](36 + $pcm.Length + ($pcm.Length -band 1) + $(if ($reorder) { 10 } else { 0 })))
        $writer.Write([Text.Encoding]::ASCII.GetBytes('WAVE'))
        if ($reorder) {
            $writer.Write([Text.Encoding]::ASCII.GetBytes('JUNK'))
            $writer.Write([uint32]1); $writer.Write([byte]255); $writer.Write([byte]0)
            $writer.Write([Text.Encoding]::ASCII.GetBytes('data'))
            $writer.Write([uint32]$pcm.Length); $writer.Write($pcm)
            if ($pcm.Length -band 1) { $writer.Write([byte]0) }
        }
        $writer.Write([Text.Encoding]::ASCII.GetBytes('fmt '))
        $writer.Write([uint32]16); $writer.Write([uint16]1); $writer.Write([uint16]$channels)
        $writer.Write([uint32]$sampleRate)
        $writer.Write([uint32]($sampleRate * $channels * $bits / 8))
        $writer.Write([uint16]($channels * $bits / 8)); $writer.Write([uint16]$bits)
        if (-not $reorder) {
            $writer.Write([Text.Encoding]::ASCII.GetBytes('data'))
            $writer.Write([uint32]$pcm.Length); $writer.Write($pcm)
            if ($pcm.Length -band 1) { $writer.Write([byte]0) }
        }
    } finally { $writer.Dispose(); $stream.Dispose() }
}

function Assert-Scaled([byte[]]$original, [byte[]]$actual, [int]$bits, [int]$startFrame, [int]$frames, [double]$gain) {
    $bytes = [int]($bits / 8)
    $length = $frames * 2 * $bytes
    if ($actual.Length -ne 44 + $length + ($length -band 1)) { throw "Tamanho PCM $bits incorreto." }
    if ([Text.Encoding]::ASCII.GetString($actual, 0, 4) -ne 'RIFF' -or
        [BitConverter]::ToUInt32($actual, 4) + 8 -ne $actual.Length -or
        [BitConverter]::ToUInt16($actual, 34) -ne $bits -or
        [BitConverter]::ToUInt32($actual, 40) -ne $length) { throw "Cabecalho WAV $bits incorreto." }
    $minimum = -[Math]::Pow(2, $bits - 1)
    $maximum = [Math]::Pow(2, $bits - 1) - 1
    for ($sample = 0; $sample -lt $frames * 2; $sample++) {
        $offset = 44 + ($startFrame * 2 + $sample) * $bytes
        [long]$value = 0
        for ($b = 0; $b -lt $bytes; $b++) { $value = $value -bor ([long]$original[$offset + $b] -shl (8 * $b)) }
        if ($bits -eq 8) {
            [long]$expected = [Math]::Min(255, [Math]::Max(0, [Math]::Round(($value - 128) * $gain + 128, 0, [MidpointRounding]::AwayFromZero)))
        } else {
            if ($value -ge [Math]::Pow(2, $bits - 1)) { $value -= [long][Math]::Pow(2, $bits) }
            [long]$expected = [Math]::Min($maximum, [Math]::Max($minimum, [Math]::Round($value * $gain, 0, [MidpointRounding]::AwayFromZero)))
        }
        for ($b = 0; $b -lt $bytes; $b++) {
            if ($actual[44 + $sample * $bytes + $b] -ne (($expected -shr (8 * $b)) -band 255)) {
                throw "Amostra PCM alterada incorretamente: bits=$bits sample=$sample gain=$gain."
            }
        }
    }
}

function File-Hash([string]$path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($path))) }
    finally { $sha.Dispose() }
}

foreach ($bits in @(8, 16, 24, 32)) {
    Write-Wav (Join-Path $work "pcm$bits.wav") $bits 2 8000 (Pcm-Bytes $bits 2 400)
}
Write-Wav (Join-Path $work 'odd-pcm8.wav') 8 1 1000 ([byte[]]@(0, 128, 255))
Write-Wav (Join-Path $work 'reordered.wav') 16 2 8000 (Pcm-Bytes 16 2 400) $true
[IO.File]::WriteAllBytes((Join-Path $work 'invalid.wav'), [Text.Encoding]::ASCII.GetBytes('This is not WAV audio.'))
$bad = [IO.File]::ReadAllBytes((Join-Path $work 'pcm16.wav'))
$bad[32] = 3
[IO.File]::WriteAllBytes((Join-Path $work 'bad-align.wav'), $bad)
$bad = [IO.File]::ReadAllBytes((Join-Path $work 'pcm16.wav'))
[Array]::Copy([BitConverter]::GetBytes([uint32]($bad.Length + 1)), 0, $bad, 4, 4)
[IO.File]::WriteAllBytes((Join-Path $work 'bad-riff.wav'), $bad)

foreach ($case in @(
    @{ File = 'tests/modules/audio/audio_composition_real.jls'; Marker = 'AUDIO_COMPOSITION_REAL_OK' },
    @{ File = 'tests/modules/audio/audio_named_args_regression.jls'; Marker = 'AUDIO_NAMED_ARGS_OK' },
    @{ File = 'tests/modules/image/image_crop_overflow_regression.jls'; Marker = 'IMAGE_CROP_OVERFLOW_OK' }
)) {
    Push-Location -LiteralPath $root
    try {
        $ErrorActionPreference = 'Continue'
        $output = (& $Jls --no-color run $case.File 2>&1 | Out-String)
        $exitCode = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = 'Stop'; Pop-Location }
    if ($exitCode -ne 0 -or $output -notmatch $case.Marker) { throw "Regressao $($case.File) falhou:`n$output" }
    Write-Output $output.TrimEnd()
}
foreach ($bits in @(8, 16, 24, 32)) {
    $original = [IO.File]::ReadAllBytes((Join-Path $work "pcm$bits.wav"))
    $en = [IO.File]::ReadAllBytes((Join-Path $work "cut-en-$bits.wav"))
    Assert-Scaled $original $en $bits 80 160 0.5
    Assert-Scaled $original ([IO.File]::ReadAllBytes((Join-Path $work "clip-$bits.wav"))) $bits 0 400 4
    $hash = File-Hash (Join-Path $work "cut-en-$bits.wav")
    foreach ($copy in @("cut-pt-$bits.wav", "bytes-$bits.wav")) {
        if ((File-Hash (Join-Path $work $copy)) -ne $hash) { throw "PT/EN/BYTES divergem: $copy" }
    }
}
if ((File-Hash (Join-Path $work 'odd-roundtrip.wav')) -ne
    (File-Hash (Join-Path $work 'odd-pcm8.wav'))) { throw 'Padding PCM 8 bits alterado.' }
Write-Output 'AUDIO_PCM_SAMPLES_OK: 8/16/24/32 bits, corte, ganho, clipping, BYTES, PT/EN, padding, erros; sem dispositivo de som.'
Write-Output "Arquivos WAV reais preservados em $work"
