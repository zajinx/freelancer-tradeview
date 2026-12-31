#Requires -Version 7.0
<#
.SYNOPSIS
    Builds TradeView from the sources beside this script and packs the two archives that players download:
    build\release\TradeView-<version>.zip, and TradeView-modules-<version>.zip with the module pack.

.DESCRIPTION
    The DLL in the archive is built here and now. The sources are copied into a new folder,
    build\release-source, and scripts\build.ps1 builds them there from nothing. Whatever lies in dist or in
    build\x86 is not used, so no old DLL, and none from other sources, can get in. That takes a few minutes.
    The version is the one in src\plugin\version.h.

    The archive has the files a player needs, in the folders they have here, because install.ps1
    looks for the DLL in dist beside its own folder:

        README.txt         docs\release\README.txt: how to install and remove it, made for the archive
        LICENSE
        Install TradeView.bat, Remove TradeView.bat
                           both from docs\release: they start scripts\install.ps1 with a double click
        dist\TradeView.dll, dist\TradeView.ini
        scripts\install.ps1
        third_party\...    what is in the DLL from others, and under which licence

    The module pack is what lies in pack\TradeView-modules, with the LICENSE beside it:

        README.txt, LICENSE
        Install modules.bat, Remove modules.bat
        files\...          the four files that go into the game
        setup\...          the script behind the two .bat files, and what it goes by

    pack\make_pack.py makes that folder from the tables in it. Here it is asked whether it still would: it makes
    everything once more, TVModules.dll with it, and each file has to be the one in the folder byte for byte.
    (That DLL holds the names and descriptions and no code. Its source is in make_pack.py.) This needs Python 3.

    In each archive everything is in one folder of the archive's name, so that unpacking does not strew it about.
    What goes in is a list in this script, so nothing gets in by lying in one of these folders.
    Texts get Windows' line endings in it, for the Notepad of older Windows.

    Archives of the same version that are there already are deleted first. Both are made or neither. None is
    made, and the reason is said, when
      - a file is missing;
      - README.md, one of the two README.txt, CMakeLists.txt or the wiki's Version-History.md is about another version;
      - dist\TradeView.ini has a setting that is only for tests ("test_..." or "live");
      - one of the files still has a place marked "TO FILL IN";
      - the module pack is not what make_pack.py makes, or that cannot be found out;
      - the build fails, or its DLL has another version;
      - one of the files names whoever is logged in here, this computer, or a folder of it.

    PowerShell 7 makes the release, and no other: Windows PowerShell would pack the same files in another way.
    Two archives of the same sources are never the same byte for byte, because the DLL says when it was
    built. So each SHA-256 that is printed at the end belongs to this one file, and these files are the ones to
    test and to upload. The test takes the second from beside the first:

        .\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-<version>.zip

.PARAMETER Trial
    Packs them although there are places to fill in, under the names TradeView-<version>-trial.zip and
    TradeView-modules-<version>-trial.zip. For trying the archives out, not for giving them to anybody.

.EXAMPLE
    .\scripts\make-release.ps1
#>
[CmdletBinding()]
param([switch]$Trial)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$latin1 = [Text.Encoding]::GetEncoding(28591)  # one character for each byte
Add-Type -AssemblyName System.IO.Compression

# The licences of Dear ImGui and of its font (both MIT) and of d3d8to9 (BSD) want their text to go with the
# DLL. SQLite is in the public domain and wants nothing; its note says so.
$dll = 'dist\TradeView.dll'
$files = [ordered]@{  # the name in the archive, and the file here
    'README.txt'                          = 'docs\release\README.txt'
    'LICENSE'                             = 'LICENSE'
    'Install TradeView.bat'               = 'docs\release\Install TradeView.bat'
    'Remove TradeView.bat'                = 'docs\release\Remove TradeView.bat'
    $dll                                  = $null  # the one built below
    'dist\TradeView.ini'                  = 'dist\TradeView.ini'
    'scripts\install.ps1'                 = 'scripts\install.ps1'
    'third_party\README.md'               = 'third_party\README.md'
    'third_party\imgui\LICENSE.txt'       = 'third_party\imgui\LICENSE.txt'
    'third_party\proggyclean\LICENSE.txt' = 'third_party\proggyclean\LICENSE.txt'
    'third_party\d3d8\LICENSE.md'         = 'third_party\d3d8\LICENSE.md'
    'third_party\sqlite\README.txt'       = 'third_party\sqlite\README.txt'
}
$modules = [ordered]@{  # the same of the module pack
    'README.txt'                          = 'pack\TradeView-modules\README.txt'
    'LICENSE'                             = 'LICENSE'
    'Install modules.bat'                 = 'pack\TradeView-modules\Install modules.bat'
    'Remove modules.bat'                  = 'pack\TradeView-modules\Remove modules.bat'
    'files\EXE\TVModules.dll'             = 'pack\TradeView-modules\files\EXE\TVModules.dll'
    'files\DATA\equipment\tv_equip.ini'   = 'pack\TradeView-modules\files\DATA\equipment\tv_equip.ini'
    'files\DATA\equipment\tv_good.ini'    = 'pack\TradeView-modules\files\DATA\equipment\tv_good.ini'
    'files\DATA\equipment\tv_market.ini'  = 'pack\TradeView-modules\files\DATA\equipment\tv_market.ini'
    'setup\modules.ps1'                   = 'pack\TradeView-modules\setup\modules.ps1'
    'setup\lines.tsv'                     = 'pack\TradeView-modules\setup\lines.tsv'
    'setup\modules.tsv'                   = 'pack\TradeView-modules\setup\modules.tsv'
}
function Read-Text([string]$File) { return $latin1.GetString([IO.File]::ReadAllBytes((Join-Path $root $File))) }

