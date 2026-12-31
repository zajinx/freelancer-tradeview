<#
.SYNOPSIS
    Runs the overlay test host (build\x86\host\<Config>\Freelancer.exe) and reports the result.

.DESCRIPTION
    The test host is a small program that stands in for the game: it loads TradeView.dll the way
    Freelancer does, renders a known Direct3D 8 scene, opens and closes the overlay, and checks what
    happened. It never touches the real game. See tests\host\host.cpp.

    -Stack native   Plain Direct3D 8 from Windows.
    -Stack game     The same graphics stack the game uses: copies of d3d8.dll, dxwrapper.dll,
                    dxwrapper.ini, d3d9.dll (ReShade) and ReShade.ini are taken from <GameDir>\EXE
                    into a scratch folder under build\ and the host runs there. The game's own
                    files are only read.

    -FirstRun       Run from a folder that has never been used (see the parameter below).
    -Fault          The other test: the plugin is told (test_fault_frame in its ini) to fault on
                    purpose half-way through drawing a frame, and the host checks that the "game"
                    does not notice: same frames, same device state, input back, Reset works, the
                    device can be destroyed.

    -OutOfStack <where>
                    With -Fault: the fault is the stack running out, in the drawing, at a message to the
                    game's window (messages), as the game reads its mouse (mouse: polled, mousedata: buffered),
                    or at a key typed into a text box (keys); and twice on the thread that plays the sounds.

    -DataDir <dir>  Show a real install's data in the trade tabs instead of the hand-made
                    install the test normally uses. The plugin is told (test_exe_dir in its ini)
                    to read <dir>\EXE\freelancer.ini and what it names; nothing there is changed.
                    The checks on the tabs then ask for plausible numbers rather than exact ones.

    -ShowAll        Put show = all into the run's ini: the tabs then show the whole universe, as
                    they did before the plugin looked at save games.
    -SaveDir <dir>  With -DataDir: the folder with that install's single-player saves, so the
                    tabs show what that player has visited. The saves are only read. Without
                    it, a -DataDir run shows everything.

    Unless told otherwise the plugin shows only what the newest save game says the player has
    visited. Every run gets a save folder of its own with made-up saves for the hand-made
    install (tests\fixtures\saves); half-way through, the test writes a newer save into it, as
    the game would, and checks that the tabs follow.

    -SlowData       Hold the data back for a second and a half, or four seconds with -Brief
                    (test_data_delay_ms in the run's ini), so that the window is opened before the data
                    is there. Checks what it shows meanwhile and that the tabs fill once the data arrives.

    -PlainLook      Turn the look's two settings off (font = system, fade_ms = 0 in the run's ini)
                    and check that the window then has the system's font and no fade.
    -SaveFaults     A shorter run in which every look at the save games fails (test_save_faults in the
                    run's ini) until the test lets one succeed: the tabs must be there all the same.
    -Locked         A shorter run in which the game's data has two of the six levels of the ship's
                    computer (tests\fixtures\modules\some) and the pilot the lower of them: the Map
                    says what it needs, is there once that is bought and says so again once it is sold.
    -Large          A shorter run on a 2560x1600 back buffer instead of one of 1920x1080: the tabs only, for
                    looking at the window at the size it has on a large screen and at what drawing it costs.

    -Small          On an 800x600 back buffer, where not everything has room. The pages are laid out for a screen
                    of 1920x1080 and more; this run is for what has to work in a small one all the same.
    -Brief          The short walk: Round trip on and off, a route picked, every tab brought up once with
                    something on it, and one save, instead of going through all that is on the pages.
                    For the runs that are about something else: -FirstRun, -SlowData (which then brings
                    up every tab before the data is there as well), -PlainLook, or -Small with -DataDir
                    (the names that have no room there).

    -Live <which>   The live probe (live = probe in the ini), against stand-ins for the game's
                    server.dll and common.dll (tests\host\fake_game), which only these runs load:
                      read     what the stand-in says about the pilot comes back in the log
                      missing  the stand-in lacks one of the functions
                      fault    one of its functions faults
                      nogame   no single-player game is running
                      off      the ini does not mention the probe: nothing is looked up or called
                      other    the ini says live = on, which is not a value it knows: likewise nothing
                      prices   not the probe but the economy's writer: economy = on, every price a quarter up
                      preview  the same with economy = preview: nothing is set
                      economy  economy = on as a player has it, and with the ship's memory, which that needs:
                               the prices made of the saves are set in the game, follow its saves while the
                               window is closed, the Market tab says so, and Trade Routes and Stations go by them
                      failing  the same until the game's function that sets a price faults: the pages go back
                               to the files' prices, and Market says what could not be put back
                      waypoints  the Map's button "Set waypoints": what the game is handed, when it is
                               grey, and what Clear takes out again; then a second start in the same
                               folder with waypoints = off, where the game is not looked at at all
                    off and other also go through the orders in which keys can be pressed and let go,
                    hundreds of them at random, off with F11 as the hotkey and other with a letter. No
                    other run does: after a change to the hooks, run off as well.

    -Remember       Keep the ship's memory on (remember = on, as the mod ships): every save game the
                    run writes stays in computer.db, also after the next one has been written over it,
                    in the run's own folder under build\. The checks that name exact numbers of the
                    made-up career then give way to what must hold for any history. When the run is
                    over the same folder is started a second time (its results are in
                    second-start\), to see that no save is stored twice.
                    Without it a run with the made-up saves has remember = off, so that their history
                    is the one the checks were reasoned out for. A run with -SaveDir always has the
                    memory on: nothing is written over there, so nothing is remembered that the
                    folder does not have. So have -Live economy and failing: there is no living market without.

    The window's font is the game's own, from DATA\FONTS of the install the plugin reads. With
    -GameDir the two font files are copied from there into the run's own DATA\FONTS (they are only
    read, and not kept in this project), also with -Stack native, which is the way to see the
    hand-made install's few rows in the game's font; without it that folder is missing, or, with -ShowAll,
    holds damaged font files, and the test checks that the window keeps the system's font.

    The run's ini asks for the Diagnostics tab (diagnostics_tab = 1), which most of the test works
    on. The -Fault run leaves that key as shipped and checks that there is no such tab.

    The plugin reads game data from the folder it runs in. Every run therefore gets the files of
    tests\fixtures\mini (as built into build\x86\mini-install): freelancer.ini and three small
    resource DLLs next to the host, and DATA beside that folder.

    Results (result.txt, screenshots, TradeView.log) go to build\x86\test-results\<Stack>,
    with -gamefont (native with -GameDir), -firstrun, -fault, -throw, -stack-<where>, -realdata, -realsaves, -slowdata, -showall, -plainlook, -small, -large, -live-<which>, -savefaults, -locked, -remember and/or
    -brief added to the folder name.

.EXAMPLE
    .\scripts\run-host-test.ps1
    .\scripts\run-host-test.ps1 -Stack game -GameDir 'C:\Games\Freelancer HD Edition'
#>
[CmdletBinding()]
param(
    [ValidateSet('native', 'game')]
    [string]$Stack = 'native',
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [string]$GameDir,
    # Run from a folder Windows has never seen a program in. On a program's first run from a new
    # path, Windows' compatibility layer (apphelp.dll) may put itself in front of Direct3D; this
    # reproduces that on purpose.
    [switch]$FirstRun,
    # Make the plugin fault on purpose while drawing, and check that nothing else is affected.
    [switch]$Fault,
    # With -Fault: the fault is a C++ exception and not an access violation.
    [switch]$Throw,
    # With -Fault: the fault is the stack running out, and where.
    [ValidateSet('drawing', 'messages', 'mouse', 'mousedata', 'keys')]
    [string]$OutOfStack,
    # Fill the trade tabs from this install's data files (read only) instead of the test fixture.
    [string]$DataDir,
    # Make the data arrive late, after the window has been opened.
    [switch]$SlowData,
    # Show everything (show = all) instead of what the save game lists as visited.
    [switch]$ShowAll,
    # With -DataDir: that install's single-player save folder (read only).
    [string]$SaveDir,
    # The system's font and no fade, instead of the look the ini ships with.
    [switch]$PlainLook,
    # On an 800x600 back buffer instead of one of 1920x1080.
    [switch]$Small,
    # Only the tabs, on a 2560x1600 back buffer.
    [switch]$Large,
    # Every tab once, instead of all that is on it.
    [switch]$Brief,
    # Only the live probe, against stand-ins for the game's own DLLs.
    [ValidateSet('read', 'missing', 'fault', 'nogame', 'off', 'other', 'prices', 'preview', 'economy', 'failing', 'waypoints')]
    [string]$Live,
    # The window's mouse where it does not come the usual way: from the cursor of Windows (window), or with
    # another program's dinput8.dll beside the game (loader).
    [ValidateSet('window', 'loader')]
    [string]$Mouse,
    # Looking at the save games fails at first. Goes with the made-up saves and show = visited.
    [switch]$SaveFaults,
    # Only a page that needs one of the computer's modules, which is then bought and sold again.
    [switch]$Locked,
    # The memory on (remember = on), also with the made-up saves, and a second start at the end.
    [switch]$Remember
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$hostDir = Join-Path $root "build\x86\host\$Config"
$outDir = Join-Path $root "build\x86\test-results\$Stack"

if (-not (Test-Path (Join-Path $hostDir 'Freelancer.exe'))) {
    throw "Test host not built. Run scripts\build.ps1 first."
}

$miniDir = Join-Path $root "build\x86\mini-install\$Config"
if (-not (Test-Path (Join-Path $miniDir 'EXE\Names.dll'))) {
    throw "The test install is not built ($miniDir). Run scripts\build.ps1 first."
}
if ($DataDir -and -not (Test-Path (Join-Path $DataDir 'EXE\freelancer.ini'))) {
    throw "'$DataDir' does not look like an install: EXE\freelancer.ini is missing."
}

if ($SaveDir -and -not $DataDir) { throw "-SaveDir goes with -DataDir: real saves only make sense with that install's data." }
if ($SaveDir -and -not (Test-Path $SaveDir)) { throw "'$SaveDir' does not exist." }
# A real install's data with the made-up saves would show nothing at all.
$everything = $ShowAll -or ($DataDir -and -not $SaveDir)

if ($Throw -and -not $Fault) { throw "-Throw says how the fault of a -Fault run is made; alone it does nothing." }
if ($OutOfStack -and ($Throw -or -not $Fault)) { throw "-OutOfStack says what the fault of a -Fault run is; it goes with neither -Throw nor a run without -Fault." }

$gameFontOnly = $GameDir -and $Stack -eq 'native'
if ($gameFontOnly) { $outDir = "$outDir-gamefont" }
if ($FirstRun) { $outDir = "$outDir-firstrun" }
if ($Fault) { $outDir = "$outDir-fault" }
if ($Throw) { $outDir = "$outDir-throw" }
if ($OutOfStack) { $outDir = "$outDir-stack-$OutOfStack" }
if ($DataDir) { $outDir = "$outDir-realdata" }
if ($SaveDir) { $outDir = "$outDir-realsaves" }
if ($SlowData) { $outDir = "$outDir-slowdata" }
if ($ShowAll) { $outDir = "$outDir-showall" }
if ($PlainLook) { $outDir = "$outDir-plainlook" }
if ($Small -and $Large) { throw "-Small and -Large are two sizes of the same screen." }
if ($Small) { $outDir = "$outDir-small" }
if ($Large) { $outDir = "$outDir-large" }
if ($Live -and ($Fault -or $Large)) { throw "-Live is a test of its own; it does not go with -Fault or -Large." }
if ($Live) { $outDir = "$outDir-live-$Live" }
if ($Mouse -and ($DataDir -or $Fault -or $Large -or $Small -or $Brief -or $Live -or $SaveFaults -or $Locked -or $Remember)) { throw "-Mouse is a test of its own." }
if ($Mouse) { $outDir = "$outDir-mouse-$Mouse" }
if ($SaveFaults -and $everything) { throw "-SaveFaults goes with the made-up saves and what they list as visited." }
if ($SaveFaults) { $outDir = "$outDir-savefaults" }
if ($Locked -and ($everything -or $Fault -or $Large -or $Brief -or $Live -or $SaveFaults -or $Remember)) { throw "-Locked is a test of its own, with the made-up saves and what they list as visited." }
if ($Locked) { $outDir = "$outDir-locked" }
if ($Remember -and ($Live -or $SaveFaults)) { throw "-Remember goes with neither -Live nor -SaveFaults: they do not look at the history." }
if ($Remember) { $outDir = "$outDir-remember" }
if ($Brief -and ($Fault -or $Live -or $SaveFaults)) { throw "-Brief goes with neither -Fault, -Live nor -SaveFaults: they do not walk through the pages at all." }
if ($Brief) { $outDir = "$outDir-brief" }
$memoryOn = $Remember -or [bool]$SaveDir -or $Live -in 'economy', 'failing'

# Every run works in a folder of its own, on its own copy of the ini.
$suffix = ''
if ($gameFontOnly) { $suffix += '-gamefont' }
if ($Fault) { $suffix += '-fault' }
if ($Throw) { $suffix += '-throw' }
if ($OutOfStack) { $suffix += "-stack-$OutOfStack" }
if ($DataDir) { $suffix += '-realdata' }
if ($SaveDir) { $suffix += '-realsaves' }
if ($SlowData) { $suffix += '-slowdata' }
if ($ShowAll) { $suffix += '-showall' }
if ($PlainLook) { $suffix += '-plainlook' }
if ($Small) { $suffix += '-small' }
if ($Large) { $suffix += '-large' }
if ($Live) { $suffix += "-live-$Live" }
if ($Mouse) { $suffix += "-mouse-$Mouse" }
if ($SaveFaults) { $suffix += '-savefaults' }
if ($Locked) { $suffix += '-locked' }
if ($Remember) { $suffix += '-remember' }
if ($Brief) { $suffix += '-brief' }
if ($FirstRun) { $suffix += '-' + [guid]::NewGuid().ToString('N').Substring(0, 8) }
$runDir = Join-Path $root "build\x86\host-$Stack$suffix\$Config"
if (Test-Path $runDir) { Remove-Item -Recurse -Force $runDir }
New-Item -ItemType Directory -Force $runDir | Out-Null
Copy-Item (Join-Path $hostDir '*') $runDir
# Sets one key in the run's own copy of the ini (the one in dist\ is never touched): the line
# that is there is changed, since a second one further down would not be read.
$runIni = Join-Path $runDir 'TradeView.ini'
function Set-IniKey([string]$Key, [string]$Value) {
    $lines = [System.Collections.Generic.List[string]]@(Get-Content -LiteralPath $runIni)
    $found = $false
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match "^\s*$([regex]::Escape($Key))\s*=") { $lines[$i] = "$Key = $Value"; $found = $true }
    }
    if (-not $found) { $lines.Add("$Key = $Value") }
    Set-Content -LiteralPath $runIni -Value $lines
}

