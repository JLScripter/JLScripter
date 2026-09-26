param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [int]$Port = 39201
)

$process = Start-Process -FilePath $Jls -ArgumentList @("run", $Fixture) -PassThru -WindowStyle Hidden
try {
    $status = $null
    for ($attempt = 0; $attempt -lt 30 -and $null -eq $status; $attempt++) {
        try {
            $status = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/status" -TimeoutSec 1
        }
        catch {
            Start-Sleep -Milliseconds 100
        }
    }
    if ($null -eq $status -or $status.status -ne "online") {
        throw "Servidor HTTP não respondeu corretamente."
    }
    $shutdown = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/shutdown" -TimeoutSec 2
    if ($shutdown.status -ne "stopping") { throw "Rota de desligamento falhou." }
    if (-not $process.WaitForExit(5000)) { throw "Servidor não encerrou após app.parar()." }
    Write-Output "HTTP status=online; shutdown=stopping; processo encerrado"
}
finally {
    if (-not $process.HasExited) {
        Stop-Process -Id $process.Id -Force
    }
}
