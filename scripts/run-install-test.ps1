<#
.SYNOPSIS
    Tests scripts\install.ps1 against a made-up install folder under build\. No real install is
    touched.

.DESCRIPTION
    The made-up folder holds an EXE\dacom.ini shaped like Freelancer: HD Edition's (CRLF lines, a
    [Libraries] section that ends with a blank line and an @include, more sections after it) and
    an empty EXE\Freelancer.exe. Prints PASS/FAIL per check; the exit code is the number failed.
    The installer runs in PowerShell 7 and, where it says so, in Windows PowerShell as well.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$install = Join-Path $PSScriptRoot 'install.ps1'
$dist = Join-Path $root 'dist'
$fake = Join-Path $root 'build\x86\fake-install'
$exe = Join-Path $fake 'EXE'
$script:checks = 0
$script:failed = 0

function Check([bool]$Ok, [string]$What) {
    $script:checks++
    if (-not $Ok) { $script:failed++ }
    Write-Host ("{0}  {1}" -f $(if ($Ok) { 'PASS' } else { 'FAIL' }), $What)
}

$original = @(
    '; test copy', '', '[DACOM]', 'IgnoreDACOMEnv = true', '',
    '[Libraries]', ';;;dosfile.dll', "ReadFile.dll`t;optimized read-only version of dosfile.dll", 'x86math.dll',
    ';LightingBugFix.dll', 'VersionText.dll', '',
    ';;EMAURER now include any DLLs used only in development.', '@include FL_DevOnlyLibs.ini', '',
    '[System]', 'VMeshLibrary', 'DirectX8 ; implements IID_IRenderPipeline', ''
) -join "`r`n"

function New-FakeInstall {
    if (Test-Path -LiteralPath $fake) { Remove-Item -Recurse -Force -LiteralPath $fake }
    [IO.Directory]::CreateDirectory($exe) | Out-Null
    [IO.File]::WriteAllText((Join-Path $exe 'dacom.ini'), $original, [Text.Encoding]::GetEncoding(28591))
    [IO.File]::WriteAllBytes((Join-Path $exe 'Freelancer.exe'), [byte[]]@())
}
function Dacom { [IO.File]::ReadAllText((Join-Path $exe 'dacom.ini'), [Text.Encoding]::GetEncoding(28591)) }
function IniValue([string]$Key) {
    if (-not (Test-Path (Join-Path $exe 'TradeView.ini'))) { return '<no ini>' }
    $line = @(Get-Content (Join-Path $exe 'TradeView.ini') | Where-Object { $_ -match "^\s*$Key\s*=" })
    if ($line.Count -ne 1) { return "<$($line.Count) lines>" }
    return ($line[0] -split '=', 2)[1].Trim()
}
# Runs the installer in a shell of its own, as a person would; returns its exit code.
function Install([string[]]$More) {
    & pwsh -NoProfile -NonInteractive -File $install -GameDir $fake @More *> (Join-Path $root 'build\x86\install-test.log')
    return $LASTEXITCODE
}

# --- a first install, asking for everything ---------------------------------------------------
New-FakeInstall
Check ((Install @('-Show', 'all')) -eq 0) 'first install: the script succeeds'
Check ((Test-Path (Join-Path $exe 'TradeView.dll')) -and (Get-FileHash (Join-Path $exe 'TradeView.dll')).Hash -eq (Get-FileHash (Join-Path $dist 'TradeView.dll')).Hash) 'first install: TradeView.dll is the one from dist'
Check ((IniValue 'show') -eq 'all') 'first install: the ini says show = all'
Check ((IniValue 'hotkey') -eq '122') 'first install: the rest of the ini is the shipped one'
$expected = $original.Replace("VersionText.dll`r`n", "VersionText.dll`r`nTradeView.dll`r`n")
Check ((Dacom) -ceq $expected) 'first install: dacom.ini gained one line, after the last library and before the @include, and nothing else changed'
Check ((Test-Path (Join-Path $exe 'dacom.ini.bak')) -and [IO.File]::ReadAllText((Join-Path $exe 'dacom.ini.bak'), [Text.Encoding]::GetEncoding(28591)) -ceq $original) 'first install: dacom.ini.bak is the file as it was'

