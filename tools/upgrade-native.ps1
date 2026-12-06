param([ValidateRange(1,8)][int]$Parallel=2)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $old=Join-Path $root '.jls-runner\jls.exe'
    $newDir=Join-Path $root '.jls-runner-v04'
    $new=Join-Path $newDir 'jls.exe'
    if (!(Test-Path -LiteralPath $old)) { throw 'Runner original ausente; nao execute build/jls.exe sobre ele mesmo.' }
    if (Test-Path -LiteralPath '.\build\.jls-native\lock') { throw 'Build em andamento ou lock anterior. Confira os processos antes de continuar.' }
    # The old runner can use RSP but cannot interpret the new archive opcode.
    # Build the new engine before modifying archive recipes.
    if (!(Test-Path -LiteralPath $new)) {
        python .\tools\native_response.py
        if ($LASTEXITCODE -ne 0) { throw 'Falha na preparacao do linker.' }
        & $old run build --parallel $Parallel
        if ($LASTEXITCODE -ne 0) { throw 'Falha compilando o motor atualizado. Plano anterior preservado.' }
        & .\build\jls.exe version
        if ($LASTEXITCODE -ne 0) { throw 'Novo executavel nao passou no teste de versao.' }
        New-Item -ItemType Directory -Force -Path $newDir | Out-Null
        Get-ChildItem -LiteralPath '.\build' -Filter '*.dll' -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $newDir -Force }
        Copy-Item -LiteralPath '.\build\jls.exe' -Destination $new -Force
    }
    python .\tools\upgrade_native_plan.py
    if ($LASTEXITCODE -ne 0) { throw 'Ainda existem receitas CMake nao reconhecidas. Confira os nomes mostrados.' }
    & $new run build --parallel $Parallel --strict
    if ($LASTEXITCODE -ne 0) { throw 'Falha no build estrito. Consulte o log.' }
    & .\build\jls.exe version
    if ($LASTEXITCODE -ne 0) { throw 'Executavel final nao passou no teste de versao.' }
    Set-Alias -Name jls -Value $new -Scope Global
    Write-Host '[OK] Motor atualizado nesta sessao. Nenhum bootstrap CMake executado.' -ForegroundColor Green
} finally { Pop-Location }
