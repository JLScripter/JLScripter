[CmdletBinding()]
param([Parameter(Mandatory)][string]$Path)
$ErrorActionPreference = 'Stop'
$sig = Get-AuthenticodeSignature -LiteralPath $Path
$sig | Format-List Status,StatusMessage,SignerCertificate,TimeStamperCertificate
if ($sig.Status -ne 'Valid' -or -not $sig.TimeStamperCertificate) { throw 'Assinatura confiavel com timestamp nao confirmada.' }