# --- the version ------------------------------------------------------------------------------------
$header = Read-Text 'src\plugin\version.h'
if ($header -notmatch '(?m)^\s*#define\s+TV_VERSION_STRING\s+"(\d+\.\d+\.\d+)"') { throw 'src\plugin\version.h has no TV_VERSION_STRING like "1.2.3".' }
$version = $Matches[1]
$parts = foreach ($part in 'MAJOR', 'MINOR', 'PATCH') {
    if ($header -notmatch "(?m)^\s*#define\s+TV_VERSION_$part\s+(\d+)") { throw "src\plugin\version.h has no TV_VERSION_$part." }
    $Matches[1]
}

# Whatever goes wrong from here on, nobody shall find an older archive under this name and take it for the new one.
$release = Join-Path $root 'build\release'
New-Item -ItemType Directory -Force $release | Out-Null
foreach ($old in "TradeView-$version.zip", "TradeView-$version-trial.zip", "TradeView-modules-$version.zip", "TradeView-modules-$version-trial.zip") {
    if (Test-Path -LiteralPath (Join-Path $release $old)) { Remove-Item -LiteralPath (Join-Path $release $old) -Force }
}

if (($parts -join '.') -ne $version) { throw "src\plugin\version.h contradicts itself: TV_VERSION_STRING is $version, the three numbers are $($parts -join '.')." }

# --- everything there, and all of one version? -------------------------------------------------------
$says = [ordered]@{  # where each of them says its version; the first place counts
    'README.md'                         = '(?m)^\*\*Version (\d+\.\d+\.\d+)\.\*\*'
    'docs\release\README.txt'           = '\ATradeView (\d+\.\d+\.\d+)\r?\n'
    'pack\TradeView-modules\README.txt' = '\ATradeView modules (\d+\.\d+\.\d+)\r?\n'
    'docs\wiki\Version-History.md'      = '(?m)^## (\d+\.\d+\.\d+)'
    'CMakeLists.txt'                    = '(?m)^project\(TradeView VERSION (\d+\.\d+\.\d+)'
}
$readmes = 'docs\release\README.txt', 'pack\TradeView-modules\README.txt'
$needed = @($files.Values | Where-Object { $_ }) + @($modules.Values) + @($says.Keys) + 'scripts\build.ps1', 'pack\make_pack.py' | Select-Object -Unique
$missing = @($needed | Where-Object { -not (Test-Path -LiteralPath (Join-Path $root $_) -PathType Leaf) })
if ($missing.Count -gt 0) { throw "No release without these files: $($missing -join ', ')." }
$others = foreach ($file in $says.Keys) {
    $match = [regex]::Match((Read-Text $file), $says[$file])
    if (-not $match.Success) { "  $file does not say its version where it is looked for" }
    elseif ($match.Groups[1].Value -ne $version) { "  $file is about version $($match.Groups[1].Value)" }
}
# In a README.txt every version is this one. What it says about earlier ones would be forgotten at the next release.
$others = @($others) + @(foreach ($file in $readmes) {
        [regex]::Matches((Read-Text $file), '\b\d+\.\d+\.\d+\b') | ForEach-Object { $_.Value } |
            Where-Object { $_ -ne $version } | Select-Object -Unique | ForEach-Object { "  $file names version $_" } }) | Where-Object { $_ }
