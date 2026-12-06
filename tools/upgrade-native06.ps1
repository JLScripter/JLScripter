param([ValidateRange(1,8)][int]$Parallel=2)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $old=Join-Path $root '.jls-runner-v05\jls.exe'
    $newDir=Join-Path $root '.jls-runner-v06'
    $new=Join-Path $newDir 'jls.exe'
    if (!(Test-Path -LiteralPath $old)) { throw 'Runner v05 ausente. Conclua o Build 05 antes de atualizar.' }
    & $old run build --parallel $Parallel --strict
    if ($LASTEXITCODE -ne 0) { throw 'Falha ao compilar Native Build 06.' }
    & .\build\jls.exe version
    if ($LASTEXITCODE -ne 0) { throw 'Executavel novo falhou na verificacao.' }
    New-Item -ItemType Directory -Force -Path $newDir | Out-Null
    Get-ChildItem -LiteralPath '.\build' -Filter '*.dll' -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $newDir -Force }
    Copy-Item -LiteralPath '.\build\jls.exe' -Destination $new -Force
    & $new run build --status --strict
    if ($LASTEXITCODE -ne 0) { throw 'Novo runner falhou na verificacao do plano.' }
    Set-Alias -Name jls -Value $new -Scope Global
    Write-Host '[OK] Native Build 06 ativo nesta sessao.' -ForegroundColor Green
} finally { Pop-Location }
