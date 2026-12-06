[CmdletBinding()]
param([Parameter(Mandatory)][string]$Path)
$ErrorActionPreference = 'Stop'
$file = Get-Item -LiteralPath $Path
foreach ($algorithm in @('SHA256','SHA512')) {
 $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm $algorithm).Hash.ToLowerInvariant()
 "$hash  $($file.Name)" | Set-Content -LiteralPath ($file.FullName + '.' + $algorithm.ToLowerInvariant()) -Encoding ascii
}
