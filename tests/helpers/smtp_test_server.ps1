param(
    [Parameter(Mandatory = $true)][int]$Port,
    [Parameter(Mandatory = $true)][string]$ReadyFile,
    [Parameter(Mandatory = $true)][string]$MessageFile
)

$listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, $Port)
$listener.Start()
[System.IO.File]::WriteAllText($ReadyFile, "ready")
try {
    $client = $listener.AcceptTcpClient()
    try {
        $stream = $client.GetStream()
        $reader = [System.IO.StreamReader]::new($stream, [System.Text.Encoding]::ASCII, $false, 4096, $true)
        $writer = [System.IO.StreamWriter]::new($stream, [System.Text.Encoding]::ASCII, 4096, $true)
        $writer.NewLine = "`r`n"
        $writer.AutoFlush = $true
        $writer.WriteLine("220 localhost JLScript SMTP test")
        $data = [System.Text.StringBuilder]::new()
        $readingData = $false
        while ($true) {
            $line = $reader.ReadLine()
            if ($null -eq $line) { break }
            if ($readingData) {
                if ($line -eq ".") {
                    [System.IO.File]::WriteAllText($MessageFile, $data.ToString())
                    $readingData = $false
                    $writer.WriteLine("250 queued")
                } else { [void]$data.AppendLine($line) }
                continue
            }
            if ($line -match "^(EHLO|HELO)") {
                $writer.WriteLine("250-localhost")
                $writer.WriteLine("250 SIZE 1048576")
            } elseif ($line -match "^MAIL FROM:") { $writer.WriteLine("250 ok")
            } elseif ($line -match "^RCPT TO:") { $writer.WriteLine("250 ok")
            } elseif ($line -eq "DATA") { $readingData = $true; $writer.WriteLine("354 end with dot")
            } elseif ($line -eq "QUIT") { $writer.WriteLine("221 bye"); break
            } else { $writer.WriteLine("250 ok") }
        }
    }
    finally { $client.Dispose() }
}
finally { $listener.Stop() }
