param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/image-module"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { throw "Diretório temporário fora do projeto." }
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    $null = New-Item -ItemType Directory -Path $temporary -Force
    $null = New-Item -ItemType Directory -Path (Join-Path $root "tests/artifacts/library-audit") -Force
    Add-Type -AssemblyName System.Drawing
    $bitmap = [System.Drawing.Bitmap]::new(4, 3)
    try {
        for ($y = 0; $y -lt 3; $y++) { for ($x = 0; $x -lt 4; $x++) {
            $bitmap.SetPixel($x, $y, [System.Drawing.Color]::FromArgb(255, $x * 50, $y * 70, 120))
        }}
        $bitmap.Save((Join-Path $temporary "original.bmp"), [System.Drawing.Imaging.ImageFormat]::Bmp)
    }
    finally { $bitmap.Dispose() }
    Push-Location $root
    try { $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String) }
    finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "#image falhou:`n$output" }
    foreach ($expected in @("bmp", "png", "true", "3", "4", "1280", "1024")) {
        if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
    }
    foreach ($file in @("nova.png", "nova.jpg", "nova.bmp", "english.png")) {
        if ((Get-Item -LiteralPath (Join-Path $temporary $file)).Length -le 10) { throw "Imagem inválida: $file" }
    }
    $realOutput = Join-Path $root "tests/artifacts/library-audit/imagem-real-transformada.jpg"
    if ((Get-Item -LiteralPath $realOutput).Length -le 1000) { throw "Transformação da imagem real é inválida." }
    Write-Output $output.TrimEnd()
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
