param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [int]$Port = 39212
)

$stdout = [System.IO.Path]::GetTempFileName()
$stderr = [System.IO.Path]::GetTempFileName()
$process = Start-Process -FilePath $Jls -ArgumentList @("run", $Fixture) -PassThru -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError $stderr

function Read-Response([System.IO.Stream]$stream, [bool]$head = $false) {
    $reader = [System.IO.StreamReader]::new($stream, [Text.Encoding]::ASCII, $false, 1024, $true)
    $statusLine = $reader.ReadLine()
    if (-not $statusLine) { throw "Conexão fechada antes da resposta." }
    $headers = @{}
    while (($line = $reader.ReadLine()) -ne "") {
        $index = $line.IndexOf(":")
        if ($index -gt 0) { $headers[$line.Substring(0, $index).Trim().ToLowerInvariant()] = $line.Substring($index + 1).Trim() }
    }
    $body = ""
    if (-not $head -and $headers["transfer-encoding"] -eq "chunked") {
        while ($true) {
            $sizeLine = $reader.ReadLine()
            $size = [Convert]::ToInt32(($sizeLine -split ";")[0], 16)
            if ($size -eq 0) { [void]$reader.ReadLine(); break }
            $chars = New-Object char[] $size
            $read = 0
            while ($read -lt $size) { $read += $reader.Read($chars, $read, $size - $read) }
            $body += -join $chars
            [void]$reader.ReadLine()
        }
    }
    elseif (-not $head -and $headers.ContainsKey("content-length")) {
        $size = [int]$headers["content-length"]
        $chars = New-Object char[] $size
        $read = 0
        while ($read -lt $size) { $n = $reader.Read($chars, $read, $size - $read); if ($n -le 0) { throw "Body incompleto." }; $read += $n }
        $body = -join $chars
    }
    [pscustomobject]@{ Status = [int](($statusLine -split " ")[1]); Headers = $headers; Body = $body }
}

function Send-Raw([string]$raw, [bool]$head = $false) {
    $client = [Net.Sockets.TcpClient]::new("127.0.0.1", $Port)
    try {
        $stream = $client.GetStream(); $stream.ReadTimeout = 5000; $stream.WriteTimeout = 5000
        $bytes = [Text.Encoding]::ASCII.GetBytes($raw); $stream.Write($bytes, 0, $bytes.Length)
        Read-Response $stream $head
    } finally { $client.Dispose() }
}