# --- again, with the other choice, after the player changed a setting ------------------------------
(Get-Content (Join-Path $exe 'TradeView.ini')) -replace '^hotkey = 122$', 'hotkey = 123' | Set-Content (Join-Path $exe 'TradeView.ini')
Check ((Install @('-Show', 'visited')) -eq 0) 'second install: the script succeeds'
Check ((Dacom) -ceq $expected) 'second install: dacom.ini still has the line once'
Check ([IO.File]::ReadAllText((Join-Path $exe 'dacom.ini.bak'), [Text.Encoding]::GetEncoding(28591)) -ceq $original) 'second install: the backup is still the original, not the changed file'
Check ((IniValue 'show') -eq 'visited') 'second install: the ini now says show = visited'
Check ((IniValue 'hotkey') -eq '123') "second install: the player's own settings are kept"

# --- without a choice: what is there stays -------------------------------------------------------
Install @('-Show', 'all') | Out-Null
Check ((Install @()) -eq 0 -and (IniValue 'show') -eq 'all') 'install without -Show: the choice already in the ini is kept'

# --- an ini from before the setting existed ---------------------------------------------------------
Set-Content (Join-Path $exe 'TradeView.ini') @('; old file', '[TradeView]', 'hotkey = 121', 'diagnostics = 0')
Check ((Install @('-Show', 'all')) -eq 0 -and (IniValue 'show') -eq 'all' -and (IniValue 'hotkey') -eq '121') 'install over an older ini: show is added, the rest kept'
$iniLines = @(Get-Content (Join-Path $exe 'TradeView.ini'))
Check ([array]::IndexOf($iniLines, '[TradeView]') -ge 0 -and ($iniLines | Select-String '^show = all$').LineNumber -gt [array]::IndexOf($iniLines, '[TradeView]')) 'install over an older ini: the new line is inside the [TradeView] section'

# --- settings that are new since the ini was written -------------------------------------------------
# The older ini above had three settings; the shipped one has more. They are added with the notes
# the shipped file gives them, at the shipped values, and what the player had is not touched.
Check ((IniValue 'sounds') -eq 'game' -and (IniValue 'sound_volume') -eq '1.0' -and (IniValue 'font') -eq 'game' -and (IniValue 'fade_ms') -eq '120' -and (IniValue 'diagnostics_tab') -eq '0' -and (IniValue 'remember') -eq 'on' -and (IniValue 'economy') -eq 'preview' -and (IniValue 'economy_strength') -eq '1.0' -and (IniValue 'modules') -eq 'auto' -and (IniValue 'waypoints') -eq 'on') 'install over an older ini: the settings that are new since are added at their shipped values'
Check ((IniValue 'hotkey') -eq '121' -and (IniValue 'diagnostics') -eq '0' -and $iniLines[0] -eq '; old file') "install over an older ini: the player's own lines are as they were"
$soundsAt = [array]::IndexOf($iniLines, 'sounds = game')
Check ($soundsAt -gt 4 -and ($iniLines[($soundsAt - 4)..($soundsAt - 1)] -join '|') -match "The window's sounds.*game -.*off  - silent") 'install over an older ini: each new setting comes with its note'
Check ((Install @()) -eq 0 -and ((Get-Content (Join-Path $exe 'TradeView.ini')) -join "`n") -ceq ($iniLines -join "`n")) 'installing again adds nothing twice'

# --- taking it out again ---------------------------------------------------------------------------
Check ((Install @('-Uninstall')) -eq 0) 'uninstall: the script succeeds'
Check ((Dacom) -ceq $original) 'uninstall: dacom.ini is byte for byte what it was'
Check (-not (Test-Path (Join-Path $exe 'TradeView.dll')) -and -not (Test-Path (Join-Path $exe 'TradeView.ini'))) 'uninstall: TradeView.dll and TradeView.ini are gone'
Check (Test-Path (Join-Path $exe 'dacom.ini.bak')) 'uninstall: the backup is left where it is'
Check ((Install @('-Uninstall')) -eq 0 -and (Dacom) -ceq $original) 'uninstall twice: nothing left to do, nothing changed'

# --- a first install with nobody to ask ------------------------------------------------------------
New-FakeInstall
Check ((Install @()) -eq 0 -and (IniValue 'show') -eq 'visited') 'first install without -Show and nobody to ask: show = visited'

# --- an existing backup is never overwritten ----------------------------------------------------------
New-FakeInstall
Set-Content (Join-Path $exe 'dacom.ini.bak') 'an older backup'
Install @('-Show', 'visited') | Out-Null
Check ((Get-Content (Join-Path $exe 'dacom.ini.bak') -Raw).Trim() -eq 'an older backup') 'a backup that is already there is not replaced'
Check ((Dacom) -ceq $expected) 'and the install still goes through'