if ($others) { throw "src\plugin\version.h says $version, but`n$($others -join "`n")" }

$testing = @([regex]::Matches((Read-Text 'dist\TradeView.ini'), '(?mi)^[ \t]*(test_\w*|live)[ \t]*=') | ForEach-Object { $_.Groups[1].Value })
if ($testing) { throw "dist\TradeView.ini has what is only for tests: $($testing -join ', ')." }

# --- what goes in, as it goes in ----------------------------------------------------------------------
$archives = [ordered]@{ "TradeView-$version" = $files; "TradeView-modules-$version" = $modules }
$contents = @{}  # by the names as they stand in the archives, folder and all
$times = @{}
$from = [ordered]@{}
foreach ($folder in $archives.Keys) {
    foreach ($name in $archives[$folder].Keys) {
        $file = $archives[$folder][$name]
        if (-not $file) { continue }
        $from["$folder\$name"] = $file
        $text = Read-Text $file
        if ($name -notlike '*.dll') { $text = [regex]::Replace($text, '(?<!\r)\n', "`r`n") }
        $contents["$folder\$name"] = $latin1.GetBytes($text)
        $times["$folder\$name"] = (Get-Item -LiteralPath (Join-Path $root $file)).LastWriteTime
    }
}
$dll = "TradeView-$version\$dll"

$mark = 'TO FILL IN'
$open = foreach ($name in $from.Keys) {
    $count = [regex]::Matches($latin1.GetString($contents[$name]), $mark).Count
    if ($count -gt 0) { "  $($from[$name]): $count" }
}
if ($open -and -not $Trial) { throw "These files still have places marked '$mark':`n$($open -join "`n")`nFill them in first. To try the archive out before that, add -Trial." }

# --- nothing of this computer in it -------------------------------------------------------------------
# Each is looked for as bytes and as Windows' two-byte characters, in the DLL as in the texts.
$personal = [ordered]@{}
$personal["this folder ($root)"] = [regex]::Escape($root) + '|' + [regex]::Escape($root.Replace('\', '/'))
$personal['a folder of a Windows user'] = '[A-Z]:[\\/]+Users[\\/]+[^\\/\s<>"]'
$personal['a folder the source was built in'] = '(?<![A-Z])[A-Z]:[\\/](?:[^\x00-\x1f"<>|*?:]{1,200}[\\/])?(?:src|third_party)[\\/]'  # not the end of https:
foreach ($name in @(@('the user logged in', $env:USERNAME), @('this computer', $env:COMPUTERNAME))) {
    if ("$($name[1])".Length -ge 3) {  # as a word of its own: a shorter one, or a part of a word, is found everywhere
        $personal["the name of $($name[0])"] = '(?<![A-Z0-9])' + [regex]::Escape($name[1]) + '(?![A-Z0-9])'
    }
}
function Test-Personal([string]$Name) {
    $bytes = $contents[$Name]
    $texts = @($latin1.GetString($bytes))
    foreach ($start in 0, 1) {
        $length = $bytes.Length - $start
        $texts += [Text.Encoding]::Unicode.GetString($bytes, $start, $length - $length % 2)
    }
    $found = foreach ($what in $personal.Keys) {
        foreach ($text in $texts) {
            $match = [regex]::Match($text, $personal[$what], 'IgnoreCase, CultureInvariant')
            if (-not $match.Success) { continue }
            $end = $match.Index
            while ($end -lt $text.Length -and $end - $match.Index -lt 160 -and $text[$end] -ge ' ' -and $text[$end] -le '~') { $end++ }
            "  ${Name}: $what, in '$($text.Substring($match.Index, $end - $match.Index))'"
            break
        }
    }
    return $found
}
$found = foreach ($name in $from.Keys) { Test-Personal $name }
if ($found) { throw "These files are not fit to be published:`n$($found -join "`n")" }

# --- the module pack: what its generator makes? ---------------------------------------------------------
$python = Get-Command python, py -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $python) { throw 'No archive was made: Python 3 is not there, and pack\make_pack.py has to say whether the module pack is what it makes.' }
$said = & $python.Source (Join-Path $root 'pack\make_pack.py') --check *>&1 | Out-String
if ($LASTEXITCODE -ne 0) { throw "No archive was made. $($said.Trim())" }
Write-Host $said.Trim()

