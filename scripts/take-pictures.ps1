<#
.SYNOPSIS
    Takes the pictures of the wiki anew and puts them into docs\wiki\images.

.DESCRIPTION
    The test host (tests\host) stands in for the game, as in run-host-test.ps1: it loads the TradeView.dll that was
    built last, opens its window on a screen of 1920x1080, goes through a list of steps and saves the window, cut out
    to the pixel, wherever the list says so. There are two lists, each for a run of its own:

      tests\pictures\visited.txt      with show = visited, as the mod ships: what only this pilot knows
      tests\pictures\everything.txt   with show = all: what needs the whole of the game to be seen

    What the pages say of goods, bases and factions comes from the install in -GameDir, which is only read. The pilot
    is made up: tests\pictures\saves, written by tests\pictures\make_career.py. Settings are those of dist\TradeView.ini,
    so there is no Diagnostics tab. Nothing of the player's own is read or written: each run has a folder of its own
    under build\x86, for its saves, its log and its memory.

    A step that cannot be taken, because a button is gone or has another name, fails the run; then no picture is
    replaced. Look at the pictures before you commit them all the same: the script knows that a step was taken, not
    that the picture shows what the page around it speaks of.

    docs\wiki\images\map-legend.png is the one picture that is not made here.

.EXAMPLE
    .\scripts\build.ps1
    .\scripts\take-pictures.ps1 -GameDir 'C:\Games\Freelancer HD Edition'

.EXAMPLE
    .\scripts\take-pictures.ps1 -GameDir 'C:\Games\Freelancer HD Edition' -Only visited -OutDir .\build\try

    One of the two lists only, into a folder to look at first.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$GameDir,
    [ValidateSet('visited', 'everything')]
    [string[]]$Only = @('visited', 'everything'),
    [string]$OutDir,
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$hostDir = Join-Path $root "build\x86\host\$Config"
if (-not $OutDir) { $OutDir = Join-Path $root 'docs\wiki\images' }
if (-not (Test-Path (Join-Path $hostDir 'Freelancer.exe'))) { throw "Test host not built. Run scripts\build.ps1 first." }
if (-not (Test-Path (Join-Path $GameDir 'EXE\freelancer.ini'))) { throw "'$GameDir' does not look like an install: EXE\freelancer.ini is missing." }

# When a save was made, as it says itself: local time as a Windows file time, in two halves.
function Get-SaveTime([string]$File) {
    if ([System.IO.File]::ReadAllText($File) -notmatch '(?m)^tstamp = (\d+),(\d+)') { throw "$File has no tstamp." }
    $clock = [datetime]::FromFileTimeUtc(([long]$Matches[1] -shl 32) + [long]$Matches[2])
    [datetime]::SpecifyKind($clock, 'Local')
}

# Sets a key of an ini where it stands, or adds it at the end.
function Set-IniKey([string]$File, [string]$Key, [string]$Value) {
    $lines = [System.Collections.Generic.List[string]]@(Get-Content -LiteralPath $File)
    $at = $lines.FindIndex({ param($line) $line -match "^\s*$([regex]::Escape($Key))\s*=" })
    if ($at -ge 0) { $lines[$at] = "$Key = $Value" } else { $lines.Add("$Key = $Value") }
    Set-Content -LiteralPath $File -Value $lines
}

$taken = @()
foreach ($walk in $Only) {
    $steps = Join-Path $root "tests\pictures\$walk.txt"
    $wanted = @(Get-Content -LiteralPath $steps | Where-Object { $_ -match '^picture (\S+)' } | ForEach-Object { $_ -replace '^picture (\S+).*$', '$1' })

    $base = Join-Path $root "build\x86\pictures-$walk"
    if (Test-Path $base) { Remove-Item -Recurse -Force $base }
    $runDir = Join-Path $base $Config
    $results = Join-Path $base 'results'
    $saves = Join-Path $base 'saves'
    $local = Join-Path $base 'appdata'
    foreach ($folder in $runDir, $results, $saves, $local) { New-Item -ItemType Directory -Force $folder | Out-Null }
    Copy-Item (Join-Path $hostDir '*') $runDir
    foreach ($save in Get-ChildItem (Join-Path $root 'tests\pictures\saves\*.fl')) {
        $copy = Copy-Item $save.FullName $saves -PassThru
        $copy.LastWriteTime = Get-SaveTime $save.FullName
    }

    $ini = Join-Path $runDir 'TradeView.ini'
    Copy-Item (Join-Path $root 'dist\TradeView.ini') $ini -Force
    Set-IniKey $ini 'show' $(if ($walk -eq 'everything') { 'all' } else { 'visited' })
    Set-IniKey $ini 'test_exe_dir' (Resolve-Path (Join-Path $GameDir 'EXE')).Path
    Set-IniKey $ini 'test_save_dir' $saves
    Set-IniKey $ini 'test_sound_silent' '1'
    # An install with the modules pack in it would lock the pages of a pilot who has no computer aboard.
    Set-IniKey $ini 'modules' 'all'

    $localBefore = $env:LOCALAPPDATA
    $env:LOCALAPPDATA = $local
    Push-Location $runDir
    try {
        & (Join-Path $runDir 'Freelancer.exe') --out $results --label "pictures, $walk" --data real --font game --remember 1 `
            --show $(if ($walk -eq 'everything') { 'all' } else { 'visited' }) --pictures $steps
        $code = $LASTEXITCODE
    } finally {
        Pop-Location
        $env:LOCALAPPDATA = $localBefore
    }
    if ($code -ne 0) { throw "The run '$walk' did not come through: see $results\result.txt. No picture was replaced." }
    foreach ($name in $wanted) {
        $picture = Join-Path $results "$name.png"
        if (-not (Test-Path $picture)) { throw "The run '$walk' left no $name.png. No picture was replaced." }
        $taken += $picture
    }
}

New-Item -ItemType Directory -Force $OutDir | Out-Null
foreach ($picture in $taken) { Copy-Item $picture $OutDir -Force }
Write-Host ""
Write-Host "$($taken.Count) pictures are in $OutDir. Look at them before you commit them."
