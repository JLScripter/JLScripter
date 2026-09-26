param([Parameter(Mandatory)][string]$Jls)
$ErrorActionPreference = 'Continue'
$work = Join-Path ([IO.Path]::GetTempPath()) ('jls-parser-security-' + [guid]::NewGuid().ToString('N'))
New-Item $work -ItemType Directory | Out-Null
try {
    $nested = Join-Path $work 'nested.jls'
    [IO.File]::WriteAllText($nested, ('mostrar(' + ('(' * 600) + '1' + (')' * 600) + ')'), [Text.UTF8Encoding]::new($false))
    $output = & $Jls --no-color run $nested 2>&1
    if ($LASTEXITCODE -eq 0 -or ($output -join "`n") -notmatch 'JL002|512 niveis') { throw "Fonte profunda nao foi rejeitada: $output" }

    $huge = Join-Path $work 'huge.jls'
    $stream = [IO.File]::Open($huge, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try { $stream.SetLength(16MB + 1) } finally { $stream.Dispose() }
    $output = & $Jls --no-color run $huge 2>&1
    if ($LASTEXITCODE -eq 0 -or ($output -join "`n") -notmatch '16 MiB') { throw "Fonte gigante nao foi rejeitada: $output" }
    Write-Host '[ok] limites de tamanho e profundidade do parser'
} finally { Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue }
