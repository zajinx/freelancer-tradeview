#Requires -Version 7.0
<#
.SYNOPSIS
    Tests the archive that players download, as a file: what is in it, that it installs, and that it runs.
    Without -Archive it makes one first, and tests scripts\make-release.ps1 too.

.DESCRIPTION
    First scripts\build.ps1 brings the build of the tree beside this script up to date, which takes seconds
    when nothing was changed since the last one. Then come four parts:

      1. The archive is unpacked under build\. Its files are compared with the list below and with the tree
         beside this script, the settings with the list of those that ship, every version named in it with
         the version of the tree, and the DLL with the one that build.ps1 made here: they may differ in the
         time they were built at, and in nothing else.
      2. It is installed, installed once more over changed settings, and removed, the way a player does it:
         with Windows PowerShell as Windows ships it, which runs no scripts, from files marked as downloaded,
         with the very lines that README.txt in the archive gives. Then run-install-test.ps1 runs in the unpacked
         folder. All of them use made-up installs. No real install is touched.
      3. The DLL and the ini that part 2 had put into the made-up install are run in the stand-in for the
         game (run-host-test.ps1 -Remember). This opens a window, for about two minutes.
      4. Only without -Archive: copies of the tree's texts with one thing wrong at a time. No archive may be
         made, and none that was there before may stay. To save time a stand-in for build.ps1 hands over the
         DLL of part 1.

    Everything is written below build\. The archive is only read, and the last lines say its SHA-256: that
    is the file that was tested. Prints PASS/FAIL per check; the exit code is the number failed.

.PARAMETER Archive
    The archive to test, the one that is going to be uploaded. Left out: make-release.ps1 makes one, which builds
    the tree once more. If there are still places marked "TO FILL IN", that is a trial (-Trial of
    make-release.ps1), and the last lines say so.

.PARAMETER NoWindow
    Leaves part 3 out, and says so at the end.

.EXAMPLE
    .\scripts\run-release-test.ps1
    .\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-0.5.0.zip
#>
[CmdletBinding()]
param([string]$Archive, [switch]$NoWindow)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root 'build\x86\release-test'
$latin1 = [Text.Encoding]::Latin1
$script:checks = 0
$script:failed = 0
$script:notes = @()
$script:hash = ''

function Check([bool]$Ok, [string]$What) {
    $script:checks++
    if (-not $Ok) { $script:failed++ }
    Write-Host ("{0}  {1}" -f $(if ($Ok) { 'PASS' } else { 'FAIL' }), $What)
}
function Finish {
    Write-Host ''
    foreach ($note in $script:notes) { Write-Host "NOTE  $note" }
    if ($script:hash) { Write-Host "Tested: $zip`nSHA-256 $script:hash" }
    Write-Host "$script:checks checks, $script:failed failed"
    exit $script:failed
}

# Written down here once more and not taken from make-release.ps1: a file that gets in there by mistake
# has to be noticed. The name in the archive, and the file here it is made from.
$expected = [ordered]@{
    'LICENSE'                             = 'LICENSE'
    'README.txt'                          = 'docs/release/README.txt'
    'dist/TradeView.dll'                  = $null
    'dist/TradeView.ini'                  = 'dist/TradeView.ini'
    'scripts/install.ps1'                 = 'scripts/install.ps1'
    'third_party/README.md'               = 'third_party/README.md'
    'third_party/d3d8/LICENSE.md'         = 'third_party/d3d8/LICENSE.md'
    'third_party/imgui/LICENSE.txt'       = 'third_party/imgui/LICENSE.txt'
    'third_party/proggyclean/LICENSE.txt' = 'third_party/proggyclean/LICENSE.txt'
    'third_party/sqlite/README.txt'       = 'third_party/sqlite/README.txt'
}
$texts = @($expected.Values | Where-Object { $_ })
# The settings a player gets, line by line without the notes. The installer also adds those that an older
# TradeView.ini lacks, so a setting for tests in here would reach everybody.
$settings = '[TradeView]', 'show = visited', 'hotkey = 122', 'ui_scale = 0', 'font = game', 'fade_ms = 120', 'sounds = game', 'sound_volume = 1.0',
    'remember = on', 'mouse_speed = 1.0', 'mouse = auto', 'log_level = 1', 'diagnostics = 1', 'diagnostics_tab = 0'

