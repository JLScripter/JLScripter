param([Parameter(Mandatory)][string]$Decoder,[Parameter(Mandatory)][string]$ProjectRoot)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $ProjectRoot).Path
$work=[IO.Path]::GetFullPath((Join-Path $root ('artifacts\ui-bitmap\'+[guid]::NewGuid().ToString('N'))))
if(-not $work.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid fixture directory'}
New-Item -ItemType Directory -Path $work -Force | Out-Null
Add-Type -AssemblyName System.Drawing
$bitmap=[Drawing.Bitmap]::new(3,2)
try {
    $bitmap.SetPixel(0,0,[Drawing.Color]::Red)
    $bitmap.Save((Join-Path $work 'real.jpg'),[Drawing.Imaging.ImageFormat]::Jpeg)
    $bitmap.Save((Join-Path $work 'real.bmp'),[Drawing.Imaging.ImageFormat]::Bmp)
} finally {$bitmap.Dispose()}
& $Decoder (Join-Path $root 'tests\assets\jlscript-vscode-real.png') (Join-Path $work 'real.jpg') (Join-Path $work 'real.bmp')
if($LASTEXITCODE -ne 0){throw 'Real UI decoder failed'}
