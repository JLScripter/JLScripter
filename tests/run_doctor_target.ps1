param([Parameter(Mandatory=$true)][string]$Jls, [Parameter(Mandatory=$true)][string]$Target)
$output = & $Jls --no-color doctor $Target 2>&1 | Out-String
$code = $LASTEXITCODE
if ($output -notmatch [regex]::Escape($Target)) { throw "Doctor did not identify target ${Target}: $output" }
if ($output -notmatch 'Ready|Missing toolchain|planned|detected') { throw "Doctor did not report an honest status: $output" }
if ($code -ne 0 -and $output -notmatch 'Missing toolchain|planned') { throw "Doctor failed without a missing/planned status: $output" }
Write-Output "DOCTOR_TARGET_OK $Target code=$code"
