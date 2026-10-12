param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$Expected,
    [string]$AdbPath = ""
)

$previousAdbPath = $env:JLS_ADB_PATH
try {
    if ($AdbPath) { $env:JLS_ADB_PATH = $AdbPath }
    $output = (& $Jls run $Fixture 2>&1 | Out-String)
    $exitCode = $LASTEXITCODE
    if ($exitCode -eq 0) {
        Write-Error "O runtime deveria retornar falha, mas retornou 0.`n$output"
        exit 1
    }
    if ($output -notmatch $Expected) {
        Write-Error "Mensagem esperada não encontrada.`n$output"
        exit 1
    }
    Write-Output $output.TrimEnd()
}
finally {
    $env:JLS_ADB_PATH = $previousAdbPath
}
