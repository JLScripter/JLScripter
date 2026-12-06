[CmdletBinding()]
param([ValidateSet('Development','Release')][string]$Mode = 'Development', [string]$CertificateThumbprint, [string]$SignToolPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$v = Get-Content (Join-Path $root 'version.json') -Raw | ConvertFrom-Json
$c = Get-Content (Join-Path $root 'config/signing.json') -Raw | ConvertFrom-Json
if ($Mode -eq 'Development' -and -not $CertificateThumbprint) { $CertificateThumbprint = $c.windows.developmentThumbprint }
if ($CertificateThumbprint -notmatch '^[A-Fa-f0-9]{40}$') { throw 'Informe o thumbprint do certificado.' }
$cert = Get-Item "Cert:\CurrentUser\My\$CertificateThumbprint"
if (-not $cert.HasPrivateKey -or $cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)) { throw 'Certificado indisponivel ou expirado.' }
if ($Mode -eq 'Release' -and $cert.Subject -eq $cert.Issuer) { throw 'Certificado autoassinado nao permitido em Release.' }
if (-not $SignToolPath) {
 $SignToolPath = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue | Where-Object { $_.Directory.Name -eq 'x64' } | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $SignToolPath -or -not (Test-Path -LiteralPath $SignToolPath)) { throw 'SignTool nao encontrado.' }
$name = "JLScript-$($v.version)-windows-x64-setup.exe"
$source = Join-Path $root "output/$name"
if (-not (Test-Path -LiteralPath $source)) { throw 'Compile o instalador primeiro.' }
$dir = Join-Path $root "output/$($Mode.ToLowerInvariant())"
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$dest = Join-Path $dir $name
$tmp = Join-Path $dir ([guid]::NewGuid().ToString() + '.exe')
try {
 Copy-Item -LiteralPath $source -Destination $tmp
 & $SignToolPath sign /fd SHA256 /sha1 $CertificateThumbprint /tr $c.windows.timestampUrl /td SHA256 /v $tmp
 if ($LASTEXITCODE -ne 0) { throw 'Falha na assinatura.' }
 $sig = Get-AuthenticodeSignature -LiteralPath $tmp
 if ($sig.SignerCertificate.Thumbprint -ne $CertificateThumbprint -or -not $sig.TimeStamperCertificate) { throw 'Certificado ou timestamp divergente.' }
 & $SignToolPath verify /pa /v $tmp
 $verify = $LASTEXITCODE
 if ($Mode -eq 'Release' -and ($verify -ne 0 -or $sig.Status -ne 'Valid')) { throw 'Release bloqueada: assinatura sem confianca.' }
 if ($Mode -eq 'Development' -and $verify -ne 0) { Write-Warning 'Verificacao de confianca falhou. Artefato exclusivo para testes, nao publicar.' }
 Move-Item -LiteralPath $tmp -Destination $dest -Force
 & (Join-Path $PSScriptRoot 'Generate-Checksums.ps1') -Path $dest
 Write-Host "Artefato: $dest"
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force } }
