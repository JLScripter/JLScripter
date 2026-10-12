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
    $source = Join-Path $root "tests/assets/audio-pcm-real.wav"
    if (-not (Test-Path -LiteralPath $source)) { throw "Asset WAV real não encontrado: $source" }
    Push-Location $root
    try { $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String) }
    finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "#audio falhou:`n$output" }
    foreach ($expected in @("500 ms", "300 ms", "22050", "6615", "tocando", "true")) {
        if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
    }
    $corte = Get-Item -LiteralPath (Join-Path $temporary "corte.wav")
    $expectedSize = 44 + [int](22050 * 2 * 2 * 0.3)
    if ($corte.Length -ne $expectedSize) { throw "WAV recortado tem tamanho incorreto: $($corte.Length), esperado $expectedSize." }
    Write-Output $output.TrimEnd()
    Write-Output "audio-direto-real-ok"
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