# --- the rest: what a player's folder can look like, and what can go wrong -----------------------------
$latin1 = [Text.Encoding]::GetEncoding(28591)
$dacomFile = Join-Path $exe 'dacom.ini'
$iniFile = Join-Path $exe 'TradeView.ini'
$dllFile = Join-Path $exe 'TradeView.dll'
# Every byte of a file as a letter, or $null when it is not there.
function Bytes([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    return $latin1.GetString([IO.File]::ReadAllBytes($Path))
}
function Put([string]$Path, [string]$Text, $Encoding = $latin1) { [IO.File]::WriteAllBytes($Path, $Encoding.GetBytes($Text)) }
function Files { return (@(Get-ChildItem -LiteralPath $exe | ForEach-Object { $_.Name }) | Sort-Object) -join ' ' }
# As Install, in the shell named; what it said is in $script:said.
function InstallWith([string]$Shell, [string[]]$More) {
    $script:said = & $Shell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $install -GameDir $fake @More *>&1 | Out-String
    return $LASTEXITCODE
}
# Does something while another program has the file open, which lets it be read and not be written.
function While-Held([string]$Path, [scriptblock]$Do) {
    $held = [IO.File]::Open($Path, 'Open', 'Read', 'Read')
    try { & $Do } finally { $held.Close() }
}

# --- a folder with spaces and brackets in its name ---
$usual = $fake, $exe
$script:fake = Join-Path $root 'build\x86\fake-install-2\Games of mine\Freelancer [HD] Edition'
$script:exe = Join-Path $fake 'EXE'
New-FakeInstall
$code = InstallWith 'pwsh' @('-Show', 'all')
Check ($code -eq 0 -and (Bytes (Join-Path $exe 'dacom.ini')) -ceq $expected -and (Bytes (Join-Path $exe 'TradeView.dll')) -ceq (Bytes (Join-Path $dist 'TradeView.dll'))) 'a folder with spaces and brackets in its name: installs'
$code = InstallWith 'pwsh' @('-Uninstall')
Check ($code -eq 0 -and (Bytes (Join-Path $exe 'dacom.ini')) -ceq $original -and (Files) -eq 'dacom.ini dacom.ini.bak Freelancer.exe') "and uninstalls ($(Files))"
Remove-Item -Recurse -Force -LiteralPath (Join-Path $root 'build\x86\fake-install-2')
$script:fake, $script:exe = $usual

# --- a `show` written in the player's own way: a note after it, quotes, a word nobody knows (the plugin shows what was visited then) ---
foreach ($case in @('show = all ; the whole universe', 'everything'), @('show = everything', 'visited'), @('show =', 'visited'), @('SHOW=All', 'everything'), @('show = "all"', 'everything'),
    @('show = visited ; not all', 'visited'), @('show = allx', 'visited')) {
    New-FakeInstall
    Put $iniFile "[TradeView]`r`n$($case[0])`r`nhotkey = 123`r`n"
    $code = InstallWith 'pwsh' @()
    Check ($code -eq 0 -and (Bytes $iniFile).StartsWith("[TradeView]`r`n$($case[0])`r`nhotkey = 123`r`n") -and (IniValue 'remember') -eq 'on') "'$($case[0])' in the player's ini: the script goes through, leaves the line alone and adds the new settings (exit $code)"
    Check ($script:said -match "The window shows: [a-z ]*$($case[1])\b") "and says what the plugin makes of it: $($case[1])"
}

# --- the player's own notes, in whatever way their editor saved them ---
$note = 'fereastr' + [char]0xE3 + ' ' + [char]0x80 + [char]0x9D
$mine = "; mine: $note`r`n[TradeView]`r`nshow = all`r`nhotkey = 123`n; $note`r`n"  # one line ending of the other kind
foreach ($shell in 'pwsh', 'powershell') {
    New-FakeInstall
    Put $iniFile $mine
    $code = InstallWith $shell @()
    Check ($code -eq 0 -and (Bytes $iniFile).StartsWith($mine) -and (IniValue 'remember') -eq 'on') "${shell}: notes with letters beyond ASCII and mixed line endings are byte for byte what they were (exit $code)"
    $before = Bytes $iniFile
    $code = InstallWith $shell @('-Show', 'visited')
    Check ($code -eq 0 -and (Bytes $iniFile) -ceq $before.Replace("show = all`r`n", "show = visited`r`n")) "${shell}: -Show changes that one line and nothing else"
}
New-FakeInstall
Put $iniFile "[TradeView]`nshow = all`nhotkey = 123"
$code = InstallWith 'pwsh' @()
Check ($code -eq 0 -and (Bytes $iniFile).StartsWith("[TradeView]`nshow = all`nhotkey = 123`n`n") -and -not (Bytes $iniFile).Contains("`r")) 'an ini with Unix line endings and none at its end keeps them'
$unicode = [Text.Encoding]::Unicode
New-FakeInstall
Put $iniFile ([char]0xFEFF + "[TradeView]`r`n; fereastr" + [char]0x103 + "`r`nshow = all`r`n") $unicode
$code = InstallWith 'pwsh' @('-Show', 'visited')
$now = $unicode.GetString([IO.File]::ReadAllBytes($iniFile))
Check ($code -eq 0 -and $now.StartsWith([char]0xFEFF + "[TradeView]`r`n; fereastr" + [char]0x103 + "`r`nshow = visited`r`n") -and $now.Contains("`r`nremember = on") -and $now.IndexOf('[TradeView]', 15) -lt 0) 'an ini saved as "Unicode" stays that, and gets the new settings'
$withMark = $latin1.GetString([byte[]](0xEF, 0xBB, 0xBF)) + "; notes`r`n[TradeView]`r`nshow = all`r`n; " + $latin1.GetString([Text.Encoding]::UTF8.GetBytes([string][char]0x103)) + "`r`n"
New-FakeInstall
Put $iniFile $withMark
$code = InstallWith 'pwsh' @()
Check ($code -eq 0 -and (Bytes $iniFile).StartsWith($withMark) -and (IniValue 'remember') -eq 'on') 'and so does one saved as UTF-8 with a mark at its beginning'

# --- dacom.ini: every byte but the one line ---
$mixed = $original.Replace("VMeshLibrary`r`n", "VMeshLibrary`n; " + [char]0xE3 + "`n")
$short = "[System]`r`nVMeshLibrary`r`n[Libraries]`r`nVersionText.dll"
foreach ($case in @($mixed, 'both kinds of line ending'), @($short, 'no line ending after its last library')) {
    New-FakeInstall
    Put $dacomFile $case[0]
    $code = InstallWith 'pwsh' @('-Show', 'all')
    Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $case[0].Replace('VersionText.dll', "VersionText.dll`r`nTradeView.dll")) "a dacom.ini with $($case[1]) gains the one line"
    $code = InstallWith 'pwsh' @('-Uninstall')
    Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $case[0]) 'and is byte for byte what it was after uninstalling'
}

# --- it goes through, or nothing has changed ---
New-FakeInstall
Put $dllFile 'the DLL of an older version'
Put $iniFile "[TradeView]`r`nshow = all`r`n"
$was = Files
function Untouched([bool]$Listed) {
    return (Files) -eq $was -and (Bytes $dacomFile) -ceq $(if ($Listed) { $expected } else { $original }) -and
        (Bytes $dllFile) -ceq 'the DLL of an older version' -and (Bytes $iniFile) -ceq "[TradeView]`r`nshow = all`r`n"
}
foreach ($case in @($dllFile, 'the DLL is in use'), @($iniFile, 'the ini cannot be written'), @($dacomFile, 'dacom.ini cannot be written')) {
    $code = While-Held $case[0] { InstallWith 'pwsh' @('-Show', 'visited') }
    Check ($code -ne 0 -and $script:said -match 'Nothing was changed') "$($case[1]): installing fails and says that nothing was changed (exit $code)"
    Check (Untouched $false) "and nothing was ($(Files))"
}
Put $dacomFile $expected
foreach ($case in @($dllFile, 'the DLL is in use'), @($iniFile, 'the ini is in use'), @($dacomFile, 'dacom.ini cannot be written')) {
    $code = While-Held $case[0] { InstallWith 'pwsh' @('-Uninstall') }
    Check ($code -ne 0 -and $script:said -match 'Nothing was changed' -and (Untouched $true)) "$($case[1]): uninstalling fails, says so, and nothing was changed (exit $code; $(Files))"
}
$code = InstallWith 'pwsh' @('-Uninstall')
Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $original -and (Files) -eq 'dacom.ini Freelancer.exe') "and once they are free all of it goes ($(Files))"
Put $dacomFile "[System]`r`nVMeshLibrary`r`n"
$code = InstallWith 'pwsh' @('-Show', 'all')
Check ($code -ne 0 -and (Files) -eq 'dacom.ini Freelancer.exe' -and (Bytes $dacomFile) -ceq "[System]`r`nVMeshLibrary`r`n") "a dacom.ini without [Libraries] is refused before anything is changed ($(Files))"

