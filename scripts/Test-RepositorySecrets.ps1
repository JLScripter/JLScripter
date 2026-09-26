[CmdletBinding()]
param([string]$ProjectRoot)
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent $PSScriptRoot
}

$root = (Resolve-Path $ProjectRoot).Path
$excluded = @('node_modules','.git','.pytest_cache','.jls-cache','dist','output')
$files = Get-ChildItem $root -File -Recurse | Where-Object {
    $parts = $_.FullName.Substring($root.Length).Split([IO.Path]::DirectorySeparatorChar, [StringSplitOptions]::RemoveEmptyEntries)
    -not ($parts | Where-Object { $excluded -contains $_ -or $_ -like 'build*' })
}
$forbiddenExtensions = @('.pfx','.p12','.p8','.key')
$bad = @($files | Where-Object { $forbiddenExtensions -contains $_.Extension.ToLowerInvariant() })
$markers = 'BEGIN (RSA |EC |OPENSSH )?PRIVATE KEY|AKIA[0-9A-Z]{16}'
$textExtensions = @('.cpp','.c','.hpp','.h','.js','.mjs','.ts','.py','.ps1','.yml','.yaml','.json','.md','.txt','.jls','.iss','.cmake','.in','.bat')
foreach ($file in $files | Where-Object { $_.Length -lt 2MB -and $textExtensions -contains $_.Extension.ToLowerInvariant() }) {
    if (Select-String -LiteralPath $file.FullName -Pattern $markers -Quiet -ErrorAction SilentlyContinue) { $bad += $file }
}
if ($bad.Count) { throw "Possiveis segredos privados encontrados:`n$($bad.FullName -join "`n")" }
Write-Host '[ok] Nenhum PFX/private key/token AWS detectado nos arquivos versionaveis.'
