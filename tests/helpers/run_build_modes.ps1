param(
    [Parameter(Mandatory = $true)][string]$Jls,
    [Parameter(Mandatory = $true)][string]$SimpleFixture,
    [Parameter(Mandatory = $true)][string]$ModuleFixture,
    [Parameter(Mandatory = $true)][string]$StyleFixture,
    [Parameter(Mandatory = $true)][string]$UiFixture,
    [Parameter(Mandatory = $true)][string]$ProjectRoot
)

$root = [System.IO.Path]::GetFullPath($ProjectRoot)
$temporary = [System.IO.Path]::GetFullPath((Join-Path $root "tests/build/build-modes"))
if (-not $temporary.StartsWith($root, [System.StringComparison]::OrdinalIgnoreCase)) { throw "Diretório temporário fora do projeto." }
if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
try {
    $null = New-Item -ItemType Directory -Path $temporary -Force
    $simple = Join-Path $temporary "simple.jls"
    $module = Join-Path $temporary "module.jls"
    $style = Join-Path $temporary "style.jls"
    $ui = Join-Path $temporary "ui.jls"
    Copy-Item -LiteralPath $SimpleFixture -Destination $simple
    Copy-Item -LiteralPath $ModuleFixture -Destination $module
    Copy-Item -LiteralPath $StyleFixture -Destination $style
    Copy-Item -LiteralPath $UiFixture -Destination $ui

    $build = (& $Jls --no-color build $simple 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "Build nativo básico falhou:`n$build" }
    $exe = Join-Path $temporary "build/simple.exe"
    if (-not (Test-Path -LiteralPath $exe)) { throw "Executável nativo não foi criado." }
    $nativeOutput = (& $exe 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0 -or $nativeOutput -notmatch "5") { throw "Executável nativo retornou saída incorreta:`n$nativeOutput" }

    $unsupported = (& $Jls --no-color build $module 2>&1 | Out-String)
    if ($LASTEXITCODE -eq 0 -or $unsupported -notmatch "runtime JLScript") {
        throw "Build deveria rejeitar módulo sem gerar executável incompleto:`n$unsupported"
    }

    $bytecode = (& $Jls --no-color compile $module 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "Compilação bytecode falhou:`n$bytecode" }
    $jlb = Join-Path $temporary "build/module.jlb"
    if (-not (Test-Path -LiteralPath $jlb)) { throw "Bytecode não foi criado." }
    $instructions = Get-Content -Raw $jlb
    foreach ($expected in @("IMPORT #fs", "METHOD_CALL_EXPRESSION escrever", "NAMED_ARGUMENT caminho", "NAMED_ARGUMENT conteudo")) {
        if ($instructions -notmatch [regex]::Escape($expected)) { throw "Bytecode perdeu instrução: $expected`n$instructions" }
    }
    $styleBytecode = (& $Jls --no-color compile $style 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "Compilação bytecode de #style falhou:`n$styleBytecode" }
    $styleJlb = Join-Path $temporary "build/style.jlb"
    if (-not (Test-Path -LiteralPath $styleJlb)) { throw "Bytecode de #style não foi criado." }
    $styleInstructions = Get-Content -Raw $styleJlb
    foreach ($expected in @("IMPORT #style", "CALL_EXPRESSION", "METHOD_CALL_EXPRESSION juntar")) {
        if ($styleInstructions -notmatch [regex]::Escape($expected)) { throw "Bytecode de #style perdeu instrução: $expected`n$styleInstructions" }
    }
    $styleUnsupported = (& $Jls --no-color build $style 2>&1 | Out-String)
    if ($LASTEXITCODE -eq 0 -or $styleUnsupported -notmatch "runtime JLScript") {
        throw "Build nativo deveria rejeitar #style sem gerar executável incompleto:`n$styleUnsupported"
    }
    $uiBytecode = (& $Jls --no-color compile $ui 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "Compilação bytecode de #ui falhou:`n$uiBytecode" }
    $uiJlb = Join-Path $temporary "build/ui.jlb"
    if (-not (Test-Path -LiteralPath $uiJlb)) { throw "Bytecode de #ui não foi criado." }
    $uiInstructions = Get-Content -Raw $uiJlb
    foreach ($expected in @("IMPORT #ui", "UI_ELEMENT root", "UI_ELEMENT main", "UI_ELEMENT input", "UI_ELEMENT button", "UI_ATTRIBUTE class", "STYLE_LENGTH px", "STYLE_LENGTH %")) {
        if ($uiInstructions -notmatch [regex]::Escape($expected)) { throw "Bytecode perdeu instrução: $expected`n$uiInstructions" }
    }
    $uiUnsupported = (& $Jls --no-color build $ui 2>&1 | Out-String)
    if ($LASTEXITCODE -eq 0 -or $uiUnsupported -notmatch "runtime JLScript") {
        throw "Build nativo deveria rejeitar #ui sem gerar executável incompleto:`n$uiUnsupported"
    }
    Write-Output "native-build-ok"
    Write-Output "module-build-rejected-safely"
    Write-Output "bytecode-imports-ok"
    Write-Output "style-bytecode-and-build-gate-ok"
    Write-Output "ui-bytecode-and-build-gate-ok"
}
finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Recurse -Force }
}
