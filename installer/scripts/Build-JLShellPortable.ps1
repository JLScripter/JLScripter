[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = (Resolve-Path -LiteralPath $Executable).Path
$version = (& $exe --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $version -notmatch '^JLShell (\d+\.\d+\.\d+(?:[-+.][A-Za-z0-9.-]+)?)$') {
    throw 'Forneca um executavel JLShell compilado.'
}
$id = $Matches[1]
$out = [IO.Path]::GetFullPath($OutputDirectory)
$stage = Join-Path $out ('JLShell-' + $id + '-windows-portable')
$archive = $stage + '.zip'
$null = New-Item -ItemType Directory -Path $stage -Force
Copy-Item -LiteralPath $exe -Destination (Join-Path $stage 'jlshell.exe') -Force
Copy-Item -LiteralPath (Join-Path $root 'docs/JLSHELL_INDEPENDENTE.md') -Destination (Join-Path $stage 'README.md') -Force
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $stage 'LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Install-JLShell.ps1') -Destination $stage -Force
Copy-Item -LiteralPath (Join-Path $root 'installer/windows/jlshell.profile') -Destination $stage -Force
(Get-FileHash -LiteralPath (Join-Path $stage 'jlshell.exe') -Algorithm SHA256).Hash |
    Set-Content -LiteralPath (Join-Path $stage 'jlshell.sha256') -Encoding ASCII
$contents = @('jlshell.exe','README.md','LICENSE.txt','Install-JLShell.ps1','jlshell.profile','jlshell.sha256') |
    ForEach-Object { Join-Path $stage $_ }
Compress-Archive -LiteralPath $contents -DestinationPath $archive -Force
(Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash | Set-Content -LiteralPath ($archive + '.sha256') -Encoding ASCII
Write-Output $archive

