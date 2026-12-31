<#
.SYNOPSIS
    Puts TradeView into a Freelancer: HD Edition install, or takes it out again.

.DESCRIPTION
    Copies dist\TradeView.dll and, if there is none yet, dist\TradeView.ini into <GameDir>\EXE,
    and adds the line "TradeView.dll" to the [Libraries] section of EXE\dacom.ini, after the last
    library listed there. Before dacom.ini is changed for the first time it is copied to
    dacom.ini.bak; a backup that is already there is never replaced. No other file of the game is
    touched, and nothing is done while that install's Freelancer.exe is running. If something
    cannot be written, what was changed before it is put back, and the script says so.

    Running it again updates the DLL and keeps the settings in the ini.

.PARAMETER GameDir
    The install: the folder that holds EXE and DATA. Left out, it is asked for.

.PARAMETER Show
    What the window shows.
      visited  only the bases you have landed on (read from the game's save games)
      all      every base in the game
    Left out: a choice already in the ini is kept; otherwise you are asked, or, when there is
    nobody to ask, it is "visited". It can be changed later in EXE\TradeView.ini (show = ...).

.PARAMETER Uninstall
    Removes the line from dacom.ini and deletes TradeView.dll and TradeView.ini. The backup of
    dacom.ini stays, and so does the folder %LOCALAPPDATA%\TradeView with the log and the ship's
    memory (computer.db); the script says where that is.

.EXAMPLE
    .\scripts\install.ps1 -GameDir 'C:\Games\Freelancer HD Edition'
    .\scripts\install.ps1 -GameDir 'C:\Games\Freelancer HD Edition' -Show all
    .\scripts\install.ps1 -GameDir 'C:\Games\Freelancer HD Edition' -Uninstall
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$GameDir,
    [ValidateSet('visited', 'all')]
    [string]$Show,
    [switch]$Uninstall
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$latin1 = [Text.Encoding]::GetEncoding(28591)  # reads and writes every byte as it is

# The reason alone, in a line a player can read, and not where in this script it was found out.
trap { Write-Host $_.Exception.Message -ForegroundColor Red; exit 1 }

function Test-Game([string]$Dir) {
    return $Dir -and (Test-Path -LiteralPath "$Dir\EXE\Freelancer.exe") -and (Test-Path -LiteralPath "$Dir\EXE\dacom.ini")
}
# As it comes out of the Explorer: in quotes, with a \ at its end, or one folder too deep.
function Get-GameDir([string]$Typed) {
    $dir = $Typed.Trim(' ', '"', "'").TrimEnd('\')
    $above = $dir -replace '\\(EXE|DATA)$', ''
    return $(if (-not (Test-Game $dir) -and (Test-Game $above)) { $above } else { $dir })
}
if ($GameDir -eq '') {
    while ($true) {
        Write-Host 'Your Freelancer folder, the one that holds EXE and DATA: paste it here, or drag it into this window, and press Enter.'
        try { $typed = "$(Read-Host 'Folder')" } catch { throw 'Say which folder the game is in: -GameDir "C:\Games\Freelancer HD Edition". Nothing was changed.' }
        $GameDir = Get-GameDir $typed
        if ($GameDir -eq '') { throw 'Cancelled. Nothing was changed.' }
        if (Test-Game $GameDir) { break }
        Write-Host "That is not a Freelancer: HD Edition folder, EXE\Freelancer.exe or EXE\dacom.ini is not in it: $GameDir" -ForegroundColor Yellow
    }
}
$GameDir = Get-GameDir $GameDir
if (-not (Test-Game $GameDir)) {
    throw "'$GameDir' does not look like a Freelancer install: EXE\Freelancer.exe or EXE\dacom.ini is missing. Nothing was changed."
}
$exe = Join-Path $GameDir 'EXE'
$exe = (Resolve-Path -LiteralPath $exe).ProviderPath  # .Path is not one for a folder on the network
$dacom = Join-Path $exe 'dacom.ini'
$dll = Join-Path $exe 'TradeView.dll'
$ini = Join-Path $exe 'TradeView.ini'

$running = @(Get-Process Freelancer -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($exe, [StringComparison]::OrdinalIgnoreCase) })
if ($running.Count -gt 0) {
    throw "Freelancer is running from this install. Close the game first."
}

# --- text files, of which only what is meant to change may change ----------------------------------
# A file as lines, each with the line ending it has, so that written back it is the same byte for byte.
# "Unicode" is what Notepad calls two bytes a letter; Windows reads settings from such a file too.
function Read-Lines([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    $encoding = $latin1
    $mark = ''  # what some editors put at the beginning of a file to say how it is written
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) { $encoding = [Text.Encoding]::Unicode; $mark = [string][char]0xFEFF }
    elseif ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) { $mark = $latin1.GetString($bytes, 0, 3) }
    $text = $encoding.GetString($bytes).Substring($mark.Length)
    $lines = [System.Collections.Generic.List[string]]::new()
    foreach ($line in [regex]::Split($text, '(?<=\n)')) { if ($line -ne '') { $lines.Add($line) } }
    $newline = if ($text -match '\r\n' -or -not $text.Contains("`n")) { "`r`n" } else { "`n" }
    return @{ Lines = $lines; Encoding = $encoding; Mark = $mark; Newline = $newline }
}
function Get-Ending([string]$Line) { if ($Line -match '\r?\n$') { return $Matches[0] } else { return '' } }
# Puts lines in before line $At, with the line ending of the one above them.
function Add-Lines($File, [int]$At, [string[]]$New) {
    $lines = $File.Lines
    $ending = if ($At -gt 0) { Get-Ending $lines[$At - 1] } else { $File.Newline }
    $last = $ending
    if ($ending -eq '') {  # after the end of a file that has none there: it still has none there afterwards
        $ending = $File.Newline
        $lines[$At - 1] += $ending
    }
    for ($i = 0; $i -lt $New.Count; $i++) { $lines.Insert($At + $i, $New[$i] + $(if ($i -eq $New.Count - 1) { $last } else { $ending })) }
}
function Find-Line($Lines, [string]$Pattern) {
    for ($i = 0; $i -lt $Lines.Count; $i++) { if ($Lines[$i] -match $Pattern) { return $i } }
    return -1
}
# The same between the first [$Section] and the section after it: a line of that name elsewhere is not ours.
function Find-InSection($Lines, [string]$Section, [string]$Pattern) {
    $start = Find-Line $Lines "^\s*\[$Section\]"
    if ($start -lt 0) { return -1 }
    for ($i = $start + 1; $i -lt $Lines.Count -and $Lines[$i] -notmatch '^\s*\['; $i++) { if ($Lines[$i] -match $Pattern) { return $i } }
    return -1
}

