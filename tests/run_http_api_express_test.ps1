param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [int]$Port = 39202
)

$stdout = [System.IO.Path]::GetTempFileName()
$stderr = [System.IO.Path]::GetTempFileName()
$process = Start-Process -FilePath $Jls -ArgumentList @("run", $Fixture) -PassThru -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError $stderr
try {
    $online = $false
    for ($attempt = 0; $attempt -lt 40 -and -not $online; $attempt++) {
        try {
            $socket = [System.Net.Sockets.TcpClient]::new()
            $socket.Connect("127.0.0.1", $Port)
            $online = $true
            $socket.Dispose()
        }
        catch {
            Start-Sleep -Milliseconds 100
        }
    }
    if (-not $online) { throw "Servidor #api não abriu a porta $Port.`n$(Get-Content $stderr -Raw)" }

    $payload = "conteudo-real-" + ("x" * 12000)
    $headers = @{ "X-JLS-Test" = "cabecalho-real" }
    $response = Invoke-WebRequest -Uri "http://127.0.0.1:$Port/usuarios/42?filtro=ação%20real" -Method Post -Headers $headers -ContentType "text/plain; charset=utf-8" -Body $payload -SkipHttpErrorCheck -TimeoutSec 5
    if ($response.StatusCode -ne 201) { throw "Status esperado 201; recebido $($response.StatusCode)." }
    $data = $response.Content | ConvertFrom-Json
    if ($data.id -ne "42") { throw "Parâmetro de rota não chegou ao callback." }
    if ($data.filtro -ne "ação real") { throw "Query string UTF-8 não foi decodificada." }
    if ($data.cabecalho -ne "cabecalho-real") { throw "Cabeçalho não chegou ao callback." }
    if ($data.corpo -ne $payload) { throw "Corpo HTTP foi truncado: esperado $($payload.Length), recebido $($data.corpo.Length)." }

    $shutdown = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/shutdown" -TimeoutSec 2
    if ($shutdown.status -ne "stopping") { throw "Rota de desligamento falhou." }
    if (-not $process.WaitForExit(5000)) { throw "Servidor não encerrou após app.parar()." }
    Write-Output "#api E2E: POST=201; param=42; query=UTF-8; body=$($payload.Length) bytes; header=ok"
}
finally {
    if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    Remove-Item -LiteralPath $stdout, $stderr -Force -ErrorAction SilentlyContinue
}
