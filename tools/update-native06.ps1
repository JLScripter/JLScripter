param([switch]$Runtime,[switch]$Site,[switch]$Installer,[switch]$Extension,[switch]$Docs,[switch]$InstallGlobal,[ValidateRange(1,8)][int]$Parallel=2)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$runner=Join-Path $root '.jls-runner-v06\jls.exe'
if (!(Test-Path -LiteralPath $runner)) { throw 'Execute upgrade-native06.ps1 primeiro.' }
if ($InstallGlobal) { $Runtime=$true }
if (!($Runtime -or $Site -or $Installer -or $Extension -or $Docs)) { $Runtime=$true }
Push-Location $root
try {
    $installed=Join-Path $env:LOCALAPPDATA 'Programs\JLScript\bin'
    if ($InstallGlobal) { New-Item -ItemType Directory -Force -Path $installed | Out-Null }
    $opts=@('run','update','--strict','--parallel',"$Parallel")
    if ($Runtime) { $opts+='--runtime' }; if ($Site) { $opts+='--site' }; if ($Installer) { $opts+='--installer' }; if ($Extension) { $opts+='--extension' }; if ($Docs) { $opts+='--docs' }
    & $runner @opts
    if ($LASTEXITCODE -ne 0) { throw 'Atualizacao interrompida. Confira o diagnostico anterior.' }
    if ($InstallGlobal) {
        $exe=Join-Path $installed 'jls.exe'
        if (!(Test-Path -LiteralPath $exe)) { throw 'Runtime global nao encontrado apos atualizacao.' }
        & $exe version
        if ($LASTEXITCODE -ne 0) { throw 'Runtime instalado falhou.' }
        $old=[Environment]::GetEnvironmentVariable('Path','User')
        $entries=@($old -split ';' | Where-Object { $_ -and $_.TrimEnd('\') -ine $installed.TrimEnd('\') })
        [Environment]::SetEnvironmentVariable('Path', (@($installed)+$entries -join ';'),'User')
        $env:Path="$installed;$env:Path"
        Write-Host "[OK] PATH de usuario atualizado: $installed"
    }
    if ($Runtime) {
        # The runner process has exited. Prepare a verified fresh copy before swapping.
        $dir=Split-Path -Parent $runner
        $stage="$dir.new-$([Guid]::NewGuid().ToString('N'))"
        $backup="$dir.previous-$([Guid]::NewGuid().ToString('N'))"
        New-Item -ItemType Directory -Path $stage | Out-Null
        try {
            Copy-Item -LiteralPath '.\build\jls.exe' -Destination $stage
            Get-ChildItem -LiteralPath '.\build' -Filter '*.dll' -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
            & (Join-Path $stage 'jls.exe') version
            if ($LASTEXITCODE -ne 0) { throw 'Runner novo falhou.' }
            Move-Item -LiteralPath $dir -Destination $backup
            try { Move-Item -LiteralPath $stage -Destination $dir }
            catch { Move-Item -LiteralPath $backup -Destination $dir; throw }
            Write-Host "[OK] Runner atualizado. Backup: $backup"
        } finally { if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force } }
    }
    Set-Alias -Name jls -Value $runner -Scope Global
    Write-Host '[OK] Atualizacao local concluida. Runner separado ativo nesta sessao.'
} finally { Pop-Location }
