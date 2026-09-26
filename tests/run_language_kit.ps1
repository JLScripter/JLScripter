param(
    [Parameter(Mandatory=$true)][string]$Jls,
    [Parameter(Mandatory=$true)][string]$ProjectRoot
)
$ErrorActionPreference = 'Stop'
$work = Join-Path $ProjectRoot 'tests/artifacts/language-kit-e2e'
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'tests/e2e/compiler/program.mini') -Destination $work
Copy-Item -LiteralPath (Join-Path $ProjectRoot 'tests/e2e/compiler/program.mpt') -Destination $work
Push-Location $work
try {
    $build = & $Jls --no-color run (Join-Path $ProjectRoot 'tests/e2e/compiler/build_minilang.jls') 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0) { throw "Language build failed:`n$build" }
    if ($build -notmatch 'READY' -or -not (Test-Path -LiteralPath (Join-Path $work '.jls-languages/Mini.jlc'))) {
        throw "Language definition was not built by #compiler:`n$build"
    }

    $tokens = & $Jls --no-color language inspect Mini (Join-Path $work 'program.mini') --tokens 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $tokens -notmatch 'keyword\s+make' -or $tokens -notmatch 'operator\s+\*') {
        throw "Generated lexer did not tokenize MiniLang:`n$tokens"
    }

    $doctor = & $Jls --no-color language doctor Mini 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $doctor -notmatch 'variables: READY') {
        throw "Language doctor failed:`n$doctor"
    }

    $run = & $Jls --no-color language run Mini (Join-Path $work 'program.mini') 2>&1 | Out-String
    $runLines = @($run.Trim() -split '\r?\n')
    if ($LASTEXITCODE -ne 0 -or $runLines.Count -ne 2 -or $runLines[0] -ne '30' -or $runLines[1] -ne '14') {
        throw "MiniLang bytecode VM or precedence did not produce 30 and 14:`n$run"
    }

    $manualBuild = & $Jls --no-color run (Join-Path $ProjectRoot 'tests/e2e/compiler/build_manual_pt.jls') 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $manualBuild -notmatch 'READY') {
        throw "Portuguese #compilador API failed:`n$manualBuild"
    }
    $manualRun = & $Jls --no-color language run ManualPT (Join-Path $work 'program.mpt') 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $manualRun.Trim() -ne '42') {
        throw "Manual Portuguese language did not execute output 42:`n$manualRun"
    }

    $previousErrorAction = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $unsupported = & $Jls --no-color run (Join-Path $ProjectRoot 'tests/e2e/compiler/build_unsupported.jls') 2>&1 | Out-String
    $unsupportedExit = $LASTEXITCODE
    $ErrorActionPreference = $previousErrorAction
    if ($unsupportedExit -eq 0 -or $unsupported -notmatch 'JL904' -or $unsupported -notmatch 'PLANNED') {
        throw "Unsupported feature was incorrectly advertised as ready:`n$unsupported"
    }

    $locations = & $Jls --no-color run (Join-Path $ProjectRoot 'tests/e2e/compiler/token_locations.jls') 2>&1 | Out-String
    $locationLines = @($locations.Trim() -split '\r?\n')
    if ($LASTEXITCODE -ne 0 -or ($locationLines -join ',') -ne '0,2,7,11') {
        throw "Token source offsets are not exact:`n$locations"
    }
    Write-Output 'LANGUAGE_KIT_E2E_OK lexer parser AST precedence bytecode VM outputs=30,14,42 planned-feature-rejected'
}
finally {
    Pop-Location
}
