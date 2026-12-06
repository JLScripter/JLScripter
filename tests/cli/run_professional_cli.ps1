param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$ProjectRoot,
    [Parameter(Mandatory = $true)][string]$WorkDir
)

$ErrorActionPreference = "Continue"
$releaseMetadata = Get-Content -LiteralPath (Join-Path $ProjectRoot "installer/version.json") -Raw | ConvertFrom-Json
$expectedVersion = "JLScript $($releaseMetadata.version)"
$env:JLS_NO_UPDATE_CHECK = "1"
$env:JLS_HISTORY_PATH = Join-Path $WorkDir "history.txt"
$env:JLS_CONFIG_PATH = Join-Path $WorkDir "config.txt"
New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
Remove-Item $env:JLS_HISTORY_PATH, $env:JLS_CONFIG_PATH, (Join-Path $WorkDir "update-cache.txt") -Force -ErrorAction SilentlyContinue

function Invoke-Jls {
    param([string[]]$CommandArgs)
    $stdout = Join-Path $WorkDir "stdout.txt"
    $stderr = Join-Path $WorkDir "stderr.txt"
    & $Jls @CommandArgs 1> $stdout 2> $stderr
    return @{
        Exit = $LASTEXITCODE
        Out = (Get-Content -Raw -ErrorAction SilentlyContinue $stdout)
        Err = (Get-Content -Raw -ErrorAction SilentlyContinue $stderr)
    }
}

$result = Invoke-Jls @("--version")
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne $expectedVersion -or $result.Err) {
    throw "--version nao e estavel: $($result | Out-String)"
}

$result = Invoke-Jls @("--help")
if ($result.Exit -ne 0 -or $result.Out -notmatch "(?m)^  jls run" -or $result.Out -notmatch "(?m)^  jls fmt") {
    throw "--help incompleto: $($result | Out-String)"
}

$hello = Join-Path $ProjectRoot "tests\cli\fixtures\hello.jls"
$result = Invoke-Jls @("run", $hello)
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne "ola-cli" -or $result.Err) {
    throw "jls run falhou: $($result | Out-String)"
}
$result = Invoke-Jls @($hello)
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne "ola-cli") {
    throw "execucao direta falhou: $($result | Out-String)"
}

$result = Invoke-Jls @("run")
if ($result.Exit -ne 2 -or $result.Out -or $result.Err -notmatch "Uso:") {
    throw "erro de uso de run incorreto: $($result | Out-String)"
}
$result = Invoke-Jls @("rn")
if ($result.Exit -ne 2 -or $result.Err -notmatch "run") {
    throw "sugestao de comando ausente: $($result | Out-String)"
}

$runtimeError = Join-Path $ProjectRoot "tests\cli\fixtures\runtime-error.jls"
$result = Invoke-Jls @("run", $runtimeError)
if ($result.Exit -ne 1 -or $result.Out -or $result.Err -notmatch "JL001") {
    throw "separacao stdout/stderr falhou: $($result | Out-String)"
}
$stackTrace = Join-Path $ProjectRoot "tests\cli\fixtures\stack-trace.jls"
$result = Invoke-Jls @("run", $stackTrace)
if ($result.Exit -ne 1 -or $result.Err -notmatch "em interna\(\)" -or $result.Err -notmatch "em externa\(\)") {
    throw "stack trace JLScript ausente: $($result | Out-String)"
}

$relative = Join-Path $ProjectRoot "tests\cli\fixtures\relative-import\main.jls"
$result = Invoke-Jls @("run", $relative)
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne "42") {
    throw "import relativo falhou: $($result | Out-String)"
}

$unicodeDir = Join-Path $WorkDir "pasta com espaço ação"
New-Item -ItemType Directory -Force -Path $unicodeDir | Out-Null
$unicodeFile = Join-Path $unicodeDir "ola mundo.jls"
[IO.File]::WriteAllText($unicodeFile, "mostrar(`"caminho-ok`")`n", [Text.UTF8Encoding]::new($false))
$result = Invoke-Jls @("run", $unicodeFile)
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne "caminho-ok") {
    throw "caminho com espacos falhou: $($result | Out-String)"
}

