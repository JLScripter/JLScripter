[CmdletBinding()]
param(
    [string]$InstallDirectory = (Join-Path $env:LOCALAPPDATA 'Programs\JLScript'),
    [switch]$RequireSignature
)
$ErrorActionPreference = 'Stop'
$cli = Join-Path $InstallDirectory 'bin\jls.exe'
if (-not (Test-Path $cli)) { throw "jls.exe instalado nao encontrado: $cli" }
if ($RequireSignature -and (Get-AuthenticodeSignature $cli).Status -ne 'Valid') { throw 'jls.exe instalado nao possui assinatura valida.' }
$pathParts = @($env:Path -split ';' | ForEach-Object { $_.TrimEnd('\') })
if ($pathParts -notcontains (Join-Path $InstallDirectory 'bin').TrimEnd('\')) { Write-Warning 'O processo atual ainda nao recebeu o PATH novo; abra outro terminal.' }
$progId = (Get-ItemProperty 'Registry::HKEY_CURRENT_USER\Software\Classes\.jls' -ErrorAction Stop).'(default)'
if ($progId -ne 'JLScript.Source') { throw "ProgID .jls incorreto: $progId" }
$open = (Get-ItemProperty 'Registry::HKEY_CURRENT_USER\Software\Classes\JLScript.Source\shell\open\command').'(default)'
if ($open -match 'jls\.exe') { throw 'Verbo padrao inseguro: duplo clique executaria codigo.' }
$temp = Join-Path ([IO.Path]::GetTempPath()) ("jls-install-test-" + [guid]::NewGuid().ToString('N'))
New-Item $temp -ItemType Directory | Out-Null
try {
    $source = Join-Path $temp 'hello.jls'
    [IO.File]::WriteAllText($source, 'mostrar("JLScript instalada corretamente")', [Text.UTF8Encoding]::new($false))
    $version = & $cli --no-color --version 2>&1
    $run = & $cli --no-color run $source 2>&1
    if ($LASTEXITCODE -ne 0 -or $run -notcontains 'JLScript instalada corretamente') { throw "Smoke run falhou: $run" }
    & $cli --no-color compile $source | Out-Host
    & $cli --no-color verify-bytecode (Join-Path $temp 'build\hello.jlb') | Out-Host
    Write-Host "[ok] $($version -join ' | ')"
    Write-Host '[ok] PATH/ProgID/open seguro/run/bytecode verificados fora do repositorio.'
} finally { Remove-Item $temp -Recurse -Force -ErrorAction SilentlyContinue }
