param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/audio-module"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { throw "Diretório temporário fora do projeto." }
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    $null = New-Item -ItemType Directory -Path $temporary -Force
    $path = Join-Path $temporary "original.wav"
    $windowsAudio = 'C:\Windows\Media\Alarm01.wav'
    if (Test-Path -LiteralPath $windowsAudio) {
        Copy-Item -LiteralPath $windowsAudio -Destination $path
        $expectedChannels = 2
        $expectedRate = 22050
    } else {
        $stream = [System.IO.File]::Open($path, [System.IO.FileMode]::CreateNew)
        $writer = [System.IO.BinaryWriter]::new($stream)
        try {
        $rate = 8000
        $samples = 8000
        $dataSize = $samples * 2
        $writer.Write([System.Text.Encoding]::ASCII.GetBytes("RIFF"))
        $writer.Write([int](36 + $dataSize))
        $writer.Write([System.Text.Encoding]::ASCII.GetBytes("WAVEfmt "))
        $writer.Write([int]16)
        $writer.Write([int16]1)
        $writer.Write([int16]1)
        $writer.Write([int]$rate)
        $writer.Write([int]($rate * 2))
        $writer.Write([int16]2)
        $writer.Write([int16]16)
        $writer.Write([System.Text.Encoding]::ASCII.GetBytes("data"))
        $writer.Write([int]$dataSize)
        for ($i = 0; $i -lt $samples; $i++) {
            $sample = [int16](10000 * [Math]::Sin(2 * [Math]::PI * 440 * $i / $rate))
            $writer.Write($sample)
        }
        }
        finally { $writer.Dispose(); $stream.Dispose() }
        $expectedChannels = 1
        $expectedRate = 8000
    }
    Push-Location $root
    try { $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String) }
    finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "#audio falhou:`n$output" }
    foreach ($expected in @("500 ms", "$expectedChannels", "$expectedRate", "true")) {
        if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
    }
    $corte = Get-Item -LiteralPath (Join-Path $temporary "corte.wav")
    $expectedSize = 44 + [int]($expectedRate * $expectedChannels * 2 / 2)
    if ($corte.Length -ne $expectedSize) { throw "WAV recortado tem tamanho incorreto: $($corte.Length), esperado $expectedSize." }
    $artifactDirectory = Join-Path $root "tests/artifacts/library-audit"
    $null = New-Item -ItemType Directory -Path $artifactDirectory -Force
    Copy-Item -LiteralPath $corte.FullName -Destination (Join-Path $artifactDirectory "audio-real-recortado.wav") -Force
    Write-Output $output.TrimEnd()
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
