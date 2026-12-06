param([Parameter(Mandatory = $true)][string]$Jls,
      [Parameter(Mandatory = $true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'

# Use the .NET implementation so the check also runs under Windows PowerShell
# when CTest inherits a PowerShell 7 module search path.
function Get-TestSha256([string]$Path) {
    $stream = [IO.File]::OpenRead((Join-Path $ProjectRoot $Path))
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $sha.Dispose() }
    } finally { $stream.Dispose() }
}

Add-Type -AssemblyName System.Net.Http
$httpPortProbe = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$httpPortProbe.Start()
$httpPort = $httpPortProbe.LocalEndpoint.Port
$httpPortProbe.Stop()
$tcp = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$tcp.Start()
$udp = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback, 0))
$savedEnv = @{}
foreach ($name in @('JLS_BYTES_HTTP_PORT', 'JLS_BYTES_TCP_PORT', 'JLS_BYTES_UDP_PORT')) { $savedEnv[$name] = [Environment]::GetEnvironmentVariable($name) }
$env:JLS_BYTES_HTTP_PORT = [string]$httpPort
$env:JLS_BYTES_TCP_PORT = [string]$tcp.LocalEndpoint.Port
$env:JLS_BYTES_UDP_PORT = [string]$udp.Client.LocalEndPoint.Port
$stdout = [IO.Path]::GetTempFileName()
$stderr = [IO.Path]::GetTempFileName()
$tcpOut = [IO.Path]::GetTempFileName()
$tcpErr = [IO.Path]::GetTempFileName()
$server = $null; $clientProcess = $null; $http = $null; $peer = $null; $idle = $null
Push-Location -LiteralPath $ProjectRoot
try {
    [void][IO.Directory]::CreateDirectory((Join-Path $ProjectRoot 'tests/build/bytes-real'))
    $server = Start-Process -FilePath $Jls -ArgumentList @('--no-color', 'run', 'tests/e2e/runtime/bytes_http_server.jls') -WorkingDirectory $ProjectRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    # Keep the kernel handle while the child is alive. Windows PowerShell can
    # otherwise collect a null ExitCode even after WaitForExit reports success.
    $null = $server.Handle
    $http = [Net.Http.HttpClient]::new()
    $http.Timeout = [TimeSpan]::FromSeconds(5)
    $base = "http://127.0.0.1:$httpPort"
    $online = $false
    for ($attempt = 0; $attempt -lt 40; $attempt++) {
        try {
            $probe = $http.GetByteArrayAsync("$base/png").GetAwaiter().GetResult()
            $online = $true; break
        } catch {
            if ($server.HasExited) { throw "Servidor BYTES encerrou: $(Get-Content -LiteralPath $stderr -Raw)" }
            Start-Sleep -Milliseconds 100
        }
    }
    if (-not $online) { throw 'Servidor BYTES nao iniciou.' }
    try {
        $ErrorActionPreference = 'Continue'
        $output = (& $Jls --no-color run tests/e2e/runtime/bytes_http_client.jls 2>&1 | Out-String)
    } finally { $ErrorActionPreference = 'Stop' }
    if ($LASTEXITCODE -ne 0 -or $output -notmatch 'BYTES_HTTP_CLIENT_OK') { throw "Cliente HTTP BYTES falhou: $output" }
    $original = Get-TestSha256 'tests/assets/jlscript-vscode-real.png'
    if ((Get-TestSha256 'tests/build/bytes-real/http.png') -ne $original) { throw 'PNG HTTP alterado.' }
    $form = [Net.Http.MultipartFormDataContent]::new()
    try {
        $payload = [IO.File]::ReadAllBytes((Join-Path $ProjectRoot 'tests/assets/jlscript-vscode-real.png'))
        $form.Add([Net.Http.ByteArrayContent]::new($payload), 'image', 'real.png')
        $reply = $http.PostAsync("$base/upload", $form).GetAwaiter().GetResult()
        try { if ($reply.Content.ReadAsStringAsync().GetAwaiter().GetResult() -ne 'UPLOAD_BYTES_OK') { throw 'Upload BYTES falhou.' } }
        finally { $reply.Dispose() }
    } finally { $form.Dispose() }
    if ((Get-TestSha256 'tests/build/bytes-real/upload.png') -ne $original) { throw 'Upload PNG alterado.' }
    $idle = [Net.Sockets.TcpClient]::new('127.0.0.1', $httpPort)
    $partial = [Text.Encoding]::ASCII.GetBytes("GET /png HTTP/1.1" + [char]13 + [char]10)
    $idle.GetStream().Write($partial, 0, $partial.Length)
    try { $shutdownBody = $http.GetStringAsync("$base/shutdown").GetAwaiter().GetResult() }
    catch { throw "Resposta de shutdown HTTP falhou: $_ $(Get-Content -LiteralPath $stderr -Raw)" }
    if ($shutdownBody -cne 'stopping') { throw "Resposta de shutdown HTTP incompleta: $shutdownBody" }
    if (-not $server.WaitForExit(5000)) { throw 'Servidor HTTP permaneceu vivo apos responder ao shutdown.' }
    if ($server.ExitCode -ne 0) { throw "Shutdown HTTP terminou com codigo $($server.ExitCode): $(Get-Content -LiteralPath $stderr -Raw)" }
    # TCP and UDP peers are real OS sockets, separate from the JLS process.
    $accept = $tcp.AcceptTcpClientAsync()
    $datagram = $udp.ReceiveAsync()
    $clientProcess = Start-Process -FilePath $Jls -ArgumentList @('--no-color', 'run', 'tests/e2e/runtime/bytes_tcp_client.jls') -WorkingDirectory $ProjectRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput $tcpOut -RedirectStandardError $tcpErr
    $null = $clientProcess.Handle
    if (-not $accept.Wait(5000)) { throw 'Cliente TCP nao conectou.' }
    $peer = $accept.Result
    $stream = $peer.GetStream(); $stream.ReadTimeout = 5000; $stream.WriteTimeout = 5000
    $buffer = New-Object byte[] 4
    $count = 0
    while ($count -lt 4) {
        $n = $stream.Read($buffer, $count, 4 - $count)
        if ($n -le 0) { throw 'TCP fechou antes dos bytes.' }
        $count += $n
    }
    if ([BitConverter]::ToString($buffer) -ne '00-FF-80-41') { throw 'TCP envia bytes incorretos.' }
    $stream.Write($buffer, 0, 4)
    $peer.Dispose(); $peer = $null
    if (-not $datagram.Wait(5000) -or [BitConverter]::ToString($datagram.Result.Buffer) -ne '00-FF-80-41') { throw 'UDP BYTES incorreto.' }
    if (-not $clientProcess.WaitForExit(5000) -or $clientProcess.ExitCode -ne 0 -or (Get-Content -LiteralPath $tcpOut -Raw) -notmatch 'BYTES_TCP_UDP_OK') {
        throw "TCP/UDP JLS falhou: $(Get-Content -LiteralPath $tcpErr -Raw)"
    }
    # Confirm clean close released the listening port, without killing strangers.
    $release = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, $httpPort)
    try { $release.Start() } finally { $release.Stop() }
    Write-Output 'BYTES_NETWORK_OK: HTTP PNG, POST NUL/FF, upload, TCP, UDP, shutdown e porta liberada.'
} finally {
    if ($idle) { $idle.Dispose() }
    if ($peer) { $peer.Dispose() }
    if ($http) { $http.Dispose() }
    $tcp.Stop(); $udp.Dispose()
    foreach ($process in @($server, $clientProcess)) {
        if ($process -and -not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    }
    foreach ($name in $savedEnv.Keys) { [Environment]::SetEnvironmentVariable($name, $savedEnv[$name]) }
    Remove-Item -LiteralPath $stdout, $stderr, $tcpOut, $tcpErr -Force -ErrorAction SilentlyContinue
    Pop-Location
}