# The window's sounds are played for real, but with every sample at zero: a test makes no noise.
Set-IniKey 'test_sound_silent' '1'
if ($Fault -and $OutOfStack -in '', 'drawing') { Set-IniKey 'test_fault_frame' '3' }
$outOfStackNumber = 0
if ($OutOfStack) {
    $outOfStackNumber = 1 + [array]::IndexOf(@('drawing', 'messages', 'mouse', 'mousedata', 'keys'), $OutOfStack.ToLower())
    Set-IniKey 'test_fault_stack' "$outOfStackNumber"
}
if ($Throw) { Set-IniKey 'test_fault_throw' '1' }
if ($DataDir) { Set-IniKey 'test_exe_dir' (Resolve-Path (Join-Path $DataDir 'EXE')).Path }
if ($SlowData) { Set-IniKey 'test_data_delay_ms' $(if ($Brief) { '4000' } else { '1500' }) }
# With a note after the word here and below, as players write them: it has to count all the same.
Set-IniKey 'show' $(if ($everything) { 'all ; the whole universe' } else { 'visited ; what the pilot knows' })
if (-not $Fault) { Set-IniKey 'diagnostics_tab' '1' }
# An install given with -DataDir may have the modules pack in it, and its pilot no computer: every page the
# walk goes through would then be locked. What a locked page does is -Locked's to show, with made-up data.
if ($DataDir -and -not $Locked) { Set-IniKey 'modules' 'all' }
if ($PlainLook) {
    Set-IniKey 'font' "system ; Windows' own"
    Set-IniKey 'fade_ms' '0'
}

