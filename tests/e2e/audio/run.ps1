param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($ProjectRoot)
$work = [IO.Path]::GetFullPath((Join-Path $root 'tests/build/audio-playback'))
if (-not $work.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { throw 'Diretório de áudio fora do projeto.' }
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
$null = New-Item -ItemType Directory -Path $work -Force

function New-PcmTone([string]$Path) {
    $rate = 8000
    $samples = 4000
    $dataSize = $samples * 2
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew)
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $writer.Write([Text.Encoding]::ASCII.GetBytes('RIFF'))
        $writer.Write([int](36 + $dataSize))
        $writer.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
        $writer.Write([int]16)
        $writer.Write([int16]1)
        $writer.Write([int16]1)
        $writer.Write([int]$rate)
        $writer.Write([int]($rate * 2))
        $writer.Write([int16]2)
        $writer.Write([int16]16)
        $writer.Write([Text.Encoding]::ASCII.GetBytes('data'))
        $writer.Write([int]$dataSize)
        for ($i = 0; $i -lt $samples; $i++) {
            $writer.Write([int16](5000 * [Math]::Sin(2 * [Math]::PI * 440 * $i / $rate)))
        }
    }
    finally { $writer.Dispose(); $stream.Dispose() }
}

function Invoke-Jls([string]$Fixture) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { $output = (& $Jls --no-color run (Join-Path $root $Fixture) 2>&1 | Out-String) }
    finally { $ErrorActionPreference = $previousPreference }
    $timer.Stop()
    [pscustomobject]@{ Output = $output; ExitCode = $LASTEXITCODE; ElapsedMs = $timer.ElapsedMilliseconds }
}

try {
    New-PcmTone (Join-Path $work 'tone.wav')
    [IO.File]::WriteAllText((Join-Path $work 'invalid.wav'), 'not a wav', [Text.Encoding]::UTF8)
    [IO.File]::WriteAllBytes((Join-Path $work 'unsupported.mp3'), [byte[]](0x49,0x44,0x33,0x04))

    Push-Location $root
    try {
        $play = Invoke-Jls 'tests/e2e/audio/play.jls'
        if ($play.ExitCode -ne 0) { throw "Playback falhou:`n$($play.Output)" }
        foreach ($expected in @('true', '4000', 'tocando')) {
            if ($play.Output -notmatch [regex]::Escape($expected)) { throw "Playback não comprovou '$expected':`n$($play.Output)" }
        }
        if ($play.ElapsedMs -lt 350) { throw "Processo terminou antes do áudio: $($play.ElapsedMs) ms." }

        $controls = Invoke-Jls 'tests/e2e/audio/controls.jls'
        if ($controls.ExitCode -ne 0 -or $controls.Output -notmatch 'paused' -or
            $controls.Output -notmatch 'tocando' -or $controls.Output -notmatch 'stopped') {
            throw "Pause/resume/stop falhou:`n$($controls.Output)"
        }

        foreach ($case in @(
            @{ File = 'tests/e2e/audio/missing.jls'; Code = 'JL850' },
            @{ File = 'tests/e2e/audio/invalid.jls'; Code = 'JL850' },
            @{ File = 'tests/e2e/audio/unsupported.jls'; Code = 'JL851' }
        )) {
            $result = Invoke-Jls $case.File
            if ($result.ExitCode -eq 0 -or $result.Output -notmatch $case.Code) {
                throw "Erro esperado $($case.Code) não ocorreu em $($case.File):`n$($result.Output)"
            }
        }
    }
    finally { Pop-Location }
    Write-Output "#audio E2E: waveOut inicializado; 4000 frames enviados; playback=$($play.ElapsedMs)ms; pause/resume/stop=PASS; erros JL850/JL851=PASS"
}
finally {
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
}
