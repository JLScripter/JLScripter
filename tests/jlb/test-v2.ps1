$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '../../jlb-v2-example'
foreach ($case in @(@('server.jlb','50'),@('main.jls','50'),@('explicit.jls','42'))) {
    $out = & jls run (Join-Path $root $case[0])
    if ($LASTEXITCODE -ne 0 -or ($out -notcontains $case[1])) { throw "Falha: $($case[0]): $out" }
}
Write-Host 'JLB V2 OK'