# What it says, on one line: the shell breaks a long one, and puts a bar before each part.
function Said { return $script:said -replace '\x1b\[[0-9;]*m', '' -replace '[\s|+]+', ' ' }

# A first install, and something else has a file of that name and lets nobody near it.
New-FakeInstall
$held = [IO.File]::Open($dllFile, 'Create', 'ReadWrite', 'None')
try { $code = InstallWith 'pwsh' @('-Show', 'visited') } finally { $held.Close() }
Check ($code -ne 0 -and $script:said -match 'Nothing was changed' -and (Bytes $dacomFile) -ceq $original -and (Files) -eq 'dacom.ini Freelancer.exe TradeView.dll' -and (Bytes $dllFile) -eq '') "a first install that cannot put the DLL there: dacom.ini does not name it, and the file that was in the way is still there (exit $code; $(Files))"
Check ((Said) -match 'TradeView\.dll is in use: close the game') 'and it says that the file is in use'
New-FakeInstall
(Get-Item -LiteralPath $dacomFile).IsReadOnly = $true
$code = InstallWith 'pwsh' @('-Show', 'visited')
(Get-Item -LiteralPath $dacomFile).IsReadOnly = $false
Check ($code -ne 0 -and $script:said -match 'Nothing was changed' -and (Bytes $dacomFile) -ceq $original -and (Files) -eq 'dacom.ini Freelancer.exe') "a dacom.ini that is read-only: nothing was changed (exit $code; $(Files))"
Check ((Said) -match 'dacom\.ini is read-only' -and (Said) -notmatch 'game running') 'and that is what it says, and not that the game is running'

# The player's ini, read-only: in the way only when there is something to write into it.
New-FakeInstall
Install @('-Show', 'visited') | Out-Null
$whole = Bytes $iniFile
Put $dllFile 'the DLL of an older version'
(Get-Item -LiteralPath $iniFile).IsReadOnly = $true
$code = InstallWith 'pwsh' @()
Check ($code -eq 0 -and (Bytes $dllFile) -ceq (Bytes (Join-Path $dist 'TradeView.dll')) -and (Bytes $iniFile) -ceq $whole -and (Get-Item -LiteralPath $iniFile).IsReadOnly) "an update with a read-only TradeView.ini that has every setting goes through, and leaves it alone (exit $code)"
Put $dllFile 'the DLL of an older version'
$code = InstallWith 'pwsh' @('-Show', 'all')
Check ($code -ne 0 -and (Said) -match 'Nothing was changed' -and (Bytes $dllFile) -ceq 'the DLL of an older version' -and (Bytes $iniFile) -ceq $whole) "one that would have to change it does not (exit $code)"
Check ((Said) -match 'TradeView\.ini is read-only' -and (Said) -notmatch 'game running') 'and says that the file is read-only, and not that the game is running'
(Get-Item -LiteralPath $iniFile).IsReadOnly = $false
$code = While-Held $iniFile { InstallWith 'pwsh' @('-Show', 'all') }
Check ($code -ne 0 -and (Said) -match 'TradeView\.ini is in use: close the game' -and (Said) -notmatch 'read-only|administrator') 'when another program has it open it says that instead'

# A DLL that a program has loaded, as the game has when it was started as administrator and does not show: Windows calls
# it access denied when such a file is to be deleted. (A DLL of Windows stands in for the plugin.)
Add-Type -Namespace Test -Name Loader -MemberDefinition '[DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr LoadLibraryW(string path); [DllImport("kernel32")] public static extern bool FreeLibrary(IntPtr module);'
New-FakeInstall
Put $dacomFile $expected
Copy-Item -LiteralPath (Join-Path $env:SystemRoot 'System32\version.dll') -Destination $dllFile
$loadedBytes = Bytes $dllFile
$loaded = [Test.Loader]::LoadLibraryW($dllFile)
Check ($loaded -ne [IntPtr]::Zero) 'the test has the DLL loaded'
foreach ($shell in 'pwsh', 'powershell') {
    foreach ($more in @('-Show', 'visited'), @('-Uninstall')) {
        $code = InstallWith $shell $more
        Check ($code -ne 0 -and (Said) -match 'Nothing was changed\. \S.*TradeView\.dll is in use: close the game' -and (Said) -notmatch 'administrator' -and (Bytes $dllFile) -ceq $loadedBytes -and (Bytes $dacomFile) -ceq $expected) "${shell}, $($more[0]), with the DLL loaded by a program: says that it is in use, and changes nothing (exit $code)"
    }
}
[Test.Loader]::FreeLibrary($loaded) | Out-Null