$formatFile = Join-Path $WorkDir "formatar.jls"
[IO.File]::WriteAllText($formatFile, "mostrar(`"ok`")   `r`n", [Text.UTF8Encoding]::new($false))
$result = Invoke-Jls @("fmt", "--check", $formatFile)
if ($result.Exit -ne 1) { throw "fmt --check deveria detectar alteracao" }
$result = Invoke-Jls @("fmt", $formatFile)
if ($result.Exit -ne 0) { throw "fmt falhou: $($result | Out-String)" }
$result = Invoke-Jls @("fmt", "--check", $formatFile)
if ($result.Exit -ne 0) { throw "fmt nao e idempotente: $($result | Out-String)" }
$result = Invoke-Jls @("lint", $formatFile)
if ($result.Exit -ne 0) { throw "lint rejeitou fonte valida: $($result | Out-String)" }

$manifest = Join-Path $WorkDir "release-assets.json"
$cache = Join-Path $WorkDir "update-cache.txt"
[IO.File]::WriteAllText($manifest, (@{version=[string]$releaseMetadata.version} | ConvertTo-Json -Compress), [Text.UTF8Encoding]::new($false))
$env:JLS_UPDATE_MANIFEST = $manifest
$env:JLS_UPDATE_CACHE_PATH = $cache
Remove-Item Env:JLS_NO_UPDATE_CHECK -ErrorAction SilentlyContinue
$result = Invoke-Jls @("update", "--background")
if ($result.Exit -ne 0 -or !(Test-Path $cache) -or (Get-Content -Raw $cache) -notmatch "lastCheck=\d+") {
    throw "cache de update em background falhou: $($result | Out-String)"
}
[IO.File]::WriteAllText($cache, "cache-corrompido", [Text.UTF8Encoding]::new($false))
$result = Invoke-Jls @("update", "--background")
if ($result.Exit -ne 0 -or (Get-Content -Raw $cache) -notmatch "latestVersion=") {
    throw "recuperacao do cache corrompido falhou: $($result | Out-String)"
}
$validHash = "a" * 64
$newManifest = '{"version":"9.9.9","platforms":[{"platform":"windows-x64","installer":"JLScript-Setup.exe","url":"https://example.invalid/JLScript-Setup.exe","size":123,"sha256":"' + $validHash + '"}]}'
[IO.File]::WriteAllText($manifest, $newManifest, [Text.UTF8Encoding]::new($false))
$result = Invoke-Jls @("update", "--background")
if ($result.Exit -ne 0 -or (Get-Content -Raw $cache) -notmatch "latestVersion=9.9.9") {
    throw "deteccao de nova versao no cache falhou: $($result | Out-String)"
}
$env:JLS_UPDATE_MANIFEST = Join-Path $WorkDir "offline-manifest-inexistente.json"
$result = Invoke-Jls @("update", "--background")
if ($result.Exit -eq 0) { throw "update offline deveria falhar sem afetar outros comandos" }
$result = Invoke-Jls @("run", $hello)
if ($result.Exit -ne 0 -or $result.Out.Trim() -ne "ola-cli") {
    throw "falha de rede do update afetou jls run: $($result | Out-String)"
}
$env:JLS_UPDATE_MANIFEST = $manifest
$result = Invoke-Jls @("config", "update-check", "off")
if ($result.Exit -ne 0 -or (Get-Content -Raw $env:JLS_CONFIG_PATH) -notmatch "updateCheck=0") {
    throw "config update-check falhou: $($result | Out-String)"
}
$env:JLS_NO_UPDATE_CHECK = "1"

$replInput = @(
    "va x = 10",
    "x",
    "func soma(a, b) {",
    "retorne a + b",
    "}",
    "soma(2, 3)",
    "mostrar(nome_inexistente)",
    "x",
    "sair"
)
$repl = ($replInput | & $Jls --no-color repl 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $repl -notmatch "5\r?\n" -or
    $repl -notmatch "JL001" -or ([regex]::Matches($repl, "10\r?\n").Count -lt 2)) {
    throw "REPL persistente/multiline/recuperacao falhou:`n$repl"
}

Write-Output "professional-cli-ok"
