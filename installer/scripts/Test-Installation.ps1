[CmdletBinding()]
param(
    [string]$InstallDirectory = (Join-Path $env:LOCALAPPDATA 'Programs\JLScript'),
    [string]$LogDirectory
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($LogDirectory)) {
    $LogDirectory = Join-Path (Split-Path -Parent $PSScriptRoot) 'logs'
}
New-Item -ItemType Directory -Path $LogDirectory -Force | Out-Null
$logPath = Join-Path $LogDirectory ("verification-{0}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
$cli = Join-Path $InstallDirectory 'bin\jls.exe'

try {
    if (-not (Test-Path -LiteralPath $cli)) { throw "jls.exe nao encontrado em $InstallDirectory" }
    foreach ($runtimeDll in @('libarchive-13.dll', 'libcrypto-3-x64.dll', 'libcurl-4.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $InstallDirectory "bin\$runtimeDll"))) {
            throw "Dependencia nativa ausente: $runtimeDll"
        }
    }
    & $cli version 2>&1 | Tee-Object -FilePath $logPath -Append
    if ($LASTEXITCODE -ne 0) { throw 'Falhou ao consultar a versao instalada.' }
    & $cli doctor 2>&1 | Tee-Object -FilePath $logPath -Append
    if ($LASTEXITCODE -ne 0) { throw 'Falhou o diagnostico da instalacao.' }
    & $cli ai --status 2>&1 | Tee-Object -FilePath $logPath -Append
    if ($LASTEXITCODE -ne 0) { throw 'Falhou o diagnostico da JLS_AI instalada.' }

    $temporaryRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("jlscript-verify-{0}" -f [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $temporaryRoot | Out-Null
    Push-Location $temporaryRoot
    try {
        & $cli new hello 2>&1 | Tee-Object -FilePath $logPath -Append
        if ($LASTEXITCODE -ne 0) { throw 'Falhou ao criar o projeto de verificacao.' }
        Push-Location (Join-Path $temporaryRoot 'hello')
        try {
            & $cli compile app.jls 2>&1 | Tee-Object -FilePath $logPath -Append
            if ($LASTEXITCODE -ne 0) { throw 'Falhou ao compilar o projeto de verificacao.' }
            & $cli run app.jls 2>&1 | Tee-Object -FilePath $logPath -Append
            if ($LASTEXITCODE -ne 0) { throw 'Falhou ao executar o projeto de verificacao.' }

            $nativeSmoke = Join-Path (Get-Location) 'native-modules-smoke.jls'
            $nativeSource = @'
import [#crypto, #compress, #database]
mostrar(crypto.sha256("JLScript"))
'@
            [System.IO.File]::WriteAllText(
                $nativeSmoke,
                $nativeSource,
                [System.Text.UTF8Encoding]::new($false)
            )
            & $cli --no-color run $nativeSmoke 2>&1 | Tee-Object -FilePath $logPath -Append
            if ($LASTEXITCODE -ne 0) { throw 'Falhou ao carregar as dependencias dos modulos nativos.' }
        }
        finally { Pop-Location }
    }
    finally {
        Pop-Location
        Remove-Item -LiteralPath $temporaryRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
    Write-Host "[ok] Instalacao verificada. Log: $logPath"
}
catch {
    $_ | Out-String | Tee-Object -FilePath $logPath -Append | Write-Error
    throw
}
