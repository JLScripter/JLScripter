param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
$work = Join-Path $ProjectRoot ('tests/artifacts/windows-target-project/run-' + [Guid]::NewGuid().ToString('N'))
$resolvedRoot = [IO.Path]::GetFullPath($ProjectRoot)
$resolvedWork = [IO.Path]::GetFullPath($work)
if (-not $resolvedWork.StartsWith((Join-Path $resolvedRoot 'tests/artifacts') + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe target build test path' }
# A previous packaged application may still be open. Never delete its runtime
# or terminate it to prepare a new test; each run owns a fresh directory.
New-Item -ItemType Directory -Path (Join-Path $resolvedWork 'assets') -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'tests/e2e/compiler/native_build_simple.jls') -Destination (Join-Path $resolvedWork 'app.jls')
Set-Content -LiteralPath (Join-Path $resolvedWork 'assets/prova.txt') -Value 'asset-real' -Encoding utf8
Set-Content -LiteralPath (Join-Path $resolvedWork 'jls.project') -Encoding utf8 -Value @'
name = "Pacote UI"
entry = "app.jls"
version = "1.0.0"
device = "desktop"
target = "windows"
orientation = "landscape"
'@
Push-Location $resolvedWork
try { $output = & $Jls --no-color build --release 2>&1 | Out-String }
finally { Pop-Location }
if ($LASTEXITCODE -ne 0) { throw "Windows target build failed: $output" }
$dist = Join-Path $resolvedWork 'dist/windows/PacoteUI'
$exe = Join-Path $dist 'PacoteUI.exe'
foreach ($required in @($exe, (Join-Path $dist 'app.jls'), (Join-Path $dist 'jls.app'), (Join-Path $dist 'assets/prova.txt'))) {
    if (-not (Test-Path -LiteralPath $required)) { throw "Missing packaged file: $required" }
}
$runtimeOutput = & $exe 2>&1 | Out-String
if ($LASTEXITCODE -ne 0 -or $runtimeOutput.Trim() -ne '5') { throw "Packaged application did not execute independently: $runtimeOutput" }
Write-Output 'WINDOWS_TARGET_BUILD_REAL_OK'
