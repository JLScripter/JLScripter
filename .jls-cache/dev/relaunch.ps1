param(
    [int]$ProcessoId,
    [string]$Root,
    [string]$WorkDir,
    [string]$Argumentos,
    [switch]$Relancar
)
$ErrorActionPreference = 'SilentlyContinue'
while (Get-Process -Id $ProcessoId -ErrorAction SilentlyContinue) { Start-Sleep -Milliseconds 200 }
Start-Sleep -Milliseconds 300
$exeAntigo = Join-Path $Root 'jls.exe'
$exeNovo   = Join-Path $Root 'jls.exe.next'
$exeVelho  = Join-Path $Root 'jls.exe.old'
if (Test-Path -LiteralPath $exeNovo) {
    if (Test-Path -LiteralPath $exeVelho) { Remove-Item -LiteralPath $exeVelho -Force }
    if (Test-Path -LiteralPath $exeAntigo) { Move-Item -LiteralPath $exeAntigo -Destination $exeVelho -Force }
    Move-Item -LiteralPath $exeNovo -Destination $exeAntigo -Force
}
Get-ChildItem -LiteralPath $Root -Filter '*.dll.next' -File | ForEach-Object {
    $destinoDll = Join-Path $Root ($_.Name.Substring(0, $_.Name.Length - 5))
    Move-Item -LiteralPath $_.FullName -Destination $destinoDll -Force
}
$installBin = Join-Path $env:LOCALAPPDATA 'Programs\JLScript\bin'
if (Test-Path -LiteralPath $installBin) {
    Copy-Item -LiteralPath $exeAntigo -Destination (Join-Path $installBin 'jls.exe') -Force
    Get-ChildItem -LiteralPath $Root -Filter '*.dll' -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $installBin $_.Name) -Force
    }
}
if ($Relancar) {
    $argumentosLista = @()
    if ($Argumentos.Trim() -ne '') { $argumentosLista = $Argumentos -split ' ' }
    Start-Process -FilePath $exeAntigo -ArgumentList $argumentosLista -WorkingDirectory $WorkDir
}
