#Requires -Version 7.0
<#
.SYNOPSIS
    Builds TradeView from the sources beside this script and packs build\release\TradeView-<version>.zip,
    the archive that players download.

.DESCRIPTION
    The DLL in the archive is built here and now. The sources are copied into a new folder,
    build\release-source, and scripts\build.ps1 builds them there from nothing. Whatever lies in dist or in
    build\x86 is not used, so no old DLL, and none from other sources, can get in. That takes a few minutes.
    The version is the one in src\plugin\version.h.

    The archive has the files a player needs, in the folders they have here, because install.ps1
    looks for the DLL in dist beside its own folder:

        README.txt         docs\release\README.txt: how to install and remove it, made for the archive
        LICENSE
        dist\TradeView.dll, dist\TradeView.ini
        scripts\install.ps1
        third_party\...    what is in the DLL from others, and under which licence

    All of them are in one folder, TradeView-<version>, so that unpacking does not strew them about.
    What goes in is a list in this script, so nothing gets in by lying in one of these folders.
    Texts get Windows' line endings in it, for the Notepad of older Windows.

    An archive of the same version that is there already is deleted first. No new one is made, and the
    reason is said, when
      - a file is missing;
      - README.md, README.txt, CMakeLists.txt or the wiki's Version-History.md is about another version;
      - dist\TradeView.ini has a setting that is only for tests ("test_..." or "live");
      - one of the files still has a place marked "TO FILL IN";
      - the build fails, or its DLL has another version;
      - one of the files names whoever is logged in here, this computer, or a folder of it.

    PowerShell 7 makes the release, and no other: Windows PowerShell would pack the same files in another way.
    Two archives of the same sources are never the same byte for byte, because the DLL says when it was
    built. So the SHA-256 that is printed at the end belongs to this one file, and this file is the one to
    test and to upload:

        .\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-<version>.zip

.PARAMETER Trial
    Packs it although there are places to fill in, under the name TradeView-<version>-trial.zip. For
    trying the archive out, not for giving it to anybody.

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
    $dll                                  = $null  # the one built below
    'dist\TradeView.ini'                  = 'dist\TradeView.ini'
    'scripts\install.ps1'                 = 'scripts\install.ps1'
    'third_party\README.md'               = 'third_party\README.md'
    'third_party\imgui\LICENSE.txt'       = 'third_party\imgui\LICENSE.txt'
    'third_party\proggyclean\LICENSE.txt' = 'third_party\proggyclean\LICENSE.txt'
    'third_party\d3d8\LICENSE.md'         = 'third_party\d3d8\LICENSE.md'
    'third_party\sqlite\README.txt'       = 'third_party\sqlite\README.txt'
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
foreach ($old in "TradeView-$version.zip", "TradeView-$version-trial.zip") {
    if (Test-Path -LiteralPath (Join-Path $release $old)) { Remove-Item -LiteralPath (Join-Path $release $old) -Force }
}

if (($parts -join '.') -ne $version) { throw "src\plugin\version.h contradicts itself: TV_VERSION_STRING is $version, the three numbers are $($parts -join '.')." }

# --- everything there, and all of one version? -------------------------------------------------------
$says = [ordered]@{  # where each of them says its version; the first place counts
    'README.md'                    = '(?m)^\*\*Version (\d+\.\d+\.\d+)\.\*\*'
    'docs\release\README.txt'      = '\ATradeView (\d+\.\d+\.\d+)\r?\n'
    'docs\wiki\Version-History.md' = '(?m)^## (\d+\.\d+\.\d+)'
    'CMakeLists.txt'               = '(?m)^project\(TradeView VERSION (\d+\.\d+\.\d+)'
}
$needed = @($files.Values | Where-Object { $_ }) + @($says.Keys) + 'scripts\build.ps1' | Select-Object -Unique
$missing = @($needed | Where-Object { -not (Test-Path -LiteralPath (Join-Path $root $_) -PathType Leaf) })
if ($missing.Count -gt 0) { throw "No release without these files: $($missing -join ', ')." }
$others = foreach ($file in $says.Keys) {
    $match = [regex]::Match((Read-Text $file), $says[$file])
    if (-not $match.Success) { "  $file does not say its version where it is looked for" }
    elseif ($match.Groups[1].Value -ne $version) { "  $file is about version $($match.Groups[1].Value)" }
}
# In README.txt every version is this one. What it says about earlier ones would be forgotten at the next release.
$others = @($others) + @([regex]::Matches((Read-Text 'docs\release\README.txt'), '\b\d+\.\d+\.\d+\b') | ForEach-Object { $_.Value } |
        Where-Object { $_ -ne $version } | Select-Object -Unique | ForEach-Object { "  docs\release\README.txt names version $_" }) | Where-Object { $_ }