# A folder this user may not write to, as a game under C:\Program Files is without administrator rights.
foreach ($had in $false, $true) {
    New-FakeInstall
    if ($had) { Put $dllFile 'the DLL of an older version'; Put $iniFile "[TradeView]`r`nshow = all`r`n"; Put $dacomFile $expected }
    $ways = @(, @('-Show', 'visited'))
    if ($had) { $ways += , @('-Uninstall') }
    $was = Files
    $before = (Bytes $dacomFile), (Bytes $dllFile), (Bytes $iniFile) -join '|'
    $who = '*' + [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
    icacls $exe /deny "${who}:(OI)(CI)(WD,AD,DC,DE,WA,WEA)" /Q | Out-Null
    try {
        foreach ($shell in 'pwsh', 'powershell') {
            foreach ($more in $ways) {
                $code = InstallWith $shell $more
                Check ($code -ne 0 -and (Said) -match 'Nothing was changed\. .*needs administrator rights.*start PowerShell as administrator' -and (Said) -notmatch 'close the game|read-only' -and
                    (Files) -eq $was -and ((Bytes $dacomFile), (Bytes $dllFile), (Bytes $iniFile) -join '|') -ceq $before) "${shell}, $($more[0]), a folder this user may not write to$(if ($had) { ', with an older version in it' }): says so, and changes nothing (exit $code; $(Files))"
            }
        }
    } finally { icacls $exe /remove:d $who /T /Q | Out-Null }
}

# What a right click on the DLL shows.
$about = (Get-Item -LiteralPath (Join-Path $dist 'TradeView.dll')).VersionInfo
Check ($about.CompanyName -ceq 'ZaJinx' -and $about.LegalCopyright -match 'ZaJinx' -and $about.LegalCopyright -match 'MIT' -and $about.ProductName -ceq 'TradeView') "the DLL's properties name the author, the licence and the product ($($about.CompanyName); $($about.LegalCopyright); $($about.ProductName))"
Check ($about.FileDescription -match "ship's computer for Freelancer: HD Edition" -and $about.FileDescription -notmatch 'trade route') "and say what it is ($($about.FileDescription))"
# Which version that has to be is said in src\plugin\version.h. The release's test runs this script in the unpacked archive, which has no
# sources; there it is in the first line of README.txt.
$header = Join-Path $root 'src\plugin\version.h'
$named = if (Test-Path -LiteralPath $header) { [regex]::Match((Get-Content -Raw -LiteralPath $header), 'TV_VERSION_STRING\s+"(\d+\.\d+\.\d+)"') }
    else { [regex]::Match((Get-Content -Raw -LiteralPath (Join-Path $root 'README.txt')), '^TradeView (\d+\.\d+\.\d+)') }
$version = $named.Groups[1].Value
Check ($named.Success -and $about.FileVersion -eq $version -and $about.ProductVersion -eq $version -and $about.FileVersionRaw -eq [version]"$version.0") "and which version ($($about.FileVersion); it has to be $version)"

# --- its lines are those in their own section ---
$elsewhere = $original.Replace("VMeshLibrary`r`n", "VMeshLibrary`r`nTradeView.dll`r`n")
New-FakeInstall
Put $dacomFile $elsewhere
$code = InstallWith 'pwsh' @('-Show', 'visited')
Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $elsewhere.Replace("VersionText.dll`r`n", "VersionText.dll`r`nTradeView.dll`r`n")) 'a TradeView.dll under another section of dacom.ini does not count: the line is added to [Libraries]'
$code = InstallWith 'pwsh' @('-Uninstall')
Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $elsewhere) 'and uninstalling takes out that line and no other'

