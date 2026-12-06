param([ValidateRange(1,8)][int]$Parallel=2)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $old=Join-Path $root '.jls-runner-v06\jls.exe'
    $newDir=Join-Path $root '.jls-runner-v07'
    $new=Join-Path $newDir 'jls.exe'
    if (!(Test-Path -LiteralPath $old)) { throw 'Runner v06 ausente. Conclua o Build 06 antes de atualizar.' }
    & $old run build --parallel $Parallel --strict
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar Universal Build 07.' }
    & .\build\jls.exe version
    if ($LASTEXITCODE -ne 0) { throw 'Executavel novo falhou na verificacao.' }
    New-Item -ItemType Directory -Force -Path $newDir | Out-Null
    Get-ChildItem -LiteralPath '.\build' -Filter '*.dll' -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $newDir -Force }
    Copy-Item -LiteralPath '.\build\jls.exe' -Destination $new -Force
    & $new run build --status --strict
    if ($LASTEXITCODE -ne 0) { throw 'Novo runner falhou na verificacao do plano.' }
    & $new -r build --help
    if ($LASTEXITCODE -ne 0) { throw 'Alias -r falhou.' }
    Set-Alias -Name jls -Value $new -Scope Global
    Write-Host '[OK] Universal Build 07 ativo nesta sessao.' -ForegroundColor Green
} finally { Pop-Location }