# Whether the saves are remembered. The host is told the same (--remember), and checks that it is so.
Set-IniKey 'remember' $(if ($memoryOn) { 'on ; as it ships' } else { 'off ; no database for this one' })

# The stand-ins for the game's own DLLs, built apart from the host so that no other run has them.
$liveArgs = @()
if ($Live) {
    Copy-Item (Join-Path $root "build\x86\fake-game\$Config\*.dll") $runDir
    if ($Live -eq 'missing') { Copy-Item (Join-Path $root "build\x86\fake-game-short\$Config\server.dll") $runDir -Force }
    if ($Live -in 'prices', 'preview') {
        Set-IniKey 'economy' $(if ($Live -eq 'prices') { 'on ; set them in the game' } else { 'preview ; look only' })
        Set-IniKey 'test_economy_factor' '1.25'
    }
    elseif ($Live -in 'economy', 'failing') { Set-IniKey 'economy' 'on ; as a player writes it' }
    elseif ($Live -eq 'waypoints') { Set-IniKey 'waypoints' "on ; the game's own navigation" }
    elseif ($Live -ne 'off') { Set-IniKey 'live' $(if ($Live -eq 'other') { 'on ; not a word it knows' } else { 'probe ; what the pilot has now' }) }
    if ($Live -eq 'other') { Set-IniKey 'hotkey' '84 ; T, a key that types something' }  # the host knows
    if ($Live -eq 'off') {
        # Settings that cannot be taken: Esc as the hotkey, half a number, and words nobody knows.
        Set-IniKey 'hotkey' '27'
        Set-IniKey 'mouse_speed' '1,5'
        Set-IniKey 'show' 'everything ; please'
        Set-IniKey 'sounds' 'hush ; at night'
        Set-IniKey 'mouse' 'windows'
    }
    $liveArgs = @('--live', $Live)
}

