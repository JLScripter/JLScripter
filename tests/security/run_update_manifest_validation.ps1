param([Parameter(Mandatory)][string]$Jls)
$ErrorActionPreference = 'Continue'
$manifest = Join-Path ([IO.Path]::GetTempPath()) ('jls-update-' + [guid]::NewGuid().ToString('N') + '.json')
try {
    '{"version":"99.0.0","platforms":[{"platform":"windows-x64","installer":"evil.exe","url":"http://example.invalid/evil.exe","size":1,"sha256":"00"}]}' | Set-Content $manifest -Encoding utf8
    $old = $env:JLS_UPDATE_MANIFEST
    $env:JLS_UPDATE_MANIFEST = $manifest
    $output = & $Jls --no-color update --check 2>&1
    if ($LASTEXITCODE -eq 0 -or ($output -join "`n") -notmatch 'invalido|incompleto') { throw "Manifesto inseguro nao foi rejeitado: $output" }
    Write-Host '[ok] updater rejeitou HTTP/hash invalido/manifesto incompleto'
} finally {
    $env:JLS_UPDATE_MANIFEST = $old
    Remove-Item $manifest -Force -ErrorAction SilentlyContinue
}