# --- the DLL, built from the sources that are here -----------------------------------------------------
# In a folder of its own and from nothing: a build that goes on from an earlier one goes by the times of the files,
# and takes a changed source with an old time for one that it has built already.
$source = Join-Path $root 'build\release-source'
if (Test-Path -LiteralPath $source) { Remove-Item -LiteralPath $source -Recurse -Force }
foreach ($folder in 'scripts', 'dist') { New-Item -ItemType Directory -Force (Join-Path $source $folder) | Out-Null }
foreach ($folder in 'src', 'third_party') { Copy-Item -LiteralPath (Join-Path $root $folder) -Destination $source -Recurse }
foreach ($file in 'CMakeLists.txt', 'scripts\build.ps1', 'dist\TradeView.ini') { Copy-Item -LiteralPath (Join-Path $root $file) -Destination (Join-Path $source $file) }
Write-Host "Building version $version in $source"
try { & (Join-Path $source 'scripts\build.ps1') -NoTests | Out-Host } catch { throw "No archive was made, because the build failed: $($_.Exception.Message)" }
$built = Join-Path $source 'build\x86\bin\Release\TradeView.dll'
if (-not (Test-Path -LiteralPath $built -PathType Leaf)) { throw 'No archive was made: the build made no TradeView.dll.' }

$info = [Diagnostics.FileVersionInfo]::GetVersionInfo($built)
$numbers = '{0}.{1}.{2}' -f $info.FileMajorPart, $info.FileMinorPart, $info.FileBuildPart
if ($info.FileVersion -ne $version -or $numbers -ne $version) {
    $has = if ($info.FileVersion) { "version $($info.FileVersion) ($numbers)" } else { 'no version' }
    throw "The TradeView.dll that was built has $has, and src\plugin\version.h says $version."
}
$contents[$dll] = [IO.File]::ReadAllBytes($built)
$times[$dll] = (Get-Item -LiteralPath $built).LastWriteTime
$found = Test-Personal $dll
if ($found) { throw "The DLL is not fit to be published:`n$($found -join "`n")" }

# --- the archives -----------------------------------------------------------------------------------
$zips = [ordered]@{}
foreach ($folder in $archives.Keys) { $zips[$folder] = Join-Path $release "$folder$(if ($Trial) { '-trial' }).zip" }
try {
    foreach ($folder in $archives.Keys) {
        $stream = [IO.File]::Create("$($zips[$folder]).new")  # they take their names only when both are complete
        try {
            $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
            try {
                foreach ($name in $archives[$folder].Keys) {
                    $entry = $archive.CreateEntry("$folder/" + $name.Replace('\', '/'), [IO.Compression.CompressionLevel]::Optimal)
                    $entry.LastWriteTime = [DateTimeOffset]$times["$folder\$name"]
                    $into = $entry.Open()
                    try { $into.Write($contents["$folder\$name"], 0, $contents["$folder\$name"].Length) } finally { $into.Dispose() }
                }
            } finally { $archive.Dispose() }
        } finally { $stream.Dispose() }
    }
    foreach ($zip in $zips.Values) { Move-Item -LiteralPath "$zip.new" -Destination $zip }
} catch {
    foreach ($zip in $zips.Values) { Remove-Item -LiteralPath "$zip.new", $zip -Force -ErrorAction SilentlyContinue }
    throw "No archive was made, because packing failed: $($_.Exception.Message)"
}
Remove-Item -LiteralPath $source -Recurse -Force

foreach ($folder in $archives.Keys) {
    Write-Host "`nIn the folder ${folder}:"
    foreach ($name in $archives[$folder].Keys) { Write-Host ('  {0,10:N0}  {1}' -f $contents["$folder\$name"].Length, $name) }
}
if ($open) { Write-Warning "A trial, not for publishing: there are places marked '$mark' in`n$($open -join "`n")" }

# Not in the archive, but public with the source.
$notes = foreach ($file in @(Get-Item -LiteralPath (Join-Path $root 'README.md')) + @(Get-ChildItem -LiteralPath (Join-Path $root 'docs\wiki') -Filter '*.md')) {
    $text = [IO.File]::ReadAllText($file.FullName)
    $places = [regex]::Matches($text, $mark).Count
    $pictures = [regex]::Matches($text, '<!-- PICTURE:').Count
    if ($places + $pictures -gt 0) { "  $($file.FullName.Substring($root.Length + 1)): $places to fill in, $pictures notes about pictures" }
}
if ($notes) { Write-Warning "Before the source is published, look at these:`n$($notes -join "`n")" }
Write-Host "`nPacked with PowerShell $($PSVersionTable.PSVersion). The SHA-256 is to be published beside each:"
foreach ($zip in $zips.Values) { Write-Host "$zip`n  $((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash)" }