# --- all of it or nothing --------------------------------------------------------------------------
# What each file held before it was changed ($null: it was not there), in the order they were changed in.
$before = [ordered]@{}
$changing = ''
function Remember([string]$Path) {
    $script:changing = $Path
    $bytes = $null
    if (Test-Path -LiteralPath $Path) { $bytes = [IO.File]::ReadAllBytes($Path) }
    $script:before[$Path] = $bytes  # only now: a file that is there and cannot be read must not count as one that was not
}
function Test-Same([byte[]]$One, [byte[]]$Other) { return [Convert]::ToBase64String($One) -ceq [Convert]::ToBase64String($Other) }
function Save-Lines([string]$Path, $File) {
    Remember $Path
    $bytes = $File.Encoding.GetBytes($File.Mark + ($File.Lines -join ''))
    if ($null -ne $before[$Path] -and (Test-Same $before[$Path] $bytes)) { return }  # nothing to change
    [IO.File]::WriteAllBytes($Path, $bytes)
}
# What stands in the way, as far as that can be told, and what to do about it.
function Get-Advice([Exception]$Cause) {
    if (Test-Path -LiteralPath $changing) {
        # Copying over the DLL and deleting do not mind the mark "read-only"; writing does.
        $minds = $changing -ne $dll -and -not ($Uninstall -and $changing -eq $ini)
        $marked = (Get-Item -LiteralPath $changing -Force).IsReadOnly
        # Opening the file for writing tells more than the error did: Windows says "access denied" of deleting a DLL
        # that a program has loaded too, and the older PowerShell has an error of its own for it.
        if ($minds -or -not $marked) {
            try { [IO.File]::Open($changing, 'Open', 'Write', 'ReadWrite, Delete').Close() } catch { $Cause = $_.Exception.GetBaseException() }
        }
        if ($minds -and $marked -and $Cause -is [UnauthorizedAccessException]) {
            return " $changing is read-only: take that mark off (its properties in the Explorer) and run this again."
        }
    }
    if ($Cause -is [IO.IOException] -and ($Cause.HResult -band 0xFFFF) -in 32, 33) {  # sharing violation, lock violation
        return " $changing is in use: close the game, or the program that has it open, and run this again."
    }
    if ($Cause -is [UnauthorizedAccessException]) {
        return " Writing to $exe needs administrator rights. Right-click the .bat file and choose `"Run as administrator`", or start PowerShell as administrator and run this again."
    }
    return ''
}
function Undo([Exception]$Cause) {
    $Cause = $Cause.GetBaseException()
    $why = $Cause.Message
    $left = @()
    $paths = @($before.Keys)
    [array]::Reverse($paths)
    foreach ($path in $paths) {
        try {
            if ($null -ne $before[$path]) {
                # Most often this is the file that could not be written, and it is as it was.
                if ((Test-Path -LiteralPath $path) -and (Test-Same ([IO.File]::ReadAllBytes($path)) $before[$path])) { continue }
                [IO.File]::WriteAllBytes($path, $before[$path])
            } elseif (Test-Path -LiteralPath $path) {
                Remove-Item -LiteralPath $path -Force
            }
        } catch { $left += $path }
    }
    if ($left.Count -gt 0) { throw "$why This could not be put back as it was: $($left -join ', ')" }
    throw "$why Nothing was changed.$(Get-Advice $Cause)"
}

$dacomFile = Read-Lines $dacom
$ourLine = '^\s*TradeView\.dll\b'
$ours = Find-InSection $dacomFile.Lines 'Libraries' $ourLine

if ($Uninstall) {
    try {
        # The DLL first: while the game has it loaded it cannot be deleted.
        foreach ($file in $dll, $ini) {
            if (Test-Path -LiteralPath $file) {
                Remember $file
                Remove-Item -LiteralPath $file -Force
            }
        }
        # All of them, the last one first: this script writes one, but a hand may have added another.
        $inSection = $false
        $all = @(for ($i = 0; $i -lt $dacomFile.Lines.Count; $i++) {
            if ($dacomFile.Lines[$i] -match '^\s*\[') { $inSection = $dacomFile.Lines[$i] -match '^\s*\[Libraries\]' }
            elseif ($inSection -and $dacomFile.Lines[$i] -match $ourLine) { $i }
        })
        [array]::Reverse($all)
        foreach ($i in $all) {
            # The last line of a file without a line ending there: the one above it had none before it was added.
            if ($i -gt 0 -and (Get-Ending $dacomFile.Lines[$i]) -eq '') { $dacomFile.Lines[$i - 1] = $dacomFile.Lines[$i - 1] -replace '\r?\n$', '' }
            $dacomFile.Lines.RemoveAt($i)
        }
        if ($all.Count -gt 0) { Save-Lines $dacom $dacomFile }
    } catch {
        Undo $_.Exception
    }
    foreach ($file in $dll, $ini) { if ($before.Contains($file)) { Write-Host "Deleted $file" } }
    Write-Host $(if ($all.Count -eq 1) { "Removed the TradeView.dll line from $dacom" } elseif ($all.Count -gt 1) { "Removed the $($all.Count) TradeView.dll lines from $dacom" } else { "dacom.ini has no TradeView.dll line." })
    Write-Host "TradeView is out of this install. (dacom.ini.bak, if there is one, was left alone.)"
    Write-Host "The log and the ship's memory (computer.db) are left where they are: $env:LOCALAPPDATA\TradeView"
    exit 0
}

$source = Join-Path $root 'dist\TradeView.dll'
$shippedIni = Join-Path $root 'dist\TradeView.ini'
if (-not (Test-Path -LiteralPath $source)) { throw "$source is missing. Run scripts\build.ps1 first." }

# --- the one line in dacom.ini -------------------------------------------------------------------
if ($ours -lt 0) {
    $start = Find-Line $dacomFile.Lines '^\s*\[Libraries\]'
    if ($start -lt 0) { throw "$dacom has no [Libraries] section; left as it is." }
    # After the last library named in the section: not after comments, blank lines or an @include.
    $last = $start
    for ($i = $start + 1; $i -lt $dacomFile.Lines.Count -and $dacomFile.Lines[$i] -notmatch '^\s*\['; $i++) {
        if ($dacomFile.Lines[$i] -match '^\s*[^;@\s]') { $last = $i }
    }
    Add-Lines $dacomFile ($last + 1) @('TradeView.dll')
}

# --- what to show --------------------------------------------------------------------------------
$hadIni = Test-Path -LiteralPath $ini
$iniFile = Read-Lines $(if ($hadIni) { $ini } else { $shippedIni })
$iniLines = $iniFile.Lines
if (-not $hadIni) {
    $iniFile.Newline = "`r`n"
    for ($i = 0; $i -lt $iniLines.Count; $i++) { $iniLines[$i] = $iniLines[$i] -replace '\r?\n$', "`r`n" }
}
$noSection = $hadIni -and (Find-Line $iniLines '^\s*\[TradeView\]') -lt 0
$at = Find-InSection $iniLines 'TradeView' '^\s*show\s*='
$choice = $Show
if ($choice -eq '' -and $hadIni -and $at -ge 0) {
    # Nothing asked for, and the player's ini already says: that line stays as it is. The plugin goes by
    # the first word, and takes any but "all" for "visited".
    $choice = if ($iniLines[$at] -match '^\s*show\s*=[\s"'']*all([\s"'';#]|$)') { 'all' } else { 'visited' }
} else {
    if ($choice -eq '') {
        $choice = 'visited'
        if ([Environment]::UserInteractive -and -not [Console]::IsInputRedirected) {
            $answer = Read-Host "Show only the bases you have visited, or everything? [V]isited / [A]ll (Enter = visited)"
            if ($answer -match '^\s*a') { $choice = 'all' }
        }
    }
    if ($at -ge 0) {
        $iniLines[$at] = "show = $choice" + (Get-Ending $iniLines[$at])
    } else {
        $section = Find-Line $iniLines '^\s*\[TradeView\]'
        if ($section -lt 0) {
            Add-Lines $iniFile $iniLines.Count @('[TradeView]')
            $section = $iniLines.Count - 1
        }
        Add-Lines $iniFile ($section + 1) @('; What the window shows: visited (only the bases you have landed on) or all.', "show = $choice")
    }
}

# --- settings that are new since the player's ini was written ---------------------------------------
# Each setting the shipped ini has and the player's lacks is added at the end of the [TradeView]
# section, with the note the shipped file gives it. What the player has is never changed.
$addedKeys = @()
if ($hadIni) {
    $have = @{}
    for ($i = (Find-Line $iniLines '^\s*\[TradeView\]') + 1; $i -lt $iniLines.Count -and $iniLines[$i] -notmatch '^\s*\['; $i++) {
        if ($iniLines[$i] -match '^\s*([A-Za-z_]+)\s*=') { $have[$Matches[1].ToLower()] = $true }
    }
    $new = [System.Collections.Generic.List[string]]::new()
    $note = [System.Collections.Generic.List[string]]::new()
    $inSection = $false
    foreach ($line in @(Get-Content -LiteralPath $shippedIni)) {
        if ($line -match '^\s*\[') { $inSection = $line -match '^\s*\[TradeView\]'; $note.Clear(); continue }
        if (-not $inSection) { continue }
        if ($line -match '^\s*;') { $note.Add($line); continue }
        if ($line -match '^\s*([A-Za-z_]+)\s*=' -and -not $have.ContainsKey($Matches[1].ToLower())) {
            $new.Add('')
            $new.AddRange($note)
            $new.Add($line)
            $addedKeys += $Matches[1]
        }
        $note.Clear()  # a setting or an empty line ends the note above it
    }
    if ($new.Count -gt 0) {
        # The end of the section: before the next one, or the end of the file, without the empty lines there.
        $start = Find-Line $iniLines '^\s*\[TradeView\]'
        $end = $iniLines.Count
        for ($i = $start + 1; $i -lt $iniLines.Count; $i++) {
            if ($iniLines[$i] -match '^\s*\[') { $end = $i; break }
        }
        while ($end -gt $start + 1 -and $iniLines[$end - 1].Trim() -eq '') { $end-- }
        Add-Lines $iniFile $end $new.ToArray()
    }
}

# --- the files -----------------------------------------------------------------------------------
# Until here nothing was changed. The DLL goes first: it is the one that cannot be written while the game runs.
$backup = "$dacom.bak"
$hadBackup = Test-Path -LiteralPath $backup
try {
    Remember $dll
    Copy-Item -LiteralPath $source -Destination $dll -Force
    if (-not (Test-Same ([IO.File]::ReadAllBytes($dll)) ([IO.File]::ReadAllBytes($source)))) { throw "TradeView.dll did not arrive whole in $exe." }
    Save-Lines $ini $iniFile
    if ($ours -lt 0) {
        if (-not $hadBackup) {
            Remember $backup
            Copy-Item -LiteralPath $dacom -Destination $backup
        }
        Save-Lines $dacom $dacomFile
    }
} catch {
    Undo $_.Exception
}
# Not with Get-FileHash: Windows PowerShell does not find it when it was started from PowerShell 7 by way of a .bat file.
$hash = [Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($dll))
Write-Host "Copied TradeView.dll ($([BitConverter]::ToString($hash, 0, 8).Replace('-', '')))"
Write-Host $(if ($hadIni) { "Kept the settings in $ini" } else { "Copied TradeView.ini" })
if ($noSection) { Write-Host "That file had no [TradeView] line, and without it the plugin reads none of its settings. The line is at its end now, with every setting as it ships: whatever you had set goes below it." }
if ($ours -ge 0) {
    Write-Host "dacom.ini already lists TradeView.dll."
} else {
    Write-Host $(if ($hadBackup) { "Kept the backup that is already there: $backup" } else { "Backed up dacom.ini to $backup" })
    Write-Host "Added the line TradeView.dll to [Libraries] in $dacom"
}
Write-Host "The window shows: $(if ($choice -eq 'all') { 'everything' } else { 'only what you have visited' })  (show = ... in TradeView.ini)"
if ($addedKeys.Count -gt 0) { Write-Host "Added to TradeView.ini, new in this version: $($addedKeys -join ', ')" }
Write-Host "Done. F11 opens the window in the game."