# Settings without the line [TradeView] above them: the plugin reads none of them, whatever they say.
New-FakeInstall
Put $iniFile "show = all`r`nhotkey = 123`r`n"
$code = InstallWith 'pwsh' @()
$now = Bytes $iniFile
Check ($code -eq 0 -and $now.StartsWith("show = all`r`nhotkey = 123`r`n[TradeView]`r`n") -and $now -match '(?m)^show = visited\r$' -and $now -match '(?m)^hotkey = 122\r$') 'an ini without the line [TradeView]: what is there stays, and the section is added with all its settings'
Check ((Said) -match 'only what you have visited' -and (Said) -match 'had no \[TradeView\] line') 'and the installer says that nothing in it counted, and what the window does show'

# Listed twice, by hand: uninstalling leaves neither, and every other byte.
foreach ($twice in @("VersionText.dll`r`nTradeView.dll`r`nTradeView.dll`r`n", 'one below the other'), @("tradeview.dll ; mine`r`nVersionText.dll`r`n  TradeView.dll`r`n", 'apart, each written differently')) {
    New-FakeInstall
    Put (Join-Path $exe 'dacom.ini') $original.Replace("VersionText.dll`r`n", $twice[0])
    $code = InstallWith 'pwsh' @('-Uninstall')
    Check ($code -eq 0 -and (Dacom) -ceq $original -and (Said) -match 'the 2 TradeView\.dll lines') "TradeView.dll listed twice ($($twice[1])): uninstalling takes both lines out and nothing else (exit $code)"
}

$other = "[Notes]`r`nshow = all`r`nremember = never`r`n[TradeView]`r`nhotkey = 123`r`n[More]`r`nfont = none`r`n"
Put $iniFile $other
$code = InstallWith 'pwsh' @()
$now = Bytes $iniFile
$ours = [regex]::Match($now, '(?s)\[TradeView\]\r\n(.*?)(?=\[More\])').Groups[1].Value
Check ($code -eq 0 -and $now.StartsWith("[Notes]`r`nshow = all`r`nremember = never`r`n[TradeView]`r`n") -and $now.EndsWith("[More]`r`nfont = none`r`n")) 'settings of the same name under other sections of the ini are left alone'
Check ($ours -match '(?m)^show = visited\r$' -and $ours -match '(?m)^remember = on\r$' -and $ours -match '(?m)^font = game\r$' -and $ours -match '(?m)^hotkey = 123\r$' -and $script:said -match 'only what you have visited') 'and do not count: [TradeView] gets its own'

# --- a folder named as another computer's ---
$usual = $fake
$script:fake = '\\localhost\' + $fake.Substring(0, 1) + '$' + $fake.Substring(2)
if (Test-Path -LiteralPath $fake) {
    $unc = $fake
    $script:fake = $usual
    New-FakeInstall
    $script:fake = $unc
    foreach ($shell in 'pwsh', 'powershell') {
        $code = InstallWith $shell @('-Show', 'visited')
        Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $expected -and (Bytes $dllFile) -ceq (Bytes (Join-Path $dist 'TradeView.dll'))) "${shell}: a folder on the network (\\computer\share\...): installs (exit $code)"
        $code = InstallWith $shell @('-Uninstall')
        Check ($code -eq 0 -and (Bytes $dacomFile) -ceq $original) "${shell}: and uninstalls (exit $code)"
    }
} else {
    Write-Host "note  this computer does not share its drives with itself, so a folder on the network was not tried"
}
$script:fake = $usual

# --- what stays behind, and that it says so ---
$real = $env:LOCALAPPDATA
$env:LOCALAPPDATA = Join-Path $root 'build\x86\fake-local'  # the script only names the folder; it is not even made here
New-FakeInstall
$code = InstallWith 'pwsh' @('-Show', 'visited')
Check ($code -eq 0 -and -not $script:said.Contains($env:LOCALAPPDATA)) 'installing says nothing of the folder with the log'
$code = InstallWith 'pwsh' @('-Uninstall')
$env:LOCALAPPDATA = $real
Check ($code -eq 0 -and ($script:said -replace '\s+', ' ').Contains("The log and the ship's memory (computer.db) are left where they are: $(Join-Path $root 'build\x86\fake-local\TradeView')")) "uninstalling says that the log and the ship's memory are left, and where"

