<#
.SYNOPSIS
    Runs the fldata unit tests (the data-file parser, the jump graph, markets, routes, search).

.DESCRIPTION
    Runs build\x86\bin\<Config>\fldata_tests.exe, which scripts\build.ps1 produces.

    Without -GameDir only the tests on the small hand-made install in tests\fixtures run; the
    full-data tests report themselves as skipped. With -GameDir they also run against that
    install. Nothing is written to it: every file is opened for reading only.

.EXAMPLE
    .\scripts\run-unit-tests.ps1
    .\scripts\run-unit-tests.ps1 -GameDir 'C:\Games\Freelancer HD Edition'
    .\scripts\run-unit-tests.ps1 -Filter routes
#>
[CmdletBinding()]
param(
    [string]$GameDir,
    # With -GameDir: the folder that holds that install's single-player saves (read only), for
    # the one test that reads a real save game.
    [string]$SaveDir,
    [string]$Filter,
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "build\x86\bin\$Config\fldata_tests.exe"
if (-not (Test-Path $exe)) {
    throw "$exe is missing. Run scripts\build.ps1 first."
}

$before = $env:FLHDE_DIR
$beforeSaves = $env:FLHDE_SAVES
try {
    if ($GameDir) {
        if (-not (Test-Path (Join-Path $GameDir 'EXE\freelancer.ini'))) {
            throw "'$GameDir' does not look like an install: EXE\freelancer.ini is missing."
        }
        $env:FLHDE_DIR = (Resolve-Path $GameDir).Path
    } else {
        Remove-Item Env:FLHDE_DIR -ErrorAction SilentlyContinue
    }
    if ($SaveDir) {
        if (-not (Test-Path $SaveDir)) { throw "'$SaveDir' does not exist." }
        $env:FLHDE_SAVES = (Resolve-Path $SaveDir).Path
    } else {
        Remove-Item Env:FLHDE_SAVES -ErrorAction SilentlyContinue
    }
    if ($Filter) { & $exe $Filter } else { & $exe }
    $code = $LASTEXITCODE
} finally {
    if ($null -ne $before) { $env:FLHDE_DIR = $before } else { Remove-Item Env:FLHDE_DIR -ErrorAction SilentlyContinue }
    if ($null -ne $beforeSaves) { $env:FLHDE_SAVES = $beforeSaves } else { Remove-Item Env:FLHDE_SAVES -ErrorAction SilentlyContinue }
}
exit $code
