param([string]$Exe = '.\build\jls.exe')
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ('jls-dev-' + [guid]::NewGuid())
New-Item -ItemType Directory $root | Out-Null
try {
  [IO.File]::WriteAllText((Join-Path $root 'main.cpp'), 'int main() { return 0; }')
  [IO.File]::WriteAllText((Join-Path $root 'package.json'), '{"name":"test"}')
  $result = & $Exe detectar $root --json | ConvertFrom-Json
  if ($LASTEXITCODE -ne 0 -or $result.files -ne 2) { throw 'detect failed' }
  $result = & $Exe estatisticas $root --json | ConvertFrom-Json
  if ($LASTEXITCODE -ne 0 -or $result.files -ne 2) { throw 'stats failed' }
  & $Exe procurar 'return' $root
  if ($LASTEXITCODE -ne 0) { throw 'grep failed' }
  $file = Join-Path $root 'main.cpp'
  $hash = & $Exe hash $file
  if ($LASTEXITCODE -ne 0 -or $hash -ne (Get-FileHash $file -Algorithm SHA256).Hash) { throw 'hash failed' }
  $result = & $Exe json (Join-Path $root 'package.json') | ConvertFrom-Json
  if ($LASTEXITCODE -ne 0 -or $result.name -ne 'test') { throw 'json failed' }
  & $Exe versao
  if ($LASTEXITCODE -ne 0) { throw 'version alias failed' }
  Write-Host 'Developer smoke tests PASS'
} finally { Remove-Item $root -Recurse -Force }
