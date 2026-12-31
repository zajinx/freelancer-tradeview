#Requires -Version 7.0
<#
.SYNOPSIS
    Tests the archives that players download, as files: what is in them, that they install, and that TradeView runs.
    Without -Archive it makes them first, and tests scripts\make-release.ps1 too.

.DESCRIPTION
    First scripts\build.ps1 brings the build of the tree beside this script up to date, which takes seconds
    when nothing was changed since the last one. Then come four parts:

      1. The archive is unpacked under build\. Its files are compared with the list below and with the tree
         beside this script, the settings with the list of those that ship, every version named in it with
         the version of the tree, and the DLL with the one that build.ps1 made here: they may differ in the
         time they were built at, and in nothing else. The module pack's archive is held to the same. Its DLL
         has no time in it: pack\make_pack.py builds it from its texts once more, and it has to be the same
         byte for byte.
      2. It is installed, installed once more over changed settings, and removed, the way a player does it:
         with Windows PowerShell as Windows ships it, which runs no scripts, from files marked as downloaded,
         with the very lines that README.txt in the archive gives. Then run-install-test.ps1 runs in the unpacked
         folder. The module pack is put into a made-up game and taken out again with its two .bat files, with
         the answers typed as a player types them. No real install and no real save is touched.
      3. The DLL and the ini that part 2 had put into the made-up install are run in the stand-in for the
         game (run-host-test.ps1 -Remember). This opens a window, for about two minutes.
      4. Only without -Archive: copies of the tree's texts with one thing wrong at a time. No archive may be
         made, and none that was there before may stay. To save time a stand-in for build.ps1 hands over the
         DLL of part 1.

    Everything is written below build\. The archives are only read, and the last lines say their SHA-256: those
    are the files that were tested. Prints PASS/FAIL per check; the exit code is the number failed.

.PARAMETER Archive
    The archive to test, the one that is going to be uploaded. The module pack's has to lie beside it, under the
    name make-release.ps1 gives it, and is tested too. Left out: make-release.ps1 makes them, which builds
    the tree once more. If there are still places marked "TO FILL IN", that is a trial (-Trial of
    make-release.ps1), and the last lines say so.

.PARAMETER NoWindow
    Leaves part 3 out, and says so at the end.

.EXAMPLE
    .\scripts\run-release-test.ps1
    .\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-0.6.2.zip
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
$script:modulesHash = ''

function Check([bool]$Ok, [string]$What) {
    $script:checks++
    if (-not $Ok) { $script:failed++ }
    Write-Host ("{0}  {1}" -f $(if ($Ok) { 'PASS' } else { 'FAIL' }), $What)
}
function Finish {
    Write-Host ''
    foreach ($note in $script:notes) { Write-Host "NOTE  $note" }
    if ($script:hash) { Write-Host "Tested: $zip`nSHA-256 $script:hash" }
    if ($script:modulesHash) { Write-Host "Tested: $modulesZip`nSHA-256 $script:modulesHash" }
    Write-Host "$script:checks checks, $script:failed failed"
    exit $script:failed
}

# Written down here once more and not taken from make-release.ps1: a file that gets in there by mistake
# has to be noticed. The name in the archive, and the file here it is made from.
$expected = [ordered]@{
    'Install TradeView.bat'               = 'docs/release/Install TradeView.bat'
    'LICENSE'                             = 'LICENSE'
    'README.txt'                          = 'docs/release/README.txt'
    'Remove TradeView.bat'                = 'docs/release/Remove TradeView.bat'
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
$packed = 'pack/TradeView-modules'
$expectedModules = [ordered]@{
    'Install modules.bat'                = "$packed/Install modules.bat"
    'LICENSE'                            = 'LICENSE'
    'README.txt'                         = "$packed/README.txt"
    'Remove modules.bat'                 = "$packed/Remove modules.bat"
    'files/DATA/equipment/tv_equip.ini'  = "$packed/files/DATA/equipment/tv_equip.ini"
    'files/DATA/equipment/tv_good.ini'   = "$packed/files/DATA/equipment/tv_good.ini"
    'files/DATA/equipment/tv_market.ini' = "$packed/files/DATA/equipment/tv_market.ini"
    'files/EXE/TVModules.dll'            = $null
    'setup/lines.tsv'                    = "$packed/setup/lines.tsv"
    'setup/modules.ps1'                  = "$packed/setup/modules.ps1"
    'setup/modules.tsv'                  = "$packed/setup/modules.tsv"
}
# The settings a player gets, line by line without the notes. The installer also adds those that an older
# TradeView.ini lacks, so a setting for tests in here would reach everybody.
$settings = '[TradeView]', 'show = visited', 'hotkey = 122', 'ui_scale = 0', 'font = game', 'fade_ms = 120', 'sounds = game', 'sound_volume = 1.0',
    'remember = on', 'economy = preview', 'economy_strength = 1.0', 'modules = auto', 'waypoints = on', 'mouse_speed = 1.0', 'mouse = auto', 'log_level = 1', 'diagnostics = 1', 'diagnostics_tab = 0'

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
    $modulesZip = Join-Path (Split-Path $zip) "TradeView-modules-$version$(if ($trial) { '-trial' }).zip"
    Check ($trial -or (Split-Path -Leaf $zip) -eq "TradeView-$version.zip") "the archive is named for version $version, the one of this tree"
    $ok = Test-Path -LiteralPath $modulesZip -PathType Leaf
    Check $ok "the module pack's archive lies beside it: $(Split-Path -Leaf $modulesZip)"
    if (-not $ok) { Finish }
    $script:notes += 'make-release.ps1 was not tested (-Archive)'
} else {
    $trial = @($texts + @($expectedModules.Values | Where-Object { $_ }) | Where-Object { (Read-Text (Join-Path $root $_)).Contains('TO FILL IN') }).Count -gt 0
    $zip = Join-Path $root "build\release\TradeView-$version$(if ($trial) { '-trial' }).zip"
    $modulesZip = Join-Path $root "build\release\TradeView-modules-$version$(if ($trial) { '-trial' }).zip"
    $code = Release $root $(if ($trial) { '-Trial' } else { @() })
    $ok = $code -eq 0 -and (Test-Path -LiteralPath $zip) -and (Test-Path -LiteralPath $modulesZip)
    Check $ok "the $(if ($trial) { 'trial ' })release of this tree is built and packed: two archives, named for version $version"
    if (-not $ok) {
        Write-Host $script:said
        Finish
    }
    $beside = @(Get-ChildItem -LiteralPath (Split-Path $zip) | Where-Object { $_.Name -like "*$version*" -and $_.FullName -notin $zip, $modulesZip } | ForEach-Object { $_.Name })
    Check ($beside.Count -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $root 'build\release-source'))) 'nothing half made or older is left beside them'
}
$script:hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
$script:modulesHash = (Get-FileHash -LiteralPath $modulesZip -Algorithm SHA256).Hash
if (-not $Archive) { Check ((Said $script:hash) -and (Said $script:modulesHash)) 'the SHA-256 of both is said' }

# Whether an archive holds what it should and nothing else. Nothing below makes sense if something is missing.
function Check-List([string]$Of, [string]$Inside, $Expected) {
    $opened = [IO.Compression.ZipFile]::OpenRead($Of)
    try { $names = @($opened.Entries | ForEach-Object { $_.FullName }) } finally { $opened.Dispose() }
    $differs = @(Compare-Object ($Expected.Keys | ForEach-Object { "$Inside/$_" } | Sort-Object) ($names | Sort-Object) -CaseSensitive | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" })
    Check ($differs.Count -eq 0) "it holds one folder, $Inside, with the $($Expected.Count) files it should and no other$(if ($differs.Count) { ': ' + ($differs -join ', ') })"
    if (@($Expected.Keys | Where-Object { $names -cnotcontains "$Inside/$_" }).Count -gt 0) { Finish }
}
# Whether its texts are those of the tree, with nothing left to fill in.
function Check-Texts([string]$In, $Expected) {
    $changed = @($Expected.Keys | Where-Object { $Expected[$_] } | Where-Object {
            (Read-Text (Join-Path $In $_)) -cne (Read-Text (Join-Path $root $Expected[$_])).Replace("`r`n", "`n").Replace("`n", "`r`n") })
    Check ($changed.Count -eq 0) "unpacked, each text is the one of the tree, with Windows' line endings$(if ($changed.Count) { ', but not ' + ($changed -join ', ') })"
    $open = @($Expected.Keys | Where-Object { $Expected[$_] -and (Read-Text (Join-Path $In $_)).Contains('TO FILL IN') })
    if ($trial -and $open) { $script:notes += "This is a trial and no release: places to fill in are left in $(Split-Path -Leaf $In), $($open -join ', ')" }
    else { Check ($open.Count -eq 0) "no place in it is still to be filled in$(if ($open.Count) { ', but in ' + ($open -join ', ') })" }
}
# Asked in another way than make-release.ps1 does it.
function Check-NotPersonal([string]$In) {
    $who = [regex]::Escape($env:USERNAME) + '|' + [regex]::Escape($env:COMPUTERNAME)
    $told = @(Get-ChildItem -LiteralPath $In -Recurse -File | Where-Object {
            $text = (Read-Text $_.FullName).Replace("`0", '')
            $text.Contains($root, [StringComparison]::OrdinalIgnoreCase) -or $text.Contains($env:USERPROFILE, [StringComparison]::OrdinalIgnoreCase) -or
            $text -match "\b($who)\b" } | ForEach-Object { $_.Name })
    Check ($told.Count -eq 0) "none of them names this folder, this computer or the user logged in$(if ($told.Count) { ': ' + ($told -join ', ') })"
}

$inside = "TradeView-$version"
Check-List $zip $inside $expected
$downloads = Join-Path $work 'Down loads (1)'
[IO.Compression.ZipFile]::ExtractToDirectory($zip, $downloads)
$unpacked = Join-Path $downloads $inside
Check-Texts $unpacked $expected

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

Check-NotPersonal $unpacked

$readme = Read-Text (Join-Path $unpacked 'README.txt')
$named = @([regex]::Matches($readme, 'third_party\\[\w\\]+\.\w+') | ForEach-Object { $_.Value } | Sort-Object -Unique)
$gone = @($named | Where-Object { -not (Test-Path -LiteralPath (Join-Path $unpacked $_)) })
Check ($named.Count -eq 4 -and $gone.Count -eq 0) "the $($named.Count) licence files README.txt names are in it$(if ($gone.Count) { ', but not ' + ($gone -join ', ') })"

# The module pack, the same way.
$insideModules = "TradeView-modules-$version"
Check-List $modulesZip $insideModules $expectedModules
[IO.Compression.ZipFile]::ExtractToDirectory($modulesZip, $downloads)
$modules = Join-Path $downloads $insideModules
Check-Texts $modules $expectedModules
$modulesReadme = Read-Text (Join-Path $modules 'README.txt')
$wrong = @(foreach ($name in $expectedModules.Keys | Where-Object { $expectedModules[$_] }) {
        [regex]::Matches((Read-Text (Join-Path $modules $name)), '\b\d+\.\d+\.\d+\b') | Where-Object { $_.Value -ne $version } | ForEach-Object { "$name says $($_.Value)" } })
Check ($modulesReadme.Split("`r")[0] -ceq "TradeView modules $version" -and $modulesReadme.Contains($insideModules) -and $wrong.Count -eq 0) "its README.txt is about version $version, and no text of it names another$(if ($wrong.Count) { ': ' + ($wrong -join ', ') })"
Check ($modulesReadme -match '(?s)under the MIT licence: see the file\s+LICENSE\.' -and (Read-Text (Join-Path $modules 'LICENSE')).StartsWith('MIT License')) 'its README.txt names the licence, which is in it'
Check-NotPersonal $modules
$python = Get-Command python, py -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
$text = if ($python) { & $python.Source (Join-Path $root 'pack\make_pack.py') --check *>&1 | Out-String } else { 'Python 3 is not there' }
$ok = $python -and $LASTEXITCODE -eq 0 -and $text.Contains('built anew from its texts and the same byte for byte')
Check $ok 'the pack in the tree is what pack\make_pack.py makes: TVModules.dll, built from its texts once more, is the same byte for byte'
if (-not $ok) { Write-Host $text }
$packDll = Join-Path $modules 'files\EXE\TVModules.dll'
$ok = (Get-FileHash -LiteralPath $packDll).Hash -eq (Get-FileHash -LiteralPath (Join-Path $root "$packed\files\EXE\TVModules.dll")).Hash
Check $ok 'and the TVModules.dll in the archive is that one'

# --- 2. installing from it, and removing ----------------------------------------------------------------
# As a browser marks what it has downloaded, and the Explorer what it unpacks from that.
Get-ChildItem -LiteralPath $unpacked, $modules -Recurse -File | ForEach-Object { Set-Content -LiteralPath $_.FullName -Stream Zone.Identifier -Value "[ZoneTransfer]`r`nZoneId=3" }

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

# The two .bat files, started as from the Explorer: with a double click, where the folder is typed and Enter chooses "visited",
# and with the folder dropped on the file.
function Start-Ours([string]$Name, [string]$Dropped = '') {
    $answers = Join-Path $work 'answers.txt'
    Write-Text $answers ($(if ($Dropped) { '' } else { "$install`r`n" }) + "`r`n`r`n")
    $line = '@call "{0}"' -f (Join-Path $unpacked $Name)
    if ($Dropped) { $line += ' "{0}"' -f $Dropped }
    $typed = Join-Path $work 'typed.cmd'
    Write-Text $typed (($line + ' < "' + $answers + '"') + "`r`n")
    return From-Explorer { & cmd.exe /d /c $typed }
}
foreach ($dropped in '', $install) {
    $how = if ($dropped) { 'with the game''s folder dropped on it' } else { 'with a double click, the folder typed' }
    $code = Start-Ours 'Install TradeView.bat' $dropped
    $ok = $code -eq 0 -and (Is-Installed)
    Check $ok "`"Install TradeView.bat`" installs, $how"
    if (-not $ok) { Write-Host $script:said }
    $code = Start-Ours 'Remove TradeView.bat' $dropped
    $ok = $code -eq 0 -and (Is-Removed)
    Check $ok "`"Remove TradeView.bat`" removes it, $how"
    if (-not $ok) { Write-Host $script:said }
}
$alone = Join-Path $work 'alone'  # as when it is started from inside the archive
New-Item -ItemType Directory -Force $alone | Out-Null
Copy-Item -LiteralPath (Join-Path $unpacked 'Install TradeView.bat') -Destination $alone
$script:said = 'x' | & cmd.exe /d /c "`"$(Join-Path $alone 'Install TradeView.bat')`"" *>&1 | Out-String
Check ($LASTEXITCODE -ne 0 -and (Said 'Unpack the whole archive first')) '"Install TradeView.bat" by itself, without the rest of the archive, says to unpack it first'

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'run-install-test.ps1') -Destination (Join-Path $unpacked 'scripts')
New-Item -ItemType Directory -Force (Join-Path $unpacked 'build\x86') | Out-Null  # for that test's log
$text = & pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -File (Join-Path $unpacked 'scripts\run-install-test.ps1') *>&1 | Out-String
$code = $LASTEXITCODE
$total = [regex]::Match($text, '(\d+) checks, (\d+) failed')
$ran = $total.Success -and [int]$total.Groups[1].Value -gt 20
Check ($code -eq 0 -and $ran -and $total.Groups[2].Value -eq '0') "the installer's test passes in the unpacked folder ($(if ($total.Success) { $total.Value } else { "no result, exit $code" }))"
if ($code -ne 0) { Write-Host $text }

# The module pack: in and out of a made-up game, with a save that has a module aboard. The two .bat files are started as from the
# Explorer. The game's folder is typed, and so is "y". The folder of the saves is not asked for: it is given, as the script
# would look for the real one.
$game = Join-Path $work "Jane's Games (x86)\Freelancer"
Copy-Item -LiteralPath (Join-Path $root 'tests\fixtures\mini') -Destination $game -Recurse
[IO.File]::WriteAllBytes((Join-Path $game 'EXE\Freelancer.exe'), [byte[]]@())
$pictures = @([regex]::Matches((Read-Text (Join-Path $modules 'files\DATA\equipment\tv_good.ini')), '(?m)^(?:item_icon|shop_archetype) = (\S+)') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
foreach ($picture in $pictures) {  # the pack names them, and they are the game's own
    New-Item -ItemType Directory -Force (Split-Path (Join-Path $game "DATA\$picture")) | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $game "DATA\$picture"), [byte[]]@())
}
$saves = Join-Path $work 'saves'
$save = Join-Path $saves 'Save01.fl'
$module = (Import-Csv -Delimiter "`t" -LiteralPath (Join-Path $modules 'setup\modules.tsv'))[0]
New-Item -ItemType Directory -Force $saves | Out-Null
$saveBefore = "[Player]`r`nequip = 2723858309, , 1`r`ncargo = 2596081674, 6, , , 0`r`n"
Write-Text $save $saveBefore.Replace('cargo', "equip = $($module.hash), , 1`r`ncargo")
function Contents { return (Get-ChildItem -LiteralPath $game -Recurse -File | Where-Object { $_.FullName -notlike '*_TradeView-modules_backup*' } |
        ForEach-Object { "$($_.FullName.Substring($game.Length)) $((Get-FileHash -LiteralPath $_.FullName).Hash)" } | Sort-Object) }
function Start-Bat([string]$Name) {
    $answers = Join-Path $work 'answers.txt'
    Write-Text $answers "$game`r`ny`r`n`r`n"
    $typed = Join-Path $work 'typed.cmd'
    Write-Text $typed "@call `"$(Join-Path $modules $Name)`" -SaveDir `"$saves`" < `"$answers`"`r`n"
    return From-Explorer { & cmd.exe /d /c $typed }
}
$before = Contents
$null = Start-Bat 'Install modules.bat'
$new = @(Compare-Object $before (Contents) | Where-Object { $_.SideIndicator -eq '=>' } | ForEach-Object { ($_.InputObject -split ' ')[0] } | Sort-Object)
$list = Read-Text (Join-Path $game 'EXE\freelancer.ini')
$number = [regex]::Match((Read-Text (Join-Path $game 'DATA\equipment\tv_equip.ini')), '(?m)^ids_name = (\d+)').Groups[1].Value
$place = 0  # of its DLL among those that are listed: the game finds the modules' names by it
$at = 0
foreach ($line in [regex]::Matches($list, '(?mi)^DLL\s*=\s*([^\s;]+)')) { $at++; if ($line.Groups[1].Value -eq 'TVModules.dll') { $place = $at } }
$ok = ($new -join ' ') -eq '\DATA\equipment\tv_equip.ini \DATA\equipment\tv_good.ini \DATA\equipment\tv_market.ini \EXE\freelancer.ini \EXE\TVModules.dll' -and
    [regex]::Matches($list, '(?m)^\w+ = (?:TVModules\.dll|equipment\\tv_\w+\.ini)\r?$').Count -eq 4 -and $place -gt 0 -and [int]$number -eq $place * 65536 + 101
Check $ok '"Install modules.bat", with the folder typed, puts four files and four lines into the game and changes nothing else'
if (-not $ok) { Write-Host "$script:said`n$($new -join ' ') $place $number" }
$null = Start-Bat 'Remove modules.bat'
$ok = -not (Compare-Object $before (Contents)) -and (Read-Text $save) -ceq $saveBefore
Check $ok '"Remove modules.bat" takes them out again, and the module out of the save: both are as they were'
if (-not $ok) { Write-Host $script:said }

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

Check ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -eq $script:hash -and (Get-FileHash -LiteralPath $modulesZip -Algorithm SHA256).Hash -eq $script:modulesHash) 'both archives are the same files after all that'
if ($Archive) { Finish }

# --- 4. when no archive may be made ---------------------------------------------------------------------
$tree = Join-Path $work 'tree'
$treeRelease = Join-Path $tree 'build\release'
$packFiles = @(Get-ChildItem -LiteralPath (Join-Path $root $packed), (Join-Path $root 'pack\player'), (Join-Path $root 'pack\prebuilt') -Recurse -File |
        ForEach-Object { $_.FullName.Substring($root.Length + 1).Replace('\', '/') }) + 'pack/make_pack.py'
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
    foreach ($file in $texts + $pages + $packFiles + 'scripts/make-release.ps1') {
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
    foreach ($name in "TradeView-$Version.zip", "TradeView-$Version-trial.zip", "TradeView-modules-$Version.zip", "TradeView-modules-$Version-trial.zip") { Write-Text (Join-Path $treeRelease $name) 'an older one' }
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
$ok = $code -eq 0 -and (Made) -eq "TradeView-$version.zip TradeView-modules-$version.zip"
Check $ok 'the copy itself, with nothing wrong, is packed, in the place of older archives'
if ($ok) {
    $opened = [IO.Compression.ZipFile]::OpenRead((Join-Path $treeRelease "TradeView-$version.zip"))
    try {
        $reader = [IO.StreamReader]::new($opened.GetEntry("$inside/dist/TradeView.dll").Open(), $latin1)
        $dllText = $reader.ReadToEnd()
        $reader.Dispose()
    } finally { $opened.Dispose() }
    Check (-not $dllText.Contains('from other sources')) "a DLL from other sources in dist, of the same version and newer, does not get in"
    Check ($dllText.Contains('src changed') -and $dllText.Contains('third_party changed') -and $dllText.EndsWith("# changed`n")) 'a change under src or third_party or in CMakeLists.txt is in the DLL, whatever its date'
} else { Write-Host $script:said }

$next = $version -replace '\d+$', '77'
Refused 'the build fails' { AfterBuild "throw 'cl.exe said no'" } 'the build failed: cl.exe said no'
Refused 'the build makes no DLL' { AfterBuild 'Remove-Item "$out\TradeView.dll"' } 'the build made no TradeView.dll'
Refused 'what was built is no DLL' { AfterBuild '[IO.File]::WriteAllText("$out\TradeView.dll", "nothing")' } 'TradeView.dll that was built has no version'
Refused 'the DLL that was built has another version' {
    foreach ($file in $pages + 'docs/release/README.txt', "$packed/README.txt", 'pack/player/README.txt') { Replace $file $version $next }
    Write-Text (InTree 'src/plugin/version.h') ((Read-Text (InTree 'src/plugin/version.h')) -replace '(TV_VERSION_PATCH\s+)\d+', '${1}77')
} "TradeView.dll that was built has version $version"
Refused 'version.h contradicts itself' {
    Write-Text (InTree 'src/plugin/version.h') ((Read-Text (InTree 'src/plugin/version.h')) -replace '(TV_VERSION_PATCH\s+)\d+', '${1}77')
} 'contradicts itself'
foreach ($page in 'README.md', 'docs/release/README.txt', "$packed/README.txt", 'docs/wiki/Version-History.md', 'CMakeLists.txt') {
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
Check ($code -eq 0 -and (Made) -eq "TradeView-$version-trial.zip TradeView-modules-$version-trial.zip" -and (Said 'A trial, not for publishing')) 'with -Trial that one is packed, under names of their own'

# The same for the module pack, and what is only its own.
$theirs = $packed.Replace('/', '\')
Refused 'the module pack lacks a file' { Remove-Item -LiteralPath (InTree "$packed/setup/lines.tsv") } "No release without these files: $theirs\setup\lines.tsv"
Refused 'something else lies in its folder' { Write-Text (InTree "$packed/setup/notes.txt") 'mine' } 'setup/notes.txt does not belong to it'
Refused 'a file of it was changed by hand' { Append "$packed/files/DATA/equipment/tv_market.ini" "`n[BaseGood]`n" } 'files/DATA/equipment/tv_market.ini is not what this script makes'
Refused 'its texts were changed and it was not made again' { Replace 'pack/make_pack.py' 'A brokerage in a box.' 'A brokerage in a tin.' } 'files/EXE/TVModules.dll is not what is built from the texts'
Refused 'its DLL is another one, also where the kept copy and its mark say the same' {
    $dll = [IO.File]::ReadAllBytes((InTree "$packed/files/EXE/TVModules.dll"))
    $dll[$dll.Length - 1] = $dll[$dll.Length - 1] -bxor 1
    foreach ($file in "$packed/files/EXE/TVModules.dll", 'pack/prebuilt/TVModules.dll') { [IO.File]::WriteAllBytes((InTree $file), $dll) }
    $mark = (Read-Text (InTree 'pack/prebuilt/texts.sha256')).Split("`n")[0]
    Write-Text (InTree 'pack/prebuilt/texts.sha256') "$mark`n$((Get-FileHash -LiteralPath (InTree 'pack/prebuilt/TVModules.dll')).Hash.ToLower())`n"
} 'files/EXE/TVModules.dll is not what is built from the texts'
Refused 'a text of it names the user logged in' { Append "$packed/README.txt" "`nAsk $env:USERNAME.`n" } "$insideModules\README.txt: the name of the user logged in"
Refused 'a place of it is still to be filled in' { Append "$packed/README.txt" "`nTO FILL IN: address`n" } "still have places marked 'TO FILL IN': $theirs\README.txt: 1"
Refused 'packing stops at the second archive, with the first complete' { (Get-Item -LiteralPath (InTree "$packed/setup/lines.tsv")).LastWriteTime = [DateTime]'1975-01-01' } 'because packing failed'
$path = $env:PATH
$env:PATH = "$env:SystemRoot\System32;$PSHOME"
try { Refused 'nobody can say whether it is what it should be: there is no Python' { } 'Python 3 is not there' } finally { $env:PATH = $path }

Finish
