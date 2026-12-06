param([string]$Compiler = "$PSScriptRoot/bin/jls-wasm-compile.exe", [string]$Clang = "clang")
$ErrorActionPreference = 'Stop'
if (!(Test-Path $Compiler)) { throw 'Compile primeiro o frontend C++ (build-compiler.sh, ambiente MSYS2 com OpenSSL).' }
$temp = Join-Path ([System.IO.Path]::GetTempPath()) ("jls-" + [guid]::NewGuid() + '.c')
try {
    & $Compiler "$PSScriptRoot/example.jls" $temp
    if ($LASTEXITCODE -ne 0) { throw 'Falha no frontend JLScript' }
    & $Clang --target=wasm32 -nostdlib '-Wl,--no-entry' '-Wl,--export=jls_run' '-Wl,--allow-undefined' -O2 $temp -o "$PSScriptRoot/example.wasm"
    if ($LASTEXITCODE -ne 0) { throw 'Falha na compilacao WASM' }
} finally { Remove-Item $temp -ErrorAction SilentlyContinue }
