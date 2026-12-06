param(
    [ValidateRange(1,8)][int]$Parallel = 2,
    [string]$Target = 'jls',
    [switch]$Reuse
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    if (!(Test-Path -LiteralPath '.\build\build.ninja')) { throw 'O build Ninja configurado nao foi encontrado. Preserve o build atual.' }
    # Bootstrap unico: o executavel atual ainda nao contem o motor nativo.
    cmake --build build --target jls --parallel $Parallel
    if ($LASTEXITCODE -ne 0) { throw 'Falha no bootstrap C++.' }
    $argsImport = @('.\tools\import_native_build.py','--target',$Target)
    if ($Reuse) { $argsImport += '--reuse' }
    python @argsImport
    if ($LASTEXITCODE -ne 0) { throw 'Falha importando o grafo.' }
    # Nao use o proprio build/jls.exe para relinkar o mesmo arquivo.
    $runner = Join-Path $root '.jls-runner'
    New-Item -ItemType Directory -Force -Path $runner | Out-Null
    Copy-Item -LiteralPath '.\build\jls.exe' -Destination $runner -Force
    Get-ChildItem -LiteralPath '.\build' -Filter '*.dll' -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $runner -Force
    }
    Set-Alias -Name jls -Value (Join-Path $runner 'jls.exe') -Scope Global
    Write-Host '[OK] JLS Native Build configurado nesta sessao.' -ForegroundColor Green
    jls run build --status
    if ($LASTEXITCODE -ne 0) { throw 'Falha verificando o plano.' }
} finally { Pop-Location }
