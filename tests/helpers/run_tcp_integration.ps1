param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][int]$Port,
    [Parameter(Mandatory = $true)][string]$Expected
)

$listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, $Port)
try {
    $listener.Start()
    $accept = $listener.AcceptTcpClientAsync()
    $output = (& $Jls run $Fixture 2>&1 | Out-String)
    if ($output -notmatch $Expected) {
        Write-Error "Saída inesperada:`n$output"
        exit 1
    }
    Write-Output $output.TrimEnd()
}
finally {
    $listener.Stop()
}
