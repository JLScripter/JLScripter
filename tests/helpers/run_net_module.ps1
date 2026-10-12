param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [int]$Port = 39451
)

$stdout = [System.IO.Path]::GetTempFileName()
$stderr = [System.IO.Path]::GetTempFileName()
try {
    $process = Start-Process -FilePath $Jls -ArgumentList @("--no-color", "run", $Fixture) -PassThru -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $client = $null
    for ($attempt = 0; $attempt -lt 50 -and $null -eq $client; $attempt++) {
        try {
            $candidate = [System.Net.Sockets.TcpClient]::new()
            $candidate.Connect("127.0.0.1", $Port)
            $client = $candidate
        }
        catch {
            if ($candidate) { $candidate.Dispose() }
            Start-Sleep -Milliseconds 50
        }
    }
    if ($null -eq $client) { throw "Servidor TCP JLScript não abriu a porta $Port." }
    try {
        $stream = $client.GetStream()
        $bytes = [System.Text.Encoding]::UTF8.GetBytes("ping-jls")
        $stream.Write($bytes, 0, $bytes.Length)
        $buffer = [byte[]]::new(64)
        $read = $stream.Read($buffer, 0, $buffer.Length)
        $reply = [System.Text.Encoding]::UTF8.GetString($buffer, 0, $read)
        if ($reply -ne "pong-jls") { throw "Resposta TCP incorreta: '$reply'." }
    }
    finally { $client.Dispose() }

    if (-not $process.WaitForExit(10000)) { $process.Kill(); throw "Teste #net não finalizou." }
    $process.WaitForExit()
    $process.Refresh()
    $output = (Get-Content -Raw $stdout) + (Get-Content -Raw $stderr)
    if ($output -match "JL[0-9]{3}") { throw "#net falhou:`n$output" }
    foreach ($expected in @("true", "39451", "ping-jls", "7")) {
        if ($output -notmatch [regex]::Escape($expected)) { throw "Saída ausente: $expected`n$output" }
    }
    Write-Output $output.TrimEnd()
}
finally {
    if (Test-Path -LiteralPath $stdout) { Remove-Item -LiteralPath $stdout -Force }
    if (Test-Path -LiteralPath $stderr) { Remove-Item -LiteralPath $stderr -Force }
}