if ($others) { throw "src\plugin\version.h says $version, but`n$($others -join "`n")" }

$testing = @([regex]::Matches((Read-Text 'dist\TradeView.ini'), '(?mi)^[ \t]*(test_\w*|live)[ \t]*=') | ForEach-Object { $_.Groups[1].Value })
if ($testing) { throw "dist\TradeView.ini has what is only for tests: $($testing -join ', ')." }

# --- what goes in, as it goes in ----------------------------------------------------------------------
$contents = [ordered]@{}
$times = @{}
foreach ($name in $files.Keys) {
    $contents[$name] = $null
    if (-not $files[$name]) { continue }
    $contents[$name] = $latin1.GetBytes([regex]::Replace((Read-Text $files[$name]), '(?<!\r)\n', "`r`n"))
    $times[$name] = (Get-Item -LiteralPath (Join-Path $root $files[$name])).LastWriteTime
}

$mark = 'TO FILL IN'
$open = foreach ($name in $contents.Keys) {
    if (-not $files[$name]) { continue }
    $count = [regex]::Matches($latin1.GetString($contents[$name]), $mark).Count
    if ($count -gt 0) { "  $($files[$name]): $count" }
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
$found = foreach ($name in $contents.Keys) { if ($files[$name]) { Test-Personal $name } }
if ($found) { throw "These files are not fit to be published:`n$($found -join "`n")" }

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

# --- the archive ------------------------------------------------------------------------------------
$zip = Join-Path $release "TradeView-$version$(if ($Trial) { '-trial' }).zip"
$new = "$zip.new"  # takes the name only when it is complete
try {
    $stream = [IO.File]::Create($new)
    try {
        $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
        try {
            foreach ($name in $contents.Keys) {
                $entry = $archive.CreateEntry("TradeView-$version/" + $name.Replace('\', '/'), [IO.Compression.CompressionLevel]::Optimal)
                $entry.LastWriteTime = [DateTimeOffset]$times[$name]
                $into = $entry.Open()
                try { $into.Write($contents[$name], 0, $contents[$name].Length) } finally { $into.Dispose() }
            }
        } finally { $archive.Dispose() }
    } finally { $stream.Dispose() }
    Move-Item -LiteralPath $new -Destination $zip
} catch {
    Remove-Item -LiteralPath $new -Force -ErrorAction SilentlyContinue
    throw "No archive was made, because packing failed: $($_.Exception.Message)"
}
Remove-Item -LiteralPath $source -Recurse -Force

Write-Host ''
Write-Host "In the folder TradeView-${version}:"
foreach ($name in $contents.Keys) { Write-Host ('  {0,10:N0}  {1}' -f $contents[$name].Length, $name) }
if ($open) { Write-Warning "A trial, not for publishing: there are places marked '$mark' in`n$($open -join "`n")" }

# Not in the archive, but public with the source.
$notes = foreach ($file in @(Get-Item -LiteralPath (Join-Path $root 'README.md')) + @(Get-ChildItem -LiteralPath (Join-Path $root 'docs\wiki') -Filter '*.md')) {
    $text = [IO.File]::ReadAllText($file.FullName)
    $places = [regex]::Matches($text, $mark).Count
    $pictures = [regex]::Matches($text, '<!-- PICTURE:').Count
    if ($places + $pictures -gt 0) { "  $($file.FullName.Substring($root.Length + 1)): $places to fill in, $pictures notes about pictures" }
}
if ($notes) { Write-Warning "Before the source is published, look at these:`n$($notes -join "`n")" }
Write-Host ''
Write-Host "Packed $zip with PowerShell $($PSVersionTable.PSVersion)"
Write-Host 'Its SHA-256, to be published beside it:'
Write-Host (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
