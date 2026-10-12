param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture
)

$timer = [System.Diagnostics.Stopwatch]::StartNew()
$output = (& $Jls --no-color run $Fixture 2>&1 | Out-String)
$timer.Stop()
if ($LASTEXITCODE -ne 0) { throw "#thread falhou:`n$output" }
foreach ($expected in @("isolada-ok", "t1", "t2", "true", "timeout-ok")) {
    if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
}
if ($output -match "TIMEOUT_INCORRETO") { throw "thread.wait(0 ms) não respeitou o timeout." }
if ($timer.ElapsedMilliseconds -ge 2500) {
    throw "As duas tarefas não executaram em paralelo ($($timer.ElapsedMilliseconds) ms)."
}
Write-Output $output.TrimEnd()
Write-Output "paralelo-ms=$($timer.ElapsedMilliseconds)"