if ($Mouse) {
    if ($Mouse -eq 'window') { Set-IniKey 'mouse' "window ; the cursor of Windows" }
    else { Copy-Item (Join-Path $root "build\x86\fake-dinput8\$Config\dinput8.dll") $runDir }
    $liveArgs = @('--mouse', $Mouse)
}

# A route for the Map tab to draw, as if it had been picked in Trade Routes: where the good is
# bought, where it is sold, and the good. It takes the place of the one picked when the test
# presses F9 on the map.
if (-not $Fault) {
    Set-IniKey 'test_map_route' $(if ($DataDir) { 'Li01_01_Base, Br04_01_Base, commodity_gold' } else { 'Aa01_01_Base, Dd01_01_Base, commodity_gold' })
}

# Save games. A real folder is only ever read; otherwise the run gets made-up saves of its own:
# an AutoSave written ten minutes ago, three older ones for the pilot's log, and a newer
# Restart.fl, which must not count. log-now.fl and log-later.fl are two-systems.fl and
# four-systems.fl with the time played, kills and missions in them.
$saveArgs = @()
if ($SaveDir) {
    $saves = (Resolve-Path $SaveDir).Path
} else {
    $fixtureSaves = Join-Path $root 'tests\fixtures\saves'
    $saves = Join-Path (Split-Path -Parent $runDir) 'saves'
    if (Test-Path $saves) { Remove-Item -Recurse -Force $saves }
    New-Item -ItemType Directory -Force $saves | Out-Null
    Copy-Item (Join-Path $fixtureSaves 'log-now.fl') (Join-Path $saves 'AutoSave.fl')
    (Get-Item (Join-Path $saves 'AutoSave.fl')).LastWriteTime = (Get-Date).AddMinutes(-10)
    foreach ($older in @(@('log-1.fl', 'Save1a01.fl', 26), @('log-2.fl', 'Save1a02.fl', 5), @('log-3.fl', 'Save1a03.fl', 2))) {
        Copy-Item (Join-Path $fixtureSaves $older[0]) (Join-Path $saves $older[1])
        (Get-Item (Join-Path $saves $older[1])).LastWriteTime = (Get-Date).AddHours(-$older[2])
    }
    Copy-Item (Join-Path $fixtureSaves 'new-game.fl') (Join-Path $saves 'Restart.fl')
    (Get-Item (Join-Path $saves 'Restart.fl')).LastWriteTime = Get-Date
    if (-not $everything) {
        # What the test writes over AutoSave.fl half-way through, and where.
        $saveArgs = @('--save-from', (Join-Path $fixtureSaves 'log-later.fl'), '--save-to', (Join-Path $saves 'AutoSave.fl'))
    }
}
Set-IniKey 'test_save_dir' $saves
if ($SaveFaults) {
    Set-IniKey 'test_save_faults' '1'
    Set-Content -LiteralPath (Join-Path $saves 'fault.txt') -Value 'While this is here, every look at these saves fails.'
}

