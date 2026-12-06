param([string]$Jls = "jls")
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot/../../..").Path
$example = Join-Path $root "webassembly/examples/universal-app"
$work = Join-Path ([IO.Path]::GetTempPath()) ("jls-wasm-test-" + [guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work | Out-Null
try {
    Get-ChildItem -LiteralPath $example -Force | Where-Object { $_.Name -notin @('dist', '.jls-wasm-stage', '.jls') } |
        Copy-Item -Destination $work -Recurse
    Push-Location $work
    try {
        & $Jls dist server.jlb --target wasm --pwa
        if ($LASTEXITCODE -ne 0) { throw "DIST failed" }
        foreach ($file in @("example.wasm","index.html","loader.js","manifest.json","assets/style.css","manifest.webmanifest","service-worker.js","pwa-icon-192.png","pwa-icon-512.png","build-report.json")) {
            if (!(Test-Path (Join-Path dist $file))) { throw "Missing $file" }
        }
        $bytes = [IO.File]::ReadAllBytes((Join-Path $work "dist/example.wasm"))
        if ($bytes.Length -lt 8 -or $bytes[0] -ne 0 -or $bytes[1] -ne 97 -or $bytes[2] -ne 115 -or $bytes[3] -ne 109) { throw "Invalid WASM" }
        if (Get-Command node -ErrorAction SilentlyContinue) {
            & node "$PSScriptRoot/wasm_ui_host_test.cjs" "$work/dist"
            if ($LASTEXITCODE -ne 0) { throw "WASM host test failed" }
        } else { Write-Host "Node ausente: somente teste de arquivos executado (Node e opcional para DIST)." }
    } finally { Pop-Location }
} finally { Remove-Item $work -Recurse -Force }