function Read-Text([string]$Path) { return $latin1.GetString([IO.File]::ReadAllBytes($Path)) }
function Write-Text([string]$Path, [string]$Text) { [IO.File]::WriteAllBytes($Path, $latin1.GetBytes($Text)) }

# Runs make-release.ps1 of a tree in a shell of its own. What it said is in $script:said.
function Release([string]$Tree, [string[]]$With = @()) {
    $script:said = (& pwsh -NoProfile -NonInteractive -File (Join-Path $Tree 'scripts\make-release.ps1') @With *>&1 | Out-String) -replace '\x1b\[[0-9;]*m'
    return $LASTEXITCODE
}
# The error is broken into lines as wide as the console: compared without the breaks and the marks at their edge.
function Said([string]$Words) { return ($script:said -replace '[\s|]+').Contains(($Words -replace '[\s|]+')) }

if ($Archive) { $Archive = (Resolve-Path -LiteralPath $Archive).Path }  # before $work goes: a mistyped name shall cost nothing
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Force $work | Out-Null

# --- 1. the archive ----------------------------------------------------------------------------------
$header = Get-Content -Raw -LiteralPath (Join-Path $root 'src\plugin\version.h')
$version = [regex]::Match($header, 'TV_VERSION_STRING\s+"([^"]+)"').Groups[1].Value
$builtHere = Join-Path $root 'build\x86\bin\Release\TradeView.dll'
$text = & pwsh -NoProfile -NonInteractive -File (Join-Path $PSScriptRoot 'build.ps1') *>&1 | Out-String
$ok = $LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $builtHere)
Check $ok 'the tree beside this script builds'
if (-not $ok) { Write-Host $text; Finish }

$began = [DateTimeOffset]::UtcNow
if ($Archive) {
    $zip = $Archive
    $trial = (Split-Path -Leaf $zip) -eq "TradeView-$version-trial.zip"
    Check ($trial -or (Split-Path -Leaf $zip) -eq "TradeView-$version.zip") "the archive is named for version $version, the one of this tree"
    $script:notes += 'make-release.ps1 was not tested (-Archive)'
} else {
    $trial = @($texts | Where-Object { (Read-Text (Join-Path $root $_)).Contains('TO FILL IN') }).Count -gt 0
    $zip = Join-Path $root "build\release\TradeView-$version$(if ($trial) { '-trial' }).zip"
    $code = Release $root $(if ($trial) { '-Trial' } else { @() })
    Check ($code -eq 0 -and (Test-Path -LiteralPath $zip)) "the $(if ($trial) { 'trial ' })release of this tree is built, packed, and named for version $version"
    if ($code -ne 0 -or -not (Test-Path -LiteralPath $zip)) {
        Write-Host $script:said
        Finish
    }
    $beside = @(Get-ChildItem -LiteralPath (Split-Path $zip) | Where-Object { $_.Name -like "*$version*" -and $_.FullName -ne $zip } | ForEach-Object { $_.Name })
    Check ($beside.Count -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $root 'build\release-source'))) 'nothing half made or older is left beside it'
}
$script:hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
if (-not $Archive) { Check (Said $script:hash) 'its SHA-256 is said' }

$opened = [IO.Compression.ZipFile]::OpenRead($zip)
try { $names = @($opened.Entries | ForEach-Object { $_.FullName }) } finally { $opened.Dispose() }
$inside = "TradeView-$version"
$differs = @(Compare-Object ($expected.Keys | ForEach-Object { "$inside/$_" } | Sort-Object) ($names | Sort-Object) -CaseSensitive | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" })
Check ($differs.Count -eq 0) "it holds one folder, $inside, with the $($expected.Count) files it should and no other$(if ($differs.Count) { ': ' + ($differs -join ', ') })"
if (@($expected.Keys | Where-Object { $names -cnotcontains "$inside/$_" }).Count -gt 0) { Finish }  # nothing below makes sense then

$downloads = Join-Path $work 'Down loads (1)'
[IO.Compression.ZipFile]::ExtractToDirectory($zip, $downloads)
$unpacked = Join-Path $downloads $inside
$changed = @($expected.Keys | Where-Object { $expected[$_] } | Where-Object {
        (Read-Text (Join-Path $unpacked $_)) -cne (Read-Text (Join-Path $root $expected[$_])).Replace("`r`n", "`n").Replace("`n", "`r`n") })
Check ($changed.Count -eq 0) "unpacked, each text is the one of the tree, with Windows' line endings$(if ($changed.Count) { ', but not ' + ($changed -join ', ') })"
$open = @($expected.Keys | Where-Object { $expected[$_] -and (Read-Text (Join-Path $unpacked $_)).Contains('TO FILL IN') })
if ($trial) { $script:notes += "This is a trial and no release: places to fill in are left in $($open -join ', ')" }
else { Check ($open.Count -eq 0) "no place in it is still to be filled in$(if ($open.Count) { ', but in ' + ($open -join ', ') })" }

$ships = @((Read-Text (Join-Path $unpacked 'dist\TradeView.ini')) -split '\r?\n' | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith(';') })
$differs = @(Compare-Object $settings $ships -CaseSensitive | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" })
Check (($ships -join '|') -ceq ($settings -join '|')) "TradeView.ini has the $($settings.Count - 1) settings that ship, as they ship, and no other$(if ($differs.Count) { ': ' + ($differs -join ', ') })"

$goodDll = Join-Path $unpacked 'dist\TradeView.dll'
$bytes = [IO.File]::ReadAllBytes($goodDll)
$info = (Get-Item -LiteralPath $goodDll).VersionInfo
$says = @($info.FileVersion, $info.ProductVersion, "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart)", "$($info.ProductMajorPart).$($info.ProductMinorPart).$($info.ProductBuildPart)")
$says += [regex]::Matches($latin1.GetString($bytes), 'TradeView (\d+\.\d+\.\d+) \(') | ForEach-Object { $_.Groups[1].Value }  # the first line of its log
$wrong = @($says | Where-Object { $_ -ne $version })
Check ($says.Count -ge 5 -and $wrong.Count -eq 0) "the DLL says version $version, in its properties and in its log$(if ($wrong.Count) { ': no, ' + ($wrong -join ', ') })"
$wrong = @(foreach ($name in $expected.Keys | Where-Object { $expected[$_] -and $_ -notlike 'third_party/*' }) {
        [regex]::Matches((Read-Text (Join-Path $unpacked $name)), '\b\d+\.\d+\.\d+\b') | Where-Object { $_.Value -ne $version } | ForEach-Object { "$name says $($_.Value)" } })
$firstLine = (Read-Text (Join-Path $unpacked 'README.txt')).Split("`r")[0]
Check ($firstLine -ceq "TradeView $version" -and $wrong.Count -eq 0) "README.txt is about version $version, and no text of TradeView names another$(if ($wrong.Count) { ': ' + ($wrong -join ', ') })"
$wrong = @()  # the source is published beside it
if ((Read-Text (Join-Path $root 'README.md')) -notmatch "(?m)^\*\*Version $([regex]::Escape($version))\.\*\*") { $wrong += 'README.md' }
if ([regex]::Match((Read-Text (Join-Path $root 'docs\wiki\Version-History.md')), '(?m)^## (\d+\.\d+\.\d+)').Groups[1].Value -ne $version) { $wrong += 'Version-History.md' }
if ((Read-Text (Join-Path $root 'CMakeLists.txt')) -notmatch "(?m)^project\(TradeView VERSION $([regex]::Escape($version))\b") { $wrong += 'CMakeLists.txt' }
Check ($wrong.Count -eq 0) "the documents of the source are about version $version too$(if ($wrong.Count) { ', but not ' + ($wrong -join ', ') })"

# A DLL says in two places of its header when it was built, in seconds. (The first line of its log is made from that as it runs.)
function Get-LinkTime([byte[]]$Of) { return [DateTimeOffset]::FromUnixTimeSeconds([BitConverter]::ToUInt32($Of, [BitConverter]::ToInt32($Of, 0x3C) + 8)) }
function Without-Times([string]$Path) {
    $of = [IO.File]::ReadAllBytes($Path)
    $stamp = $of[([BitConverter]::ToInt32($of, 0x3C) + 8)..([BitConverter]::ToInt32($of, 0x3C) + 11)]
    return $latin1.GetString($of).Replace($latin1.GetString($stamp), 'time')
}
Check ((Without-Times $goodDll) -ceq (Without-Times $builtHere)) 'the DLL in it is the one that scripts\build.ps1 makes of this tree, but for the time'
if (-not $Archive) {
    $linked = Get-LinkTime $bytes
    Check ($linked -ge $began.AddSeconds(-2) -and $linked -le [DateTimeOffset]::UtcNow.AddSeconds(2)) 'and it was built just now'
}

# Asked in another way than make-release.ps1 does it.
$who = [regex]::Escape($env:USERNAME) + '|' + [regex]::Escape($env:COMPUTERNAME)
$told = @(Get-ChildItem -LiteralPath $unpacked -Recurse -File | Where-Object {
        $text = (Read-Text $_.FullName).Replace("`0", '')
        $text.Contains($root, [StringComparison]::OrdinalIgnoreCase) -or $text.Contains($env:USERPROFILE, [StringComparison]::OrdinalIgnoreCase) -or
        $text -match "\b($who)\b" } | ForEach-Object { $_.Name })
Check ($told.Count -eq 0) "none of them names this folder, this computer or the user logged in$(if ($told.Count) { ': ' + ($told -join ', ') })"

$readme = Read-Text (Join-Path $unpacked 'README.txt')
$named = @([regex]::Matches($readme, 'third_party\\[\w\\]+\.\w+') | ForEach-Object { $_.Value } | Sort-Object -Unique)
$gone = @($named | Where-Object { -not (Test-Path -LiteralPath (Join-Path $unpacked $_)) })
Check ($named.Count -eq 4 -and $gone.Count -eq 0) "the $($named.Count) licence files README.txt names are in it$(if ($gone.Count) { ', but not ' + ($gone -join ', ') })"

# --- 2. installing from it, and removing ----------------------------------------------------------------
# As a browser marks what it has downloaded, and the Explorer what it unpacks from that.
Get-ChildItem -LiteralPath $unpacked -Recurse -File | ForEach-Object { Set-Content -LiteralPath $_.FullName -Stream Zone.Identifier -Value "[ZoneTransfer]`r`nZoneId=3" }

$install = Join-Path $work "Jane's Games (x86)\Freelancer HD Edition"
$exe = Join-Path $install 'EXE'
$dacomBefore = "[Libraries]`r`nVersionText.dll`r`n;Other.dll`r`n@include more.ini`r`n`r`n[System]`r`nVMeshLibrary`r`n"
New-Item -ItemType Directory -Force $exe | Out-Null
[IO.File]::WriteAllBytes((Join-Path $exe 'Freelancer.exe'), [byte[]]@())
Write-Text (Join-Path $exe 'dacom.ini') $dacomBefore

# A shell started from here would inherit where PowerShell 7 looks for its modules, and Windows PowerShell cannot use
# those. A player starts one from the Explorer.
function From-Explorer([scriptblock]$Do) {
    $before = $env:PSModulePath
    $env:PSModulePath = [Environment]::GetEnvironmentVariable('PSModulePath', 'Machine')
    Push-Location -LiteralPath $unpacked
    try { $script:said = & $Do *>&1 | Out-String } finally { Pop-Location; $env:PSModulePath = $before }
    return $LASTEXITCODE
}
# Types a line into Windows PowerShell as Windows ships it: scripts are not allowed. (From within a
# file the line would be one, so it is handed over in the form -EncodedCommand takes.)
function Type-Line([string]$Line) {
    $code = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes("$Line; exit `$LASTEXITCODE"))
    return From-Explorer { & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Restricted -EncodedCommand $code }
}
# The same line in the old command prompt, which many use for the same thing.
function Type-LineInCmd([string]$Line) {
    $typed = Join-Path $work 'typed.cmd'
    Write-Text $typed "@$Line`r`n"
    return From-Explorer { & cmd.exe /d /c $typed }
}
$lines = @([regex]::Matches($readme, '(?m)^powershell .*\\install\.ps1 .*?(?=\r?$)') | ForEach-Object { $_.Value })
$example = '"C:\Games\Freelancer HD Edition"'
$sound = $lines.Count -eq 2 -and $lines[0].EndsWith($example) -and $lines[1] -ceq "$($lines[0]) -Uninstall"
Check $sound 'README.txt gives one line for installing, and the same with -Uninstall for removing'
if (-not $sound) { Finish }
$forInstalling = $lines[0].Replace($example, "`"$install`"") + ' -Show visited'  # so that nothing is asked
$forRemoving = $lines[1].Replace($example, "`"$install`"")

function Is-Installed([string]$Setting = 'ui_scale = 0') {
    $listed = (Read-Text (Join-Path $exe 'dacom.ini')) -ceq $dacomBefore.Replace("VersionText.dll`r`n", "VersionText.dll`r`nTradeView.dll`r`n")
    $put = Join-Path $exe 'TradeView.dll'
    return $listed -and (Test-Path -LiteralPath $put) -and (Get-FileHash -LiteralPath $put).Hash -eq (Get-FileHash -LiteralPath $goodDll).Hash -and
        (Test-Path -LiteralPath (Join-Path $exe 'TradeView.ini')) -and (Read-Text (Join-Path $exe 'TradeView.ini')).Contains("$Setting`r`n")
}
function Is-Removed {
    $left = (Get-ChildItem -LiteralPath $exe | ForEach-Object { $_.Name } | Sort-Object) -join ' '
    return $left -eq 'dacom.ini dacom.ini.bak Freelancer.exe' -and (Read-Text (Join-Path $exe 'dacom.ini')) -ceq $dacomBefore
}

$null = Type-Line ".\scripts\install.ps1 -GameDir `"$install`" -Show visited"
Check ((Said 'UnauthorizedAccess') -and -not (Test-Path -LiteralPath (Join-Path $exe 'TradeView.dll'))) 'Windows PowerShell as it is shipped does not run the script by its name alone'
$code = Type-Line $forInstalling
$ok = $code -eq 0 -and (Is-Installed)
Check $ok 'the line in README.txt installs from downloaded files in Windows PowerShell as it is shipped'
if (-not $ok) { Write-Host $script:said; Finish }
$run = Join-Path $work 'installed'  # for part 3
New-Item -ItemType Directory -Force $run | Out-Null
Copy-Item -LiteralPath (Join-Path $exe 'TradeView.dll'), (Join-Path $exe 'TradeView.ini') -Destination $run
$ini = Join-Path $exe 'TradeView.ini'
Write-Text $ini (Read-Text $ini).Replace('ui_scale = 0', 'ui_scale = 1.5').Replace("diagnostics = 1`r`n", '')
$code = Type-Line $lines[0].Replace($example, "`"$install`"")
$ok = $code -eq 0 -and (Is-Installed 'ui_scale = 1.5') -and (Read-Text $ini).Contains('diagnostics = 1')
Check $ok 'the same line updates: what the player has set stays, and a setting that was missing is added'
if (-not $ok) { Write-Host $script:said }
$code = Type-Line $forRemoving
$ok = $code -eq 0 -and (Is-Removed)
Check $ok 'the other line removes it there: dacom.ini is as it was, and only its backup is left'
if (-not $ok) { Write-Host $script:said }
$code = Type-LineInCmd $forInstalling
$ok = $code -eq 0 -and (Is-Installed)
if ($ok) { $code = Type-LineInCmd $forRemoving; $ok = $code -eq 0 -and (Is-Removed) }
Check $ok 'both lines do the same in the command prompt'
if (-not $ok) { Write-Host $script:said }

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'run-install-test.ps1') -Destination (Join-Path $unpacked 'scripts')
New-Item -ItemType Directory -Force (Join-Path $unpacked 'build\x86') | Out-Null  # for that test's log
$text = & pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File (Join-Path $unpacked 'scripts\run-install-test.ps1') *>&1 | Out-String
$code = $LASTEXITCODE
$total = [regex]::Match($text, '(\d+) checks, (\d+) failed')
$ran = $total.Success -and [int]$total.Groups[1].Value -gt 20
Check ($code -eq 0 -and $ran -and $total.Groups[2].Value -eq '0') "the installer's test passes in the unpacked folder ($(if ($total.Success) { $total.Value } else { "no result, exit $code" }))"
if ($code -ne 0) { Write-Host $text }

# --- 3. what was installed, in the stand-in for the game --------------------------------------------------
if ($NoWindow) {
    $script:notes += 'The DLL of the archive was not started (-NoWindow)'
} else {
    $stand = Join-Path $work 'stand'
    $hostDir = Join-Path $stand 'build\x86\host\Release'
    foreach ($folder in 'tests', 'scripts', 'build\x86\host', 'build\x86\mini-install') { New-Item -ItemType Directory -Force (Join-Path $stand $folder) | Out-Null }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'run-host-test.ps1') -Destination (Join-Path $stand 'scripts')
    Copy-Item -LiteralPath (Join-Path $root 'tests\fixtures') -Destination (Join-Path $stand 'tests') -Recurse
    Copy-Item -LiteralPath (Join-Path $root 'build\x86\mini-install\Release') -Destination (Join-Path $stand 'build\x86\mini-install') -Recurse
    Copy-Item -LiteralPath (Join-Path $root 'build\x86\host\Release') -Destination (Join-Path $stand 'build\x86\host') -Recurse
    Get-ChildItem -LiteralPath $hostDir -Filter 'TradeView.*' | Remove-Item -Force
    Copy-Item -Path (Join-Path $run '*') -Destination $hostDir
    $text = & pwsh -NoProfile -NonInteractive -File (Join-Path $stand 'scripts\run-host-test.ps1') -Stack native -Remember *>&1 | Out-String
    $code = $LASTEXITCODE
    $total = [regex]::Match($text, 'both starts together: (\d+) checks, (\d+) failed')
    $ran = $total.Success -and [int]$total.Groups[1].Value -gt 400
    Check ($code -eq 0 -and $ran -and $total.Groups[2].Value -eq '0') "installed from the archive, the DLL runs in the stand-in for the game ($(if ($total.Success) { $total.Value } else { "no result, exit $code" }))"
    if ($code -ne 0) { Write-Host $text }
    $logs = @(Get-ChildItem -LiteralPath (Join-Path $stand 'build\x86') -Recurse -Filter 'TradeView.log' | ForEach-Object { Read-Text $_.FullName })
    $settled = @($logs | Where-Object { $_.Contains('settings: ') -and -not $_.Contains('not understood') })
    Check ($logs.Count -gt 0 -and $settled.Count -eq $logs.Count) "its log names no setting that it did not understand ($($logs.Count) logs)"
}

Check ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -eq $script:hash) 'the archive is the same file after all that'
if ($Archive) { Finish }

# --- 4. when no archive may be made ---------------------------------------------------------------------
$tree = Join-Path $work 'tree'
$treeRelease = Join-Path $tree 'build\release'
$pages = 'README.md', 'docs/wiki/Version-History.md', 'CMakeLists.txt', 'src/plugin/version.h'
function InTree([string]$File) { return Join-Path $tree $File }
# In place of build.ps1: the DLL of part 1, with what these three files hold put behind its end. So the DLL in the
# archive tells which files it was made from.
$standInForBuild = @"
param([switch]`$NoTests)
`$root = Split-Path -Parent `$PSScriptRoot
`$out = Join-Path `$root 'build\x86\bin\Release'
New-Item -ItemType Directory -Force `$out | Out-Null
Copy-Item -LiteralPath '$($goodDll.Replace("'", "''"))' -Destination `$out
foreach (`$file in 'src\made-from.txt', 'third_party\made-from.txt', 'CMakeLists.txt') {
    [IO.File]::AppendAllText("`$out\TradeView.dll", "<`$file>" + [IO.File]::ReadAllText((Join-Path `$root `$file)))
}
"@
function New-Tree {
    if (Test-Path -LiteralPath $tree) { Remove-Item -LiteralPath $tree -Recurse -Force }
    foreach ($file in $texts + $pages + 'scripts/make-release.ps1') {
        $to = InTree $file
        New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
        Write-Text $to (Read-Text (Join-Path $root $file)).Replace('TO FILL IN', 'filled in')
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'make-release.ps1') -Destination (InTree 'scripts')
    Write-Text (InTree 'scripts\build.ps1') $standInForBuild
    foreach ($folder in 'src', 'third_party') { Write-Text (InTree "$folder\made-from.txt") "$folder as it was" }
}
function Append([string]$File, [string]$Text) { Write-Text (InTree $File) ((Read-Text (InTree $File)) + $Text) }
function Replace([string]$File, [string]$Old, [string]$New) {
    $text = Read-Text (InTree $File)
    if (-not $text.Contains($Old)) { throw "This test is out of date: '$Old' is not in $File." }
    Write-Text (InTree $File) $text.Replace($Old, $New)
}
# What the stand-in for build.ps1 does to the DLL besides.
function AfterBuild([string]$Code) { Append 'scripts\build.ps1' "`r`n$Code`r`n" }
function Made { return @(Get-ChildItem -LiteralPath $treeRelease -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) -join ' ' }
# As if archives had been made before, both kinds.
function Leave-Old([string]$Version) {
    New-Item -ItemType Directory -Force $treeRelease | Out-Null
    foreach ($name in "TradeView-$Version.zip", "TradeView-$Version-trial.zip") { Write-Text (Join-Path $treeRelease $name) 'an older one' }
}
# Spoils a fresh copy, and checks that no archive is there afterwards and that the reason is said.
function Refused([string]$What, [scriptblock]$Spoil, [string]$Because) {
    New-Tree
    & $Spoil
    Leave-Old ([regex]::Match((Read-Text (InTree 'src/plugin/version.h')), 'TV_VERSION_STRING\s+"([^"]+)"').Groups[1].Value)
    $code = Release $tree
    $ok = $code -ne 0 -and (Made) -eq '' -and (Said $Because)
    Check $ok "refused, and no older archive stays: $What"
    if (-not $ok) { Write-Host "      exit $code, there is '$(Made)', it said: $($script:said)" }
}

# The way to fool the script as it was: another DLL of the same version in dist, newer than every source; and
# sources that were changed and kept an old date.
New-Tree
Leave-Old $version
[IO.File]::WriteAllBytes((InTree 'dist\TradeView.dll'), [IO.File]::ReadAllBytes($goodDll) + $latin1.GetBytes('from other sources'))
(Get-Item -LiteralPath (InTree 'dist\TradeView.dll')).LastWriteTime = (Get-Date).AddHours(1)
Write-Text (InTree 'src\made-from.txt') 'src changed'
Write-Text (InTree 'third_party\made-from.txt') 'third_party changed'
Append 'CMakeLists.txt' "# changed`n"
foreach ($file in 'src\made-from.txt', 'third_party\made-from.txt', 'CMakeLists.txt') { (Get-Item -LiteralPath (InTree $file)).LastWriteTime = (Get-Date).AddYears(-1) }
$code = Release $tree
$ok = $code -eq 0 -and (Made) -eq "TradeView-$version.zip"
Check $ok 'the copy itself, with nothing wrong, is packed, in the place of an older archive'
if ($ok) {
    $opened = [IO.Compression.ZipFile]::OpenRead((Join-Path $treeRelease "TradeView-$version.zip"))
    try {
        $reader = [IO.StreamReader]::new($opened.GetEntry("$inside/dist/TradeView.dll").Open(), $latin1)
        $packed = $reader.ReadToEnd()
        $reader.Dispose()
    } finally { $opened.Dispose() }
    Check (-not $packed.Contains('from other sources')) "a DLL from other sources in dist, of the same version and newer, does not get in"
    Check ($packed.Contains('src changed') -and $packed.Contains('third_party changed') -and $packed.EndsWith("# changed`n")) 'a change under src or third_party or in CMakeLists.txt is in the DLL, whatever its date'
} else { Write-Host $script:said }

$next = $version -replace '\d+$', '77'
Refused 'the build fails' { AfterBuild "throw 'cl.exe said no'" } 'the build failed: cl.exe said no'
Refused 'the build makes no DLL' { AfterBuild 'Remove-Item "$out\TradeView.dll"' } 'the build made no TradeView.dll'
Refused 'what was built is no DLL' { AfterBuild '[IO.File]::WriteAllText("$out\TradeView.dll", "nothing")' } 'TradeView.dll that was built has no version'
Refused 'the DLL that was built has another version' {
    foreach ($file in $pages + 'docs/release/README.txt') { Replace $file $version $next }
    Write-Text (InTree 'src/plugin/version.h') ((Read-Text (InTree 'src/plugin/version.h')) -replace '(TV_VERSION_PATCH\s+)\d+', '${1}77')
} "TradeView.dll that was built has version $version"
Refused 'version.h contradicts itself' {
    Write-Text (InTree 'src/plugin/version.h') ((Read-Text (InTree 'src/plugin/version.h')) -replace '(TV_VERSION_PATCH\s+)\d+', '${1}77')
} 'contradicts itself'
foreach ($page in 'README.md', 'docs/release/README.txt', 'docs/wiki/Version-History.md', 'CMakeLists.txt') {
    Refused "$page is about another version" { Replace $page $version $next } "$($page.Replace('/', '\')) is about version $next"
}
Refused 'README.txt names another version further down' { Append 'docs\release\README.txt' "`nThe last version was 0.3.0.`n" } 'docs\release\README.txt names version 0.3.0'
Refused 'the settings have one for tests' { Append 'dist\TradeView.ini' "`ntest_fault_frame = 100`n" } 'only for tests: test_fault_frame'
Refused 'the settings have the live probe on' { Append 'dist\TradeView.ini' "`nLive=probe`n" } 'only for tests: Live'
Refused 'a licence is missing' { Remove-Item -LiteralPath (InTree 'third_party\proggyclean\LICENSE.txt') } 'No release without these files: third_party\proggyclean\LICENSE.txt'
Refused 'a text has a folder of a Windows user' { Append 'docs\release\README.txt' "`nSee C:\Users\somebody\notes.txt`n" } 'README.txt: a folder of a Windows user'
Refused 'a text names the user logged in' { Append 'dist\TradeView.ini' "`n; asked $env:USERNAME`n" } 'dist\TradeView.ini: the name of the user logged in'
Refused 'a text names this computer' { Append 'docs\release\README.txt' "`nBuilt on $env:COMPUTERNAME.`n" } 'README.txt: the name of this computer'
Refused 'the DLL has the folder it was built in' { AfterBuild '[IO.File]::AppendAllText("$out\TradeView.dll", "`0X:\work\tradeview\src\plugin\log.cpp`0")' } 'dist\TradeView.dll: a folder the source was built in'
Refused 'the DLL has this folder, in two-byte characters' { AfterBuild '[IO.File]::AppendAllText("$out\TradeView.dll", "`0$root\x.pdb`0", [Text.UnicodeEncoding]::new($false, $false))' } 'dist\TradeView.dll: this folder'
Refused 'packing stops half way' { (Get-Item -LiteralPath (InTree 'third_party\d3d8\LICENSE.md')).LastWriteTime = [DateTime]'1975-01-01' } 'because packing failed'  # a zip begins in 1980
Refused 'a place is still to be filled in' { Append 'docs\release\README.txt' "`nModDB: TO FILL IN: address`n" } "still have places marked 'TO FILL IN': docs\release\README.txt: 1"

Leave-Old $version  # the tree is still the one with that place
$code = Release $tree '-Trial'
Check ($code -eq 0 -and (Made) -eq "TradeView-$version-trial.zip" -and (Said 'A trial, not for publishing')) 'with -Trial that one is packed, under a name of its own'

Finish