# The hand-made install: its EXE files next to the host, its DATA beside the run folder
# (freelancer.ini says "data path = ..\DATA").
Copy-Item (Join-Path $miniDir 'EXE\*') $runDir -Force
$dataTarget = Join-Path (Split-Path -Parent $runDir) 'DATA'
if (Test-Path $dataTarget) { Remove-Item -Recurse -Force $dataTarget }
Copy-Item (Join-Path $miniDir 'DATA') $dataTarget -Recurse
if ($Locked) {
    # Two levels of the ship's computer, as a pack would add them, and a pilot who has the lower one.
    Copy-Item (Join-Path $root 'tests\fixtures\modules\some') (Join-Path $dataTarget 'modules') -Recurse
    Add-Content -LiteralPath (Join-Path $runDir 'freelancer.ini') -Value "`r`n[Data]`r`nequipment = modules\equip.ini`r`ngoods = modules\goods.ini`r`nmarkets = modules\market.ini"
    $first = Join-Path $saves 'AutoSave.fl'
    Copy-Item (Join-Path $fixtureSaves 'modules\1-recorder-fitted.fl') $first -Force
    (Get-Item $first).LastWriteTime = (Get-Date).AddMinutes(-10)
}

# The game's font files, and which font the window should therefore end up with.
$fontNames = 'AGENCYR.TTF', 'AGENCYB.TTF'
$runFonts = Join-Path $dataTarget 'FONTS'
$font = 'missing'
if ($DataDir) {
    $font = 'game'  # the plugin reads that install, fonts and all
} elseif ($GameDir) {
    New-Item -ItemType Directory -Force $runFonts | Out-Null
    foreach ($name in $fontNames) { Copy-Item (Join-Path $GameDir "DATA\FONTS\$name") $runFonts }
    $font = 'game'
} elseif ($ShowAll) {
    New-Item -ItemType Directory -Force $runFonts | Out-Null
    # A real font, scrambled past its table of contents: it looks right until its insides are read.
    $bytes = [System.IO.File]::ReadAllBytes((Join-Path $env:WINDIR 'Fonts\segoeui.ttf'))
    for ($i = 2048; $i -lt $bytes.Length; $i += 13) { $bytes[$i] = ($i * 31) % 256 }
    foreach ($name in $fontNames) { [System.IO.File]::WriteAllBytes((Join-Path $runFonts $name), $bytes) }
    $font = 'broken'
}
if ($PlainLook) { $font = 'system' }

if ($Stack -eq 'game') {
    if (-not $GameDir) { throw "-Stack game needs -GameDir <folder that contains EXE\Freelancer.exe>." }
    $gameExe = Join-Path $GameDir 'EXE'
    if (-not (Test-Path (Join-Path $gameExe 'Freelancer.exe'))) { throw "No EXE\Freelancer.exe under $GameDir." }

    foreach ($name in 'd3d8.dll', 'dxwrapper.dll', 'dxwrapper.ini', 'd3d9.dll', 'ReShade.ini') {
        $source = Join-Path $gameExe $name
        if (Test-Path $source) {
            Copy-Item $source $runDir
            Write-Host "copied $name"
        } else {
            Write-Host "not in the game folder: $name"
        }
    }
}

if (Test-Path $outDir) { Remove-Item -Recurse -Force $outDir }
New-Item -ItemType Directory -Force $outDir | Out-Null