# --- Windows PowerShell, which most players have ---
New-FakeInstall
$code = InstallWith 'powershell' @('-Show', 'visited')
$first = Bytes $iniFile
Check ($code -eq 0 -and (Dacom) -ceq $expected -and (IniValue 'show') -eq 'visited' -and (Bytes $dllFile) -ceq (Bytes (Join-Path $dist 'TradeView.dll'))) 'Windows PowerShell: a first install'
Check ($first -ceq (Bytes (Join-Path $dist 'TradeView.ini')).Replace("`r`n", "`n").Replace("`n", "`r`n")) 'Windows PowerShell: the ini is the shipped one, with Windows line endings'
$code = InstallWith 'powershell' @()
Check ($code -eq 0 -and (Dacom) -ceq $expected -and (Bytes $iniFile) -ceq $first) 'Windows PowerShell: installing again changes nothing'
$code = InstallWith 'powershell' @('-Uninstall')
Check ($code -eq 0 -and (Dacom) -ceq $original -and (Files) -eq 'dacom.ini dacom.ini.bak Freelancer.exe') 'Windows PowerShell: and it uninstalls'

# --- the folder left out: it is asked for, as when the .bat file is started with a double click ---
# The answers come from a file, one a line, as if they were typed.
function InstallAsking([string]$Shell, [string[]]$Answers, [string]$More = '') {
    $typed = Join-Path $root 'build\x86\install-answers.txt'
    [IO.File]::WriteAllText($typed, (($Answers + '') -join "`r`n"), [Text.Encoding]::ASCII)
    # The line goes into a file: handed over as it is, its quotes are lost as soon as there is a space in a folder's name.
    $line = Join-Path $root 'build\x86\install-line.cmd'
    [IO.File]::WriteAllText($line, "@$Shell -NoProfile -ExecutionPolicy Bypass -File `"$install`" $More < `"$typed`"`r`n", [Text.Encoding]::ASCII)
    $script:said = & cmd.exe /d /c $line *>&1 | Out-String
    return $LASTEXITCODE
}
foreach ($shell in 'pwsh', 'powershell') {
    foreach ($way in @(@($fake), 'as it is'), @(@("`"$fake\`""), 'in quotes, with a \ at its end'), @(@($exe), 'one folder too deep'), @(@("$fake\no-such", $fake), 'after one that is wrong')) {
        New-FakeInstall
        $code = InstallAsking $shell $way[0] '-Show visited'
        Check ($code -eq 0 -and (Dacom) -ceq $expected -and (Bytes $dllFile) -ceq (Bytes (Join-Path $dist 'TradeView.dll'))) "${shell}: asked for the folder, and given it $($way[1]): installs (exit $code)"
    }
    Check ((Said) -match 'That is not a Freelancer: HD Edition folder.*no-such') "${shell}: and it said what was wrong with the first"
    $code = InstallAsking $shell @($fake) '-Uninstall'
    Check ($code -eq 0 -and (Dacom) -ceq $original) "${shell}: asked for the folder, it uninstalls as well (exit $code)"
    New-FakeInstall
    $code = InstallAsking $shell @('')
    Check ($code -ne 0 -and (Said) -match 'Cancelled\. Nothing was changed\.' -and (Files) -eq 'dacom.ini Freelancer.exe') "${shell}: asked for the folder and given nothing: stops, and nothing was changed (exit $code)"
    $script:said = & $shell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $install *>&1 | Out-String
    Check ($LASTEXITCODE -ne 0 -and (Said) -match '-GameDir') "${shell}: with nobody to ask it says how to name the folder"
    $script:said = & $shell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $install -GameDir "$fake\no-such" *>&1 | Out-String
    Check ($LASTEXITCODE -ne 0 -and (Said) -match 'does not look like a Freelancer install' -and (Said) -notmatch 'install\.ps1|At line|throw|CategoryInfo') "${shell}: a wrong folder: the reason is said, and nothing of the script's insides"
}

# --- refusing what is not an install ---------------------------------------------------------------
Remove-Item (Join-Path $exe 'dacom.ini')
Check ((Install @('-Show', 'all')) -ne 0) 'a folder without EXE\dacom.ini is refused'
& pwsh -NoProfile -NonInteractive -File $install -GameDir (Join-Path $root 'build\x86\no-such-folder') *> $null
Check ($LASTEXITCODE -ne 0) 'a folder that does not exist is refused'
& pwsh -NoProfile -NonInteractive -File $install -GameDir $fake -Show sometimes *> $null
Check ($LASTEXITCODE -ne 0) 'a choice other than visited or all is refused'

Write-Host ""
Write-Host "$script:checks checks, $script:failed failed"
exit $script:failed