try {
    $online = $false
    for ($attempt = 0; $attempt -lt 50 -and -not $online; $attempt++) {
        try { $probe = [Net.Sockets.TcpClient]::new("127.0.0.1", $Port); $probe.Dispose(); $online = $true } catch { Start-Sleep -Milliseconds 100 }
    }
    if (-not $online) { throw "Servidor não abriu a porta.`n$(Get-Content $stderr -Raw)" }

    $jsonBody = '{"nome":"Lucas","ativo":true}'
    $json = Send-Raw "POST /json HTTP/1.1`r`nHost: localhost`r`nContent-Type: application/json; charset=utf-8`r`nContent-Length: $($jsonBody.Length)`r`nConnection: close`r`n`r`n$jsonBody"
    if ($json.Status -ne 201 -or ($json.Body | ConvertFrom-Json).nome -ne "Lucas") { throw "JSON request falhou: $($json | ConvertTo-Json -Compress)" }

    $head = Send-Raw "HEAD /a HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n" $true
    if ($head.Status -ne 200 -or $head.Headers["content-length"] -ne "1" -or $head.Body -ne "") { throw "HEAD falhou." }
    $options = Send-Raw "OPTIONS /a HTTP/1.1`r`nHost: localhost`r`nOrigin: http://localhost:5173`r`nAccess-Control-Request-Method: GET`r`nConnection: close`r`n`r`n"
    if ($options.Status -ne 204 -or $options.Headers["allow"] -notmatch "GET" -or $options.Headers["access-control-allow-origin"] -ne "http://localhost:5173") { throw "OPTIONS/CORS falhou." }
    $method = Send-Raw "DELETE /usuarios/42 HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($method.Status -ne 405 -or $method.Headers["allow"] -notmatch "GET") { throw "405 dinâmico falhou." }
    $missing = Send-Raw "GET /inexistente HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($missing.Status -ne 404) { throw "404 falhou." }

    $keep = [Net.Sockets.TcpClient]::new("127.0.0.1", $Port)
    try {
        $stream = $keep.GetStream(); $stream.ReadTimeout = 5000
        foreach ($path in @("/a", "/b")) {
            $bytes = [Text.Encoding]::ASCII.GetBytes("GET $path HTTP/1.1`r`nHost: localhost`r`nConnection: keep-alive`r`n`r`n")
            $stream.Write($bytes, 0, $bytes.Length)
            $response = Read-Response $stream
            if ($response.Status -ne 200 -or $response.Body -ne $path.TrimStart('/').ToUpperInvariant()) { throw "Keep-alive falhou em $path." }
        }
    } finally { $keep.Dispose() }

    $chunked = Send-Raw "POST /echo HTTP/1.1`r`nHost: localhost`r`nTransfer-Encoding: chunked`r`nConnection: close`r`n`r`n5`r`nola, `r`n6`r`nmundo!`r`n0`r`n`r`n"
    if ($chunked.Body -ne "ola, mundo!") { throw "Chunked request falhou: '$($chunked.Body)'" }
    $ambiguous = Send-Raw "POST /echo HTTP/1.1`r`nHost: localhost`r`nContent-Length: 4`r`nTransfer-Encoding: chunked`r`nConnection: close`r`n`r`n0`r`n`r`n"
    if ($ambiguous.Status -ne 400) { throw "CL+TE não foi rejeitado." }

    $boundary = "jls-boundary-123"
    $multipartBody = "--$boundary`r`nContent-Disposition: form-data; name=`"nome`"`r`n`r`nLucas`r`n--$boundary`r`nContent-Disposition: form-data; name=`"arquivo`"; filename=`"../../segredo.txt`"`r`nContent-Type: text/plain`r`n`r`nconteudo-real`r`n--$boundary--`r`n"
    $multipartBytes = [Text.Encoding]::UTF8.GetByteCount($multipartBody)
    $upload = Send-Raw "POST /upload HTTP/1.1`r`nHost: localhost`r`nContent-Type: multipart/form-data; boundary=$boundary`r`nContent-Length: $multipartBytes`r`nConnection: close`r`n`r`n$multipartBody"
    $uploadData = $upload.Body | ConvertFrom-Json
    if ($uploadData.campo -ne "Lucas" -or $uploadData.nome -ne "segredo.txt" -or $uploadData.quantidade -ne 1) { throw "Multipart falhou: $($upload.Body)" }

    $streamed = Send-Raw "GET /stream HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($streamed.Headers["transfer-encoding"] -ne "chunked" -or $streamed.Body -ne "parte-1|parte-2|parte-3") { throw "Streaming falhou." }
    $download = Send-Raw "GET /file HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($download.Status -ne 200 -or $download.Body.Trim() -ne "arquivo-real-jls-api") { throw "File streaming falhou." }
    $blocked = Send-Raw "GET /interrompida HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($blocked.Status -ne 401 -or $blocked.Body -match "nao-deveria") { throw "Interrupção de middleware falhou." }

    $invalidJson = Send-Raw "POST /json HTTP/1.1`r`nHost: localhost`r`nContent-Type: application/json`r`nContent-Length: 1`r`nConnection: close`r`n`r`n{"
    if ($invalidJson.Status -ne 400) { throw "JSON inválido deveria retornar 400, recebeu $($invalidJson.Status)." }
    $invalidChunk = Send-Raw "POST /echo HTTP/1.1`r`nHost: localhost`r`nTransfer-Encoding: chunked`r`nConnection: close`r`n`r`nZ`r`nabc`r`n0`r`n`r`n"
    if ($invalidChunk.Status -ne 400) { throw "Chunk inválido deveria retornar 400." }

    $oversizedBody = Send-Raw "POST /echo HTTP/1.1`r`nHost: localhost`r`nContent-Length: 16777217`r`nConnection: close`r`n`r`n"
    if ($oversizedBody.Status -ne 413) { throw "Body acima do limite deveria retornar 413." }
    $oversizedHeader = Send-Raw ("GET /a HTTP/1.1`r`nHost: localhost`r`nX-Large: " + ("x" * 9000) + "`r`nConnection: close`r`n`r`n")
    if ($oversizedHeader.Status -ne 431) { throw "Header acima do limite deveria retornar 431." }
    $malformed = Send-Raw "GET /a`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($malformed.Status -ne 400) { throw "Request line inválida deveria retornar 400." }

    # Um cliente envia apenas parte dos headers e permanece ocioso. Outro
    # request precisa completar antes do timeout do cliente lento.
    $slow = [Net.Sockets.TcpClient]::new("127.0.0.1", $Port)
    try {
        $slowBytes = [Text.Encoding]::ASCII.GetBytes("GET /a HTTP/1.1`r`nHost: localhost`r`nX-Pending:")
        $slow.GetStream().Write($slowBytes, 0, $slowBytes.Length)
        $watch = [Diagnostics.Stopwatch]::StartNew()
        $fast = Send-Raw "GET /b HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
        $watch.Stop()
        if ($fast.Body -ne "B" -or $watch.ElapsedMilliseconds -ge 3000) { throw "Cliente lento bloqueou outro cliente ($($watch.ElapsedMilliseconds) ms)." }
    } finally { $slow.Dispose() }

    Add-Type -AssemblyName System.Net.Http
    $http = [System.Net.Http.HttpClient]::new()
    try {
        $tasks = 1..12 | ForEach-Object { $http.GetStringAsync("http://127.0.0.1:$Port/usuarios/$($_)?filtro=concorrente") }
        [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]$tasks, 5000)
        for ($i = 0; $i -lt $tasks.Count; $i++) {
            $data = $tasks[$i].Result | ConvertFrom-Json
            if ($data.id -ne [string]($i + 1) -or $data.filtro -ne "concorrente") { throw "Resposta concorrente foi trocada no cliente $($i + 1): recebido id='$($data.id)', filtro='$($data.filtro)'" }
        }
    } finally { $http.Dispose() }

    $shutdown = Send-Raw "GET /shutdown HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"
    if ($shutdown.Status -ne 200 -or -not $process.WaitForExit(5000)) { throw "Shutdown limpo falhou." }
    $serverOutput = Get-Content $stdout -Raw
    if ($serverOutput -notmatch "Exposto na rede local: SIM" -or $serverOutput -notmatch "Rede: http://") { throw "Bind LAN não exibiu exposição e interface real.`n$serverOutput" }
    Write-Output "#api profissional E2E: protocolo, JSON, HEAD, OPTIONS, 404/405, CORS, middleware, keep-alive, chunked, multipart, streaming e concorrencia PASS"
}
finally {
    if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    if ((Test-Path $stderr) -and (Get-Item $stderr).Length -gt 0) { Get-Content $stderr }
    Remove-Item -LiteralPath $stdout, $stderr -Force -ErrorAction SilentlyContinue
}
