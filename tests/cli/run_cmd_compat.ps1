param(
    [Parameter(Mandatory = $true)][string]$Batch,
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$Fixture
)

& cmd.exe /d /c $Batch $Jls $Fixture
exit $LASTEXITCODE
