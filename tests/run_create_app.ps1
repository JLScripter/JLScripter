param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
$base = Join-Path $ProjectRoot 'tests/artifacts/create-app'
$app = Join-Path $base 'AgendaReal'
$resolvedRoot = [IO.Path]::GetFullPath($ProjectRoot)
$resolvedBase = [IO.Path]::GetFullPath($base)
if (-not $resolvedBase.StartsWith((Join-Path $resolvedRoot 'tests/artifacts'), [StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe create app test path' }
if (Test-Path -LiteralPath $resolvedBase) { Remove-Item -LiteralPath $resolvedBase -Recurse -Force }
New-Item -ItemType Directory -Path $resolvedBase -Force | Out-Null
try {
 Push-Location $resolvedBase
 try { $created = & $Jls --no-color create app AgendaReal 2>&1 | Out-String }
 finally { Pop-Location }
 if ($LASTEXITCODE -ne 0) { throw "create app failed: $created" }
 foreach ($required in @('app.jls','jls.project','README.md','LICENSE','.gitignore','assets')) {
   if (-not (Test-Path -LiteralPath (Join-Path $app $required))) { throw "Missing generated item: $required" }
 }
 $manifest = Get-Content -LiteralPath (Join-Path $app 'jls.project') -Raw
 if ($manifest -notmatch 'target = "windows"' -or $manifest -notmatch 'entry = "app.jls"') { throw "Invalid generated manifest: $manifest" }
 Push-Location $app
 try { $built = & $Jls --no-color build --release 2>&1 | Out-String }
 finally { Pop-Location }
 if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $app 'dist/windows/AgendaReal/AgendaReal.exe'))) { throw "Generated app did not build: $built" }
 Push-Location $app
 try { $cleaned = & $Jls --no-color clean --all 2>&1 | Out-String }
 finally { Pop-Location }
 if ($LASTEXITCODE -ne 0 -or (Test-Path -LiteralPath (Join-Path $app 'dist')) -or -not (Test-Path -LiteralPath (Join-Path $app 'app.jls'))) { throw "clean --all invalid: $cleaned" }
 Write-Output 'CREATE_APP_BUILD_CLEAN_REAL_OK'
} finally {
 if (Test-Path -LiteralPath $resolvedBase) {
   for ($attempt = 1; $attempt -le 10; $attempt++) {
     try { Remove-Item -LiteralPath $resolvedBase -Recurse -Force -ErrorAction Stop; break }
     catch { if ($attempt -eq 10) { throw }; Start-Sleep -Milliseconds 200 }
   }
 }
}