# The plugin writes its log under %LOCALAPPDATA%\TradeView, and the test reads it there. Each run
# gets a folder of its own for that, so that runs in other copies of the project cannot write into
# each other's log, and the log of the real game is left alone.
# What an earlier run of the same kind remembered would be in this one's history: gone with it.
Remove-Item (Join-Path (Split-Path -Parent $runDir) 'appdata\TradeView\computer.db*') -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path (Split-Path -Parent $runDir) 'appdata\TradeView\picked-route.txt*') -Force -ErrorAction SilentlyContinue  # and what was picked in it
$localBefore = $env:LOCALAPPDATA
$env:LOCALAPPDATA = Join-Path (Split-Path -Parent $runDir) 'appdata'
New-Item -ItemType Directory -Force $env:LOCALAPPDATA | Out-Null

Push-Location $runDir
try {
    & (Join-Path $runDir 'Freelancer.exe') --out $outDir --label $Stack --fault $(if ($Fault) { '1' } else { '0' }) --throw $(if ($Throw) { '1' } else { '0' }) --out-of-stack $outOfStackNumber `
        --data $(if ($DataDir) { 'real' } else { 'mini' }) --slow-data $(if ($SlowData) { '1' } else { '0' }) `
        --show $(if ($everything) { 'all' } else { 'visited' }) --font $font --fade $(if ($PlainLook) { '0' } else { '1' }) `
        --small $(if ($Small) { '1' } else { '0' }) --large $(if ($Large) { '1' } else { '0' }) --brief $(if ($Brief) { '1' } else { '0' }) --save-faults $(if ($SaveFaults) { '1' } else { '0' }) --locked $(if ($Locked) { '1' } else { '0' }) @saveArgs @liveArgs `
        --remember $(if ($memoryOn) { '1' } else { '0' })
    $code = $LASTEXITCODE
    if ($Remember) {
        # The same folder once more, as the next evening's game would find it, and this time nothing faults.
        if ($Fault) { Set-IniKey 'test_fault_frame' '0' }
        Write-Host ""
        & (Join-Path $runDir 'Freelancer.exe') --out (Join-Path $outDir 'second-start') --label "$Stack, second start" --small $(if ($Small) { '1' } else { '0' }) `
            --data $(if ($DataDir) { 'real' } else { 'mini' }) --remember 1 --second-start 1
        $code += $LASTEXITCODE
    }
    if ($Live -eq 'waypoints') {
        # Once more with the button switched off, and the autosave as it was at first.
        Set-IniKey 'waypoints' 'off ; no button'
        Copy-Item (Join-Path $fixtureSaves 'log-now.fl') (Join-Path $saves 'AutoSave.fl') -Force
        (Get-Item (Join-Path $saves 'AutoSave.fl')).LastWriteTime = (Get-Date).AddMinutes(-10)
        Write-Host ""
        & (Join-Path $runDir 'Freelancer.exe') --out (Join-Path $outDir 'second-start') --label "$Stack, second start" --data mini --show $(if ($everything) { 'all' } else { 'visited' }) `
            --font $font --fade $(if ($PlainLook) { '0' } else { '1' }) --small $(if ($Small) { '1' } else { '0' }) @saveArgs --live waypoints-off --remember 0
        $code += $LASTEXITCODE
    }
} finally {
    Pop-Location
    $env:LOCALAPPDATA = $localBefore
}

if ($Remember -or $Live -eq 'waypoints') {
    # One line for both starts, last, for whoever reads only that.
    $checks = $failed = 0
    foreach ($part in $outDir, (Join-Path $outDir 'second-start')) {
        $result = Join-Path $part 'result.txt'
        $line = if (Test-Path $result) { Get-Content -LiteralPath $result | Select-String '^(\d+) checks, (-?\d+) failed' | Select-Object -Last 1 }
        if ($line) {
            $checks += [int]$line.Matches[0].Groups[1].Value
            $failed += [int]$line.Matches[0].Groups[2].Value
        } else {
            Write-Host "FAIL  $part has no result: that start did not come to its end"
            $failed++
            $code++
        }
    }
    Write-Host ""
    Write-Host "both starts together: $checks checks, $failed failed"
}
Write-Host ""
Write-Host "Results: $outDir"
exit $code
