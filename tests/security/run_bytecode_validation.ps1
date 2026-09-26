param([Parameter(Mandatory)][string]$Jls)
$ErrorActionPreference = 'Continue'
$work = Join-Path ([IO.Path]::GetTempPath()) ('jls-bytecode-security-' + [guid]::NewGuid().ToString('N'))
New-Item $work -ItemType Directory | Out-Null
try {
    $source = Join-Path $work 'safe.jls'
    [IO.File]::WriteAllText($source, 'mostrar("ok")', [Text.UTF8Encoding]::new($false))
    & $Jls --no-color compile $source | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Compile de bytecode falhou.' }
    $valid = Join-Path $work 'build\safe.jlb'
    & $Jls --no-color verify-bytecode $valid | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Bytecode valido foi rejeitado.' }

    $bytes = [IO.File]::ReadAllBytes($valid)
    $bytes[$bytes.Length - 1] = $bytes[$bytes.Length - 1] -bxor 0x01
    $tampered = Join-Path $work 'tampered.jlb'
    [IO.File]::WriteAllBytes($tampered, $bytes)
    $output = & $Jls --no-color verify-bytecode $tampered 2>&1
    if ($LASTEXITCODE -eq 0 -or ($output -join "`n") -notmatch 'integridade') { throw 'Bytecode adulterado nao foi rejeitado.' }

    [IO.File]::WriteAllBytes((Join-Path $work 'truncated.jlb'), [byte[]](0x4A,0x4C,0x53,0x42))
    & $Jls --no-color verify-bytecode (Join-Path $work 'truncated.jlb') 2>&1 | Out-Null
    if ($LASTEXITCODE -eq 0) { throw 'Bytecode truncado nao foi rejeitado.' }
    Write-Host '[ok] bytecode valido, adulterado e truncado'
} finally { Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue }
