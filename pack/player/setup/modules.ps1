<#
.SYNOPSIS
    Puts the ship's computer into Freelancer: HD Edition as an item, or takes it out again. It is sold in six levels, called the modules here.

.DESCRIPTION
    install   Copies four files of its own into the game and adds four lines to EXE\freelancer.ini, the game's list of files. Run
              again it changes only what is not in order: after another mod has been added or taken out the number of the text DLL
              can be another one, or that mod has put an old list back. The DLL's own place in the list never changes.
    remove    Takes the modules out of the saves, then the four lines and the four files out of the game. If the text DLL of another
              mod stands behind ours, ours stays: the game finds a mod's texts by the place of its DLL in the list.
    where     Says which game and which save folder it would go by, and ends. It does not look into that folder. For the tests.

    First everything is read and worked out, then every new file is written beside the old one, then copies are made in
    <game>\_TradeView-modules_backup, all of it down to the disk. Only after that is anything changed, so what can refuse refuses
    before. If it stops all the same it says what is done and what is not, and the next run does the rest.
#>
[CmdletBinding()]  # so that a word it does not know is an error
param(
    [ValidateSet('install', 'remove', 'where')][string]$Mode = 'install',
    [string]$GameDir = '',
    [string]$SaveDir = '',  # the folder with the .fl files, if it is another one than the game's settings say
    [switch]$NoSaves,       # remove: go on although no saves were found
    [switch]$Yes,           # ask nothing
    [string]$Documents = [Environment]::GetFolderPath('MyDocuments')  # wherever Windows or OneDrive has moved it; the tests give another
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$pack = Split-Path -Parent $here
$latin = [Text.Encoding]::GetEncoding(28591)  # one byte, one character: what is not ours comes back as it was
$space = " `t`r`n`v`f".ToCharArray()          # .NET would also cut off letters of other alphabets that look like a space here
$lines = @(Import-Csv -Delimiter "`t" -LiteralPath (Join-Path $here 'lines.tsv'))
$modules = @(Import-Csv -Delimiter "`t" -LiteralPath (Join-Path $here 'modules.tsv'))
# What this pack held before there was one computer: six separate modules, never published. A save can still name them.
$former = @(
    @{ nickname = 'tv_module_log'; hash = '2186300868' }, @{ nickname = 'tv_module_trade'; hash = '2554131846' }, @{ nickname = 'tv_module_nav'; hash = '2877967621' },
    @{ nickname = 'tv_module_rep'; hash = '2602233157' }, @{ nickname = 'tv_module_smuggle'; hash = '2251829317' }, @{ nickname = 'tv_module_market'; hash = '2555701184' })
$dll = 'EXE\TVModules.dll'
$ours = @($dll, 'DATA\equipment\tv_equip.ini', 'DATA\equipment\tv_good.ini', 'DATA\equipment\tv_market.ini')
$bat = if ($Mode -eq 'install') { 'Install modules.bat' } else { 'Remove modules.bat' }
$new = '.tv-new'                              # what a new file is called until it takes the place of the old one
$elevated = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$waiting = New-Object Collections.Generic.List[string]
$state = 'Nothing was changed.'               # said with whatever goes wrong, and kept true from step to step

function Stop-With($message) {
    foreach ($path in $waiting) { try { [IO.File]::Delete($path + $new) } catch { } }
    Write-Host "`n$message" -ForegroundColor Red
    exit 1
}
trap {
    Stop-With ("It stopped: $($_.Exception.GetBaseException().Message)`n`n$state`n`nPut that right and run '$bat' again.`n" +
        'If access was denied: the file is write-protected, or only an administrator may write in that folder.')
}
function Test-Game($folder) { $folder -and [IO.File]::Exists("$folder\EXE\Freelancer.exe") -and [IO.File]::Exists("$folder\EXE\freelancer.ini") }
function Read-Text($path) { $latin.GetString([IO.File]::ReadAllBytes($path)) }
function Get-Answer($question) { Write-Host "$question " -NoNewline; "$(Read-Host)".Trim('"', ' ') }  # as text: no answer at all is no yes either
function Test-Same($one, $other) { [string]::Equals($one, $other, [StringComparison]::Ordinal) }
function Test-In($path, $folder) { $folder -and "$path\".StartsWith($folder.TrimEnd('\') + '\', 'OrdinalIgnoreCase') }

# --- changing files -----------------------------------------------------------------------------
# Throws if the file may not be changed, or another program has it open. Changes nothing.
function Test-Change($path) { if ([IO.File]::Exists($path)) { [IO.File]::Open($path, 'Open', 'ReadWrite', 'None').Dispose() } }

# A program that runs has a file that nobody may write to, whatever way its folder is spelled. Any other program that has it open only for
# a moment, a virus scanner for one, is waited for. A file that is read-only tells nothing.
function Test-Runs($exe) {
    for ($i = 0; $i -lt 20; $i++) {
        try { if ([IO.File]::Exists($exe)) { [IO.File]::Open($exe, 'Open', 'ReadWrite', 'ReadWrite, Delete').Dispose() }; return $false }
        catch { if (($_.Exception.GetBaseException().HResult -band 0xFFFF) -notin 32, 33) { return $false } }
        Start-Sleep -Milliseconds 100
    }
    $true
}

# Stops if the game runs. The list of processes tells it too, where the file cannot. One that hides its path was started as
# administrator: it counts.
# A Freelancer from another folder is only in the way of the saves. It has them in its own folder or in Windows' Documents, where
# every Freelancer has them unless it is told otherwise, and what it has in memory it would write over what is done here.
function Stop-IfRunning {
    foreach ($exe in 'Freelancer.exe', 'FLServer.exe') {
        if (Test-Runs "$GameDir\EXE\$exe") { Stop-With "The game is running, or another program has EXE\$exe open. Close it and try again. $state" }
    }
    foreach ($one in Get-Process Freelancer, FLServer -ErrorAction SilentlyContinue) {
        $path = $one.Path
        if (-not $path -and $one.HasExited) { continue }
        if (-not $path -or (Test-In $path $GameDir)) { Stop-With "The game is running. Close it and try again. $state" }
        $folder = Split-Path (Split-Path $path)
        if ($Mode -eq 'remove' -and $one.Name -eq 'Freelancer' -and ((Test-In $SaveDir $folder) -or (Test-In $SaveDir ([Environment]::GetFolderPath('MyDocuments'))))) {
            Stop-With "Freelancer is running from another folder, $folder, and its saves can be the ones in $SaveDir. Close it and try again. $state"
        }
    }
}

# Every new file and every copy, down to the disk: after a power cut the old file may be gone, and then this one has to be there.
function Write-Bytes($path, [byte[]]$bytes, $time) {
    $file = [IO.File]::Create($path)
    try {
        $file.Write($bytes, 0, $bytes.Length)
        $file.Flush($true)
    } finally { $file.Dispose() }
    if ($time) { [IO.File]::SetLastWriteTimeUtc($path, $time) }
}

function Write-New($path, $text, $time) {
    Test-Change $path
    $waiting.Add($path)
    Write-Bytes ($path + $new) $latin.GetBytes($text) $time
}

# In one step, so a file is never there by half.
function Use-New($path) {
    try {
        if ([IO.File]::Exists($path)) {
            [IO.File]::Replace($path + $new, $path, [NullString]::Value, $true)
        } else {
            [IO.File]::Move($path + $new, $path)
        }
    } catch { throw "$path - $($_.Exception.GetBaseException().Message)" }
    [void]$waiting.Remove($path)
}

# Left by a run that was cut off, and never in use.
function Remove-Leftovers {
    $left = @($ours + 'EXE\freelancer.ini' | ForEach-Object { "$GameDir\$_$new" } | Where-Object { [IO.File]::Exists($_) })
    if ([IO.Directory]::Exists($SaveDir)) { $left += @(Get-ChildItem -LiteralPath $SaveDir -Force | Where-Object { $_.Name -like "*.fl$new" } | ForEach-Object { $_.FullName }) }
    foreach ($path in $left) {
        [IO.File]::Delete($path)
    }
}

# --- the game's list of files -------------------------------------------------------------------
# One line of an .ini as section, or as key and value. A comment does not count.
function Split-Line($line) {
    $plain = ($line -split ';')[0].Trim($space)
    if ($plain.Length -and $plain[0] -eq '[') { return @{ section = ($plain.Substring(1) -split '\]')[0].Trim($space) } }
    $at = $plain.IndexOf([char]'=')
    if ($at -lt 0) { return @{ key = $plain; value = '' } }
    @{ key = $plain.Substring(0, $at).Trim($space); value = $plain.Substring($at + 1).Trim($space) }
}

# Every line with its line end, so that nothing else moves by a byte.
function Split-List($text) {
    $section = ''
    foreach ($line in [regex]::Matches($text, '[^\n]*\n|[^\n]+$')) {
        $part = Split-Line $line.Value
        if ($part.ContainsKey('section')) { $section = $part.section }
        $file = ''  # which of our files the line names
        if ($part.key) { foreach ($row in $lines) { if ($row.section -eq $section -and $row.key -eq $part.key -and $row.value -eq $part.value) { $file = $(if ($row.key -eq 'DLL') { 'EXE\' } else { 'DATA\' }) + $row.value } } }
        [pscustomobject]@{ text = $line.Value; section = $section; key = $part.key; value = $part.value; file = $file }
    }
}
function Test-Dll($entry) { $entry.section -eq 'Resources' -and $entry.key -eq 'DLL' }

# The list with those of our lines that it lacks, each behind the last one of its kind. What is there stays where it is.
function Add-Lines($entries) {
    $all = New-Object Collections.Generic.List[object]
    foreach ($entry in $entries) { $all.Add($entry) }
    $nl = if (@($entries | Where-Object { $_.text.EndsWith("`r`n") }).Count) { "`r`n" } else { "`n" }
    foreach ($row in $lines) {
        $last = -1; $there = $false
        for ($i = 0; $i -lt $all.Count; $i++) {
            if ($all[$i].section -eq $row.section -and $all[$i].key -eq $row.key) { $last = $i; if ($all[$i].value -eq $row.value) { $there = $true } }
        }
        if ($there) { continue }
        if ($last -lt 0) { Stop-With "EXE\freelancer.ini has no '$($row.key)' line under [$($row.section)], so this does not look like the file of Freelancer: HD Edition. Nothing was changed." }
        if (-not $all[$last].text.EndsWith("`n")) { $all[$last].text += $nl }
        $all.Insert($last + 1, [pscustomobject]@{ text = "$($row.key) = $($row.value)$nl"; section = $row.section; key = $row.key; value = $row.value; file = '' })
    }
    $all
}

# --- the saves ------------------------------------------------------------------------------------
# Where the game keeps them. This is the rule the plugin goes by, fl::SaveFolder in src\fldata\savegame.cpp, and
# tests\test_pack.cpp holds the two together.
function Get-SaveFolder {
    $name = 'Freelancer'; $inGame = $false; $in = $false
    if ([IO.File]::Exists("$GameDir\EXE\flplusplus.ini")) {
        foreach ($line in (Read-Text "$GameDir\EXE\flplusplus.ini") -replace '^\xEF\xBB\xBF' -split '\n') {
            $part = Split-Line $line
            if ($part.ContainsKey('section')) {
                $in = $part.section -eq 'flplusplus'; $seen = @{}
                if ($in) { $inGame = $false }
            } elseif ($in -and $part.key -and -not $seen[$part.key]) {  # the first line of a kind counts
                $seen[$part.key] = $true
                $value = ($part.value -split ',')[0].Trim($space)
                if ($part.key -eq 'save_folder_name' -and $value) { $name = $value }
                if ($part.key -eq 'save_in_directory') { $inGame = $value -eq 'true' }
            }
        }
    }
    if ($inGame) { return "$GameDir\SAVE\Accts\SinglePlayer" }
    $bytes = $latin.GetBytes($name)
    try { $name = (New-Object Text.UTF8Encoding $false, $true).GetString($bytes) } catch { $name = [Text.Encoding]::GetEncoding(0).GetString($bytes) }
    try { [IO.Path]::Combine("$Documents\My Games", $name, 'Accts\SinglePlayer') } catch { "$Documents\My Games\$name\Accts\SinglePlayer" }
}
function Get-Saves { if ([IO.Directory]::Exists($SaveDir)) { Get-ChildItem -LiteralPath $SaveDir -Force | Where-Object { -not $_.PSIsContainer -and $_.Extension -eq '.fl' } } }

# How the original game writes a save: each byte mixed with a running key, behind a mark. The same once more undoes it.
function Convert-Bytes([byte[]]$bytes) {
    $gene = 0x47, 0x65, 0x6E, 0x65
    for ($i = 0; $i -lt $bytes.Length; $i++) { $bytes[$i] = $bytes[$i] -bxor ((($gene[$i % 4] + $i) -band 0xFF) -bor 0x80) }
    , $bytes
}

# Those saves that name a module, each with its text without, the modules of before among them. When those were armor the game was seen to
# write one as  equip = 2554131846, , 1  where it was fitted and as  cargo = 2186300868, 1, , , 0  in the hold. If a module is still named
# in what is left, in whatever line, it is in a form this does not know, and taking the game's modules away would leave it there.
function Get-Aboard($saves) {
    $all = @($modules) + $former
    $names = ($all | ForEach-Object { $_.hash; [regex]::Escape($_.nickname) }) -join '|'
    $line = "(?mi)^[ \t]*(?:equip|cargo)[ \t]*=[ \t]*(?:$names)[ \t]*(?:,[^\r\n]*)?(?:\r?\n|\r?\z)"
    $any = "(?i)(?<![\w.])(?:$names|$(($all | ForEach-Object { [long]$_.hash - 4294967296 }) -join '|'))(?!\w)"  # the number with a sign too
    foreach ($save in $saves) {
        $text = $read[$save.Name]
        $mixed = $text.Length -gt 4 -and $text.Substring(0, 4) -ceq 'FLS1'
        if ($mixed) { $text = $latin.GetString((Convert-Bytes $latin.GetBytes($text.Substring(4)))) }
        $after = [regex]::Replace($text, $line, '')
        $odd = [regex]::Match($after, $any)
        if ($odd.Success) {
            $before = $after.Substring(0, $odd.Index) -split '\n'
            $what = $before[-1] + ($after.Substring($odd.Index) -split '\r?\n')[0]
            Stop-With ("$($save.FullName) names a module in a way that this script does not know:`n`n  line $($before.Count): $($what.Trim($space))`n`n" +
                "It cannot take that out, and a save that names something the game does not have may not load. $state`n`n" +
                "Leave the modules in the game and report that line: README.txt of TradeView says where. If you do not need that save, move it out of its folder and run '$bat' again.")
        }
        if (Test-Same $after $text) { continue }
        if ($mixed) { $after = 'FLS1' + $latin.GetString((Convert-Bytes $latin.GetBytes($after))) }
        @{ path = $save.FullName; name = $save.Name; text = $after; time = $save.LastWriteTimeUtc }
    }
}

# --- which game, which saves ----------------------------------------------------------------------
while (-not (Test-Game $GameDir)) {
    if ($Yes) { Stop-With "'$GameDir' is not a Freelancer folder: it has to hold EXE\Freelancer.exe and EXE\freelancer.ini. $state" }
    if ($GameDir) { Write-Host "That is not a Freelancer folder: $GameDir" }
    $GameDir = Get-Answer 'Your Freelancer folder, the one that holds EXE and DATA'
    if (-not $GameDir) { Stop-With "Cancelled. $state" }
}
$GameDir = (Resolve-Path -LiteralPath $GameDir).ProviderPath.TrimEnd('\')
if (-not $SaveDir) { $SaveDir = Get-SaveFolder }
Write-Host "Game:   $GameDir"
if ($Mode -eq 'where') { Write-Host "Saves:  $SaveDir"; exit 0 }
Stop-IfRunning

# --- how the game stands ----------------------------------------------------------------------------
$list = "$GameDir\EXE\freelancer.ini"
$now = Read-Text $list
$entries = @(Split-List $now)
$named = @($entries | Where-Object { $_.file } | ForEach-Object { $_.file } | Select-Object -Unique)
$there = @($ours | Where-Object { [IO.File]::Exists("$GameDir\$_") })
$lost = @($named | Where-Object { $there -notcontains $_ })
$whole = $named.Count -eq $ours.Count -and $there.Count -eq $ours.Count
$behind = @(); $seenOurs = $false  # the DLLs of others that stand behind ours
foreach ($entry in $entries) {
    if (-not (Test-Dll $entry)) { continue }
    if ($entry.file) { $seenOurs = $true } elseif ($seenOurs) { $behind += $entry.value }
}
$stays = $behind.Count -gt 0  # what the removal does with the game
$without = -join ($entries | Where-Object { -not $_.file -or ($stays -and $_.file -eq $dll) } | ForEach-Object { $_.text })
$delete = @($there | Where-Object { -not ($stays -and $_ -eq $dll) })
$inGame = -not (Test-Same $without $now) -or $delete.Count
$back = $stays -and $there -notcontains $dll

# --- the saves --------------------------------------------------------------------------------------
while ($true) {
    $saves = @(Get-Saves)
    $played = @($saves | Where-Object { $_.Name -ne 'Restart.fl' } | Sort-Object LastWriteTime)  # that one is what a new game starts from
    Write-Host "Saves:  $SaveDir"
    if ($elevated -and (Test-In $SaveDir $Documents)) { Write-Host "        You run this as administrator, so this is the Documents folder of $([Security.Principal.WindowsIdentity]::GetCurrent().Name). If you play under another name, your saves are not in it." -ForegroundColor Yellow }
    if ($played.Count) {
        $newest = $played[-1].LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        Write-Host "        saved games: $($saves.Count), the newest from $newest"
        break
    }
    if ($Mode -eq 'install' -or $NoSaves -or -not $inGame) { break }  # with nothing to take out of the game there is nothing to ask
    $why = "No saved games were found there.`nThe modules have to be out of your saves before they are taken out of the game: a save that still names one may not load."
    if ($Yes) { Stop-With "$why`n$state`nIf your saves are somewhere else, add  -SaveDir ""the folder with your .fl files"" . If you have none, add  -NoSaves ." }
    Write-Host "`n$why`n`nWhere are your saves? Give the folder that holds the .fl files.`nIf you have none, or do not need them any more, write NONE.`nPress Enter alone to stop.`n" -ForegroundColor Yellow
    $answer = Get-Answer 'Folder, or NONE'
    if (-not $answer) { Stop-With "Cancelled. $state" }
    if ($answer -eq 'none') { $NoSaves = $true; break }
    $SaveDir = $answer.TrimEnd('\')
}


$backup = "$GameDir\_TradeView-modules_backup"
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
for ($i = 2; (Test-Path -LiteralPath "$backup\saves_$stamp") -or (Test-Path -LiteralPath "$backup\freelancer_$stamp.ini"); $i++) { $stamp = ($stamp -split '-')[0] + "-$i" }
$gone = "EXE\freelancer.ini names files of the modules that are not there: $($lost -join ', ').`nMost likely another mod has put an old copy of that list back."

if ($Mode -eq 'install') {
    # --- in -------------------------------------------------------------------------------------------
    # The files of before have the same names. Written over them, the game would not know the old modules any more while saves name them.
    if (@($ours[1..3] | Where-Object { [IO.File]::Exists("$GameDir\$_") -and (Read-Text "$GameDir\$_") -match 'tv_module_' }).Count) {
        Stop-With ("This game has the six separate modules that TradeView had before there was one ship's computer. They have to be out of the game and out of your saves first.`n" +
            "Run 'Remove modules.bat' of this pack, then 'Install modules.bat' again. If you want part of their price back, sell them in the game before that, and save. $state")
    }
    $after = @(Add-Lines $entries)
    $slot = 0  # resources.dll is number 0 without being listed
    foreach ($entry in $after) { if (Test-Dll $entry) { $slot++; if ("EXE\$($entry.value)" -eq $dll) { break } } }
    $write = [ordered]@{}
    foreach ($file in $ours) {
        $text = Read-Text "$pack\files\$file"
        if ($file -match 'tv_(equip|good)\.ini$') {
            $text = [regex]::Replace($text, '(?m)^(ids_(?:name|info) = )(\d+)', { param($m) $m.Groups[1].Value + ($slot * 65536 + [int]$m.Groups[2].Value % 65536) })
            foreach ($needed in [regex]::Matches($text, '(?m)^(?:item_icon|shop_archetype) = (\S+)')) {
                if (-not [IO.File]::Exists("$GameDir\DATA\$($needed.Groups[1].Value)")) { Stop-With "The game has no DATA\$($needed.Groups[1].Value), which the modules use. $state" }
            }
        }
        if ($there -notcontains $file -or -not (Test-Same (Read-Text "$GameDir\$file") $text)) { $write["$GameDir\$file"] = $text }
    }
    $text = -join ($after | ForEach-Object { $_.text })
    $relist = -not (Test-Same $text $now)
    if ($relist) { $write[$list] = $text }  # last: until this line the game does not look at the files
    if (-not $write.Count) {
        Write-Host "`nThe modules are in the game and everything is in order. $state" -ForegroundColor Green
        exit 0
    }
    if ($lost.Count) { Write-Host "`n$gone`nThey are put in again. If you had taken the modules out and want it to stay so, stop here and run 'Remove modules.bat'." -ForegroundColor Yellow }
    elseif ($there.Count -gt 1 -and -not $named.Count) { Write-Host "`nThe modules' files are there, but EXE\freelancer.ini does not name them. Most likely another mod has put an old copy of that list back.`nThe lines are put in again." -ForegroundColor Yellow }
    if (-not $Yes -and (Get-Answer "Put the ship's computer into this game, for sale in six levels? (y/n)") -notmatch '^[yY]') { Stop-With "Cancelled. $state" }

    Stop-IfRunning  # once more: it can have been started while the question stood
    Remove-Leftovers
    foreach ($path in $write.Keys) { Write-New $path $write[$path] }
    if ($relist) {
        [IO.Directory]::CreateDirectory($backup) | Out-Null
        Write-Bytes "$backup\freelancer_$stamp.ini" ([IO.File]::ReadAllBytes($list)) ([IO.File]::GetLastWriteTimeUtc($list))
    }
    foreach ($path in @($write.Keys)) {
        Use-New $path
        $state = if ($named.Count -gt 1) { "Some of the modules' files are new and some are old, so their names can be wrong. Do not start the game before this is finished." }
        else { "EXE\freelancer.ini is as it was, so the game does not look at the modules' files yet. You can play." }
    }
    Write-Host "`nThe modules are in the game. Text DLL number: $slot." -ForegroundColor Green
    if ($relist) { Write-Host "A copy of EXE\freelancer.ini as it was: $backup\freelancer_$stamp.ini" }
    Write-Host "After another mod has been installed or removed, run this again before you start the game."
    exit 0
}

# --- out -----------------------------------------------------------------------------------------------
$read = @{}  # every save as it is now: what is done to them goes by this, and holds only as long as they stay like it
foreach ($save in $saves) { $read[$save.Name] = Read-Text $save.FullName }
$aboard = @(Get-Aboard $saves)
$relist = -not (Test-Same $without $now)
$why = "TVModules.dll stays, in EXE and in the list in EXE\freelancer.ini, because $($behind -join ' and ') stands behind it there. The game finds a mod's texts by the place of its DLL in that list, so without ours the other mod would have wrong names. It holds the modules' names and nothing else, and nothing uses it now. When the other mod is gone, run this again and it goes too."
$elsewhere = "Saves that are kept anywhere else were not looked at, and neither were copies. If one of them has a module aboard, it may not load without the modules in the game. Before you load it run 'Install modules.bat', or run this again with the folder it is in:`n  ""Remove modules.bat"" -SaveDir ""the folder"""
Write-Host $(if ($played.Count) { "Saves with a module aboard: $($aboard.Count) of $($saves.Count)." } else { 'No saves were looked at.' })

if (-not $inGame -and -not $aboard.Count -and -not $back) {
    Write-Host "`nThere is nothing to remove: $(if ($stays) { 'the modules are out of the game already' } else { 'the modules are not in this game' })$(if ($played.Count) { ', and none of these saves has one aboard' }). $state" -ForegroundColor Green
    if ($stays) { Write-Host "`n$why" -ForegroundColor Yellow }
    Write-Host "`n$elsewhere"
    exit 0
}
if ($lost.Count) { Write-Host "`n$gone`nThat is put right now." -ForegroundColor Yellow }
if (-not $Yes) {
    $question = 'Put EXE\TVModules.dll back? (y/n)'
    if ($inGame -or $aboard.Count) {
        Write-Host "`nThe modules go without payment. If you want part of the price back, answer n, $(if (-not $whole) { "put them in again with 'Install modules.bat', " })sell them in the game, save there, and run this again." -ForegroundColor Yellow
        if ($played.Count -and -not (Test-In $SaveDir $GameDir)) { Write-Host 'The saves in that folder belong to every Freelancer on this computer that does not keep its own (save_in_directory in EXE\flplusplus.ini). The modules go out of them for each of those games.' -ForegroundColor Yellow }
        $question = "`nTake the modules out of this game$(if ($played.Count) { " and out of the $($saves.Count) saves in $SaveDir, the newest from $newest" } else { ', without looking at any saves' })? (y/n)"
    }
    if ((Get-Answer $question) -notmatch '^[yY]') { Stop-With "Cancelled. $state" }
}

Stop-IfRunning
# The game can have been started and closed again while the question stood. Then a save would get its older text back, and one that has
# a module only since then would keep it.
$at = @(Get-Saves)
$changed = @(@($at | Where-Object { -not $read.ContainsKey($_.Name) -or -not (Test-Same $read[$_.Name] (Read-Text $_.FullName)) } | ForEach-Object { $_.Name }) +
    @($read.Keys | Where-Object { @($at | ForEach-Object { $_.Name }) -notcontains $_ }) | Sort-Object)
if (-not (Test-Same (Read-Text $list) $now)) { $changed += 'EXE\freelancer.ini' }
if ($changed.Count) { Stop-With "What this read before it asked is not what is there now. Most likely the game was played in between.`nChanged since then: $($changed -join ', ')`n$state`n`nRun '$bat' again, and answer before you play." }
Remove-Leftovers
foreach ($file in $delete) { Test-Change "$GameDir\$file" }
if ($back) { Write-New "$GameDir\$dll" (Read-Text "$pack\files\$dll") }
if ($relist) { Write-New $list $without }
foreach ($save in $aboard) { Write-New $save.path $save.text $save.time }
if ($aboard.Count) {
    [IO.Directory]::CreateDirectory("$backup\saves_$stamp") | Out-Null
    foreach ($save in $aboard) {
        Write-Bytes "$backup\saves_$stamp\$($save.name)" ([IO.File]::ReadAllBytes($save.path)) $save.time
    }
}
if ($relist) {
    [IO.Directory]::CreateDirectory($backup) | Out-Null
    Write-Bytes "$backup\freelancer_$stamp.ini" ([IO.File]::ReadAllBytes($list)) ([IO.File]::GetLastWriteTimeUtc($list))
}

# The saves first: as long as one names a module, the game has to know it.
$done = 0
$out = if ($played.Count) { 'No save has a module aboard.' } else { 'No saves were looked at.' }
foreach ($save in $aboard) {
    Use-New $save.path
    $done++
    $out = "The modules are out of $done of the $($aboard.Count) saves that had one. Copies of those saves as they were: $backup\saves_$stamp"
    $state = "$out`n" + $(if ($whole) { 'The modules are still in the game, so no save names an item that the game does not know. You can play.' } else { 'The game does not have all of the modules. Do not start it before this is finished.' })
}
if ($waiting.Contains("$GameDir\$dll")) { Use-New "$GameDir\$dll" }
if ($relist) { Use-New $list }
foreach ($file in $delete) {
    $left = @($delete | Where-Object { [IO.File]::Exists("$GameDir\$_") })
    $state = "$out`nThe modules are out of the game: EXE\freelancer.ini does not name them any more. You can play.`nOf its files these are still there, and the game does not look at them: $($left -join ', ')"
    try {
        [IO.File]::Delete("$GameDir\$file")
    } catch { throw "$GameDir\$file - $($_.Exception.GetBaseException().Message)" }
}

if ($aboard.Count) { Write-Host "`nSaves: looked at $($saves.Count), took the modules out of $($aboard.Count). Copies of those $($aboard.Count) as they were: $backup\saves_$stamp" }
elseif ($played.Count) { Write-Host "`nSaves: looked at $($saves.Count), changed none." }
$end = if ($inGame) { 'The modules are out of the game.' } elseif ($aboard.Count) { 'The modules are out of your saves. The game did not have them any more.' } else { 'The modules were out of the game already.' }
Write-Host "`n$end$(if ($back) { ' EXE\TVModules.dll was missing and is there again.' })" -ForegroundColor Green
if ($stays) { Write-Host "`n$why" -ForegroundColor Yellow }
Write-Host "`n$elsewhere"
exit 0
