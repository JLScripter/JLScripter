param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$ServerScript,
    [Parameter(Mandatory = $true)][string]$ProjectRoot,
    [int]$Port = 39461
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/email-module"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { throw "Diretório temporário fora do projeto." }
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
$null = New-Item -ItemType Directory -Path $temporary -Force
$ready = Join-Path $temporary "ready.txt"
$message = Join-Path $temporary "message.eml"
$realImage = Join-Path $root "tests/assets/jlscript-vscode-real.png"
$artifactDirectory = Join-Path $root "tests/artifacts/library-audit"
[System.IO.File]::WriteAllText((Join-Path $temporary "anexo.txt"), "conteudo-anexo")
if (-not (Test-Path -LiteralPath $realImage)) { throw "Imagem real de auditoria não encontrada: $realImage" }
$server = $null
try {
    $server = Start-Process powershell.exe -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $ServerScript, "-Port", $Port, "-ReadyFile", $ready, "-MessageFile", $message) -PassThru -WindowStyle Hidden
    for ($i = 0; $i -lt 100 -and -not (Test-Path -LiteralPath $ready); $i++) { Start-Sleep -Milliseconds 50 }
    if (-not (Test-Path -LiteralPath $ready)) { throw "Servidor SMTP local não iniciou." }
    Push-Location $root
    try { $output = (& $Jls --no-color run $Fixture 2>&1 | Out-String) }
    finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "#email falhou:`n$output" }
    if ($output -notmatch "true") { throw "Envio SMTP não confirmou sucesso:`n$output" }
    if (-not $server.WaitForExit(10000)) { $server.Kill(); throw "Servidor SMTP local não finalizou." }
    if (-not (Test-Path -LiteralPath $message)) { throw "Servidor SMTP não recebeu a mensagem." }
    $eml = Get-Content -Raw $message
    foreach ($expected in @("Subject: Teste JLScript", "Y29udGV1ZG8tYW5leG8=", "text/html", "jlscript-vscode-real.png")) {
        if ($eml -notmatch [regex]::Escape($expected)) { throw "Mensagem MIME não contém: $expected`n$eml" }
    }
    $imageBase64 = [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($realImage))
    $normalizedMessage = $eml -replace '\s', ''
    if (-not $normalizedMessage.Contains($imageBase64)) {
        throw "O conteúdo binário completo da imagem não chegou no e-mail MIME."
    }
    $null = New-Item -ItemType Directory -Path $artifactDirectory -Force
    Copy-Item -LiteralPath $message -Destination (Join-Path $artifactDirectory "email-real-com-imagem.eml") -Force
    Write-Output $output.TrimEnd()
    Write-Output "smtp-local-mime-imagem-real-ok"
}
finally {
    if ($server -and -not $server.HasExited) { $server.Kill() }
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
